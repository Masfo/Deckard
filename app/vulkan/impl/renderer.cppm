module;
#include <Windows.h>
#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;

import :pipeline;
import :shaders;
import deckard.as;
import deckard.assert;
import deckard.colors;
import deckard.defer;
import deckard.image;
import deckard.log;
import deckard.matrix;
import deckard.mesh;
import deckard.vulkan.common;
import deckard.types;
import std;

namespace deckard::vulkan
{
	bool context::draw(
	  std::span<const vertex2d> batch, std::span<const mesh_draw> meshes, rgb<f32> clear_rgb,
	  const matrix::mat4& view_projection, std::span<const debug_line_vertex> debug_lines)
	{
		if (m_swapchain_images.empty())
			return true;

		auto& frame = m_frames[m_currentframe];

		// One host wait covers command buffer, vertex buffer and image_available reuse.
		if (frame.timeline_value != 0)
			wait_for_timeline_semaphore(m_in_flight_timeline, frame.timeline_value);

		if (auto uploaded = upload_mesh_instances(frame, meshes); not uploaded)
		{
			log::println("{}", uploaded.error());
			return false;
		}
		if (auto uploaded = upload_debug_lines(frame, debug_lines); not uploaded)
		{
			log::println("{}", uploaded.error());
			return false;
		}

		m_clear_rgb = clear_rgb;
		upload_batch(frame, batch);

		u32      image_index{0};
		VkResult result = vkAcquireNextImageKHR(
		  m_device, m_swapchain, UINT64_MAX, frame.image_available, VK_NULL_HANDLE, &image_index);

		if (result == VK_ERROR_OUT_OF_DATE_KHR)
		{
			m_needs_resize = true;
			return true;
		}
		if (result == VK_SUBOPTIMAL_KHR)
			m_needs_resize = true;
		else if (result != VK_SUCCESS)
			return false;

		vkResetCommandBuffer(frame.cmd, 0);
		if (auto recorded = record_frame(frame, image_index, meshes, view_projection); not recorded)
		{
			log::println("{}", recorded.error());
			m_needs_resize = true;
			return false;
		}

		const u64 signal_value = m_timeline_counter + 1;
		if (result = submit_frame(frame, image_index, signal_value); result != VK_SUCCESS)
		{
			log::println("Failed to submit frame: {}", string_VkResult(result));
			m_needs_resize = true;
			return false;
		}

		// Update only after successful submission so a failure cannot leave an unsignaled value behind.
		m_timeline_counter   = signal_value;
		frame.timeline_value = signal_value;

		const VkPresentInfoKHR present_info{
		  .sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
		  .waitSemaphoreCount = 1,
		  .pWaitSemaphores    = &m_rendering_finished[image_index],
		  .swapchainCount     = 1,
		  .pSwapchains        = &m_swapchain,
		  .pImageIndices      = &image_index,
		};

		result = vkQueuePresentKHR(m_graphics_queue, &present_info);
		if (result == VK_ERROR_OUT_OF_DATE_KHR or result == VK_SUBOPTIMAL_KHR)
			m_needs_resize = true;
		else if (result != VK_SUCCESS)
		{
			log::println("Failed to present: {}", string_VkResult(result));
			return false;
		}

		// Advance even if presentation was out of date: the slot's value is already recorded.
		m_currentframe = (m_currentframe + 1) % frames_in_flight;
		return true;
	}

	std::expected<void, std::string> context::upload_mesh_instances(
	  frame_slot& frame, std::span<const mesh_draw> meshes)
	{
		const VkDeviceSize max_instances = m_max_storage_buffer_range / sizeof(mesh_instance);
		const VkDeviceSize required = std::max<std::size_t>(meshes.size(), 1);
		if (required > max_instances or meshes.size() > std::numeric_limits<u32>::max())
			return std::unexpected("Mesh instance count exceeds Vulkan storage-buffer limits");

		const VkDeviceSize capacity = frame.mesh_instances.size / sizeof(mesh_instance);
		if (required > capacity)
		{
			VkDeviceSize new_capacity = capacity;
			while (new_capacity < required)
				new_capacity = new_capacity > max_instances / 2 ? max_instances : new_capacity * 2;

			buffer replacement{};
			if (auto result = create_buffer(
				  new_capacity * sizeof(mesh_instance), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, replacement,
				  "mesh instances");
				not result)
				return std::unexpected(result.error());

			const VkDescriptorBufferInfo buffer_info{
			  .buffer = replacement.handle,
			  .offset = 0,
			  .range  = replacement.size,
			};
			const VkWriteDescriptorSet write{
			  .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
			  .dstSet          = frame.scene_descriptor_set,
			  .dstBinding      = 1,
			  .descriptorCount = 1,
			  .descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
			  .pBufferInfo     = &buffer_info,
			};
			vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
			destroy_buffer(frame.mesh_instances);
			frame.mesh_instances = std::move(replacement);
		}

		auto* instances = static_cast<mesh_instance*>(frame.mesh_instances.mapped);
		for (std::size_t i = 0; i < meshes.size(); ++i)
			instances[i] = {
			  meshes[i].model,
			  meshes[i].normal,
			  {meshes[i].color.r, meshes[i].color.g, meshes[i].color.b, meshes[i].emissive}};
		return {};
	}

	std::expected<void, std::string> context::upload_debug_lines(
	  frame_slot& frame, std::span<const debug_line_vertex> debug_lines)
	{
		if (debug_lines.size() > std::numeric_limits<u32>::max())
			return std::unexpected("Debug line vertex count exceeds Vulkan draw limits");

		const VkDeviceSize required = static_cast<VkDeviceSize>(debug_lines.size());
		const VkDeviceSize capacity = frame.debug_lines.size / sizeof(debug_line_vertex);
		if (required > capacity)
		{
			VkDeviceSize new_capacity = std::max<VkDeviceSize>(capacity, 256);
			while (new_capacity < required)
				new_capacity = new_capacity > std::numeric_limits<u32>::max() / 2
								 ? required
								 : new_capacity * 2;

			buffer replacement{};
			if (auto result = create_buffer(
				  new_capacity * sizeof(debug_line_vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, replacement,
				  "debug lines");
				not result)
				return std::unexpected(result.error());

			destroy_buffer(frame.debug_lines);
			frame.debug_lines = std::move(replacement);
		}

		if (not debug_lines.empty())
			std::memcpy(frame.debug_lines.mapped, debug_lines.data(), debug_lines.size_bytes());
		frame.debug_line_count = static_cast<u32>(debug_lines.size());
		return {};
	}

	[[nodiscard]] std::expected<image_rgb, std::string> context::screenshot(
	  std::span<const vertex2d> batch, std::span<const mesh_draw> meshes, generic_color<f32, 3> clear_rgb,
	  const matrix::mat4& view_projection, std::span<const debug_line_vertex> debug_lines)
	{
		if (m_device == VK_NULL_HANDLE or m_swapchain_images.empty())
			return std::unexpected("Vulkan swapchain must be initialized before taking a screenshot");
		if (not m_swapchain_transfer_src)
			return std::unexpected("Swapchain images do not support transfer-source usage");
		if (m_screenshot_buffer != nullptr)
			return std::unexpected("A Vulkan screenshot is already in progress");

		const u32 width  = m_swapchain_extent.width;
		const u32 height = m_swapchain_extent.height;
		if (width == 0 or height == 0 or width > image_rgb::MAX_WIDTH or height > image_rgb::MAX_HEIGHT)
			return std::unexpected("Swapchain extent is not supported for an RGB screenshot");

		if (m_surface_format.format != VK_FORMAT_R8G8B8A8_UNORM and m_surface_format.format != VK_FORMAT_R8G8B8A8_SRGB
			and m_surface_format.format != VK_FORMAT_B8G8R8A8_UNORM
			and m_surface_format.format != VK_FORMAT_B8G8R8A8_SRGB)
			return std::unexpected(std::format(
			  "Swapchain format {} is not supported for RGB screenshots", string_VkFormat(m_surface_format.format)));

		const VkDeviceSize readback_size = static_cast<VkDeviceSize>(width) * height * 4;
		if (m_screenshot_readback.size < readback_size)
		{
			buffer readback{};
			if (auto result = create_buffer(
				  readback_size,
				  VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				  readback,
				  "screenshot readback",
				  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
				  VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
				not result)
				return std::unexpected(result.error());

			if (m_screenshot_readback.handle != VK_NULL_HANDLE)
				destroy_buffer(m_screenshot_readback);
			m_screenshot_readback = std::exchange(readback, buffer{});
			log::println("Screenshot readback memory: cached={}, coherent={}",
						 (m_screenshot_readback.memory_properties & VK_MEMORY_PROPERTY_HOST_CACHED_BIT) != 0,
						 (m_screenshot_readback.memory_properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0);
		}

		m_screenshot_buffer = &m_screenshot_readback;
		defer reset_screenshot_buffer{[this] { m_screenshot_buffer = nullptr; }};

		const u32 frame_index             = m_currentframe;
		const u64 previous_timeline_value = m_timeline_counter;
		if (not draw(batch, meshes, clear_rgb, view_projection, debug_lines))
		{
			vkDeviceWaitIdle(m_device);
			return std::unexpected("Failed to render frame for Vulkan screenshot");
		}
		if (m_timeline_counter == previous_timeline_value)
			return std::unexpected("Vulkan did not render a frame for the screenshot");
		const u64                 frame_value = m_frames[frame_index].timeline_value;
		const VkSemaphoreWaitInfo wait_info{
		  .sType          = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
		  .semaphoreCount = 1,
		  .pSemaphores    = &m_in_flight_timeline,
		  .pValues        = &frame_value,
		};
		if (VkResult result = vkWaitSemaphores(m_device, &wait_info, UINT64_MAX); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to wait for screenshot readback: {}", string_VkResult(result)));
		if ((m_screenshot_readback.memory_properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0)
		{
			const VkMappedMemoryRange mapped_range{
			  .sType  = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
			  .memory = m_screenshot_readback.memory,
			  .size   = VK_WHOLE_SIZE,
			};
			if (VkResult result = vkInvalidateMappedMemoryRanges(m_device, 1, &mapped_range); result != VK_SUCCESS)
				return std::unexpected(
				  std::format("Failed to invalidate screenshot readback memory: {}", string_VkResult(result)));
		}

		image_rgb   image{width, height};
		const auto* pixels = static_cast<const u8*>(m_screenshot_readback.mapped);
		const bool  bgra   = m_surface_format.format == VK_FORMAT_B8G8R8A8_UNORM
							 or m_surface_format.format == VK_FORMAT_B8G8R8A8_SRGB;
		auto        output = image.data();
		for (std::size_t i = 0; i < output.size(); ++i)
		{
			const std::size_t offset = i * 4;
			output[i].r             = pixels[offset + (bgra ? 2 : 0)];
			output[i].g             = pixels[offset + 1];
			output[i].b             = pixels[offset + (bgra ? 0 : 2)];
		}

		return image;
	}

	void context::draw_triangles(VkCommandBuffer cmd) const
	{
		// The triangle pipeline uses gl_VertexIndex and has no vertex input.
		if (m_pipelines.size() > 0 and m_pipelines[0].pipeline != VK_NULL_HANDLE)
		{
			vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipelines[0].pipeline);
			vkCmdDraw(cmd, 3, 1, 0, 0);
		}
	}

	std::expected<void, std::string> context::record_clear_commands()
	{
		assert::check(m_device != VK_NULL_HANDLE, "Vulkan device must be created before recording commands");
		assert::check(m_command_pool != VK_NULL_HANDLE, "Vulkan command pool must be created before recording commands");

		const VkExtent2D extent = m_surface_capabilities.currentExtent;

		for (std::size_t i = 0; i < m_command_buffers.size(); ++i)
			if (auto result = record_commands(
				  m_command_buffers[i], 0, as<u32>(i), extent, default_clear_rgb,
				  [this](VkCommandBuffer cmd) { draw_triangles(cmd); });
				not result)
				return result;

		return {};
	}

	std::expected<void, std::string> context::record_frame(
	  const frame_slot& frame, u32 image_index, std::span<const mesh_draw> meshes,
	  const matrix::mat4& view_projection)
	{
		const VkExtent2D extent = m_swapchain_extent;
		const scene_uniform scene{
		  view_projection,
		  {m_scene_light.position, m_scene_light.intensity},
		  {m_scene_light.color, m_scene_light.radius},
		};
		std::memcpy(frame.scene.mapped, &scene, sizeof(scene));

		return record_commands(
		  frame.cmd,
		  VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, // Re-recorded every frame.
		  image_index,
		  extent,
		  m_clear_rgb,
		  [&](VkCommandBuffer cmd)
		  {
			  draw_triangles(cmd);

			  if (not meshes.empty() and m_pipeline_mesh.pipeline != VK_NULL_HANDLE)
			  {
				  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_mesh.pipeline);
				  vkCmdBindDescriptorSets(
					cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_mesh.layout, 1, 1,
					&frame.scene_descriptor_set, 0, nullptr);

				  for (std::size_t first = 0; first < meshes.size();)
				  {
					  const auto& item = meshes[first];
					  const bool depth = not (item.emissive > 0.0f);
					  std::size_t end = first + 1;
					  while (end < meshes.size() and meshes[end].id == item.id and meshes[end].texture == item.texture
							 and (meshes[end].emissive <= 0.0f) == depth)
						  ++end;

					  const auto* resource = find_mesh(item.id);
					  if (resource != nullptr and resource->index_count != 0)
					  {
						  const VkBool32 depth_enable = depth ? VK_TRUE : VK_FALSE;
						  vkCmdSetDepthTestEnable(cmd, depth_enable);
						  vkCmdSetDepthWriteEnable(cmd, depth_enable);

						  const VkDeviceSize offset{0};
						  vkCmdBindVertexBuffers(cmd, 0, 1, &resource->vertex.handle, &offset);
						  vkCmdBindIndexBuffer(cmd, resource->index.handle, 0, VK_INDEX_TYPE_UINT32);

						  const texture_id texture_id = item.texture ? item.texture : m_white_texture;
						  const auto* texture = find_texture(texture_id);
						  if (texture != nullptr and texture->descriptor_set != VK_NULL_HANDLE)
						  {
							  vkCmdBindDescriptorSets(
								cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_mesh.layout, 0, 1,
								&texture->descriptor_set, 0, nullptr);
							  vkCmdDrawIndexed(
								cmd, resource->index_count, static_cast<u32>(end - first), 0, 0, static_cast<u32>(first));
						  }
					  }

					  first = end;
				  }
			  }

			  if (frame.debug_line_count != 0 and m_pipeline_debug_lines.pipeline != VK_NULL_HANDLE)
			  {
				  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_debug_lines.pipeline);
				  vkCmdBindDescriptorSets(
					cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_debug_lines.layout, 0, 1,
					&frame.scene_descriptor_set, 0, nullptr);
				  const VkDeviceSize offset{0};
				  vkCmdBindVertexBuffers(cmd, 0, 1, &frame.debug_lines.handle, &offset);
				  vkCmdDraw(cmd, frame.debug_line_count, 1, 0, 0);
			  }

			  if (frame.batch_count > 0 and m_pipeline_2d.pipeline != VK_NULL_HANDLE
				  and not frame.texture_batches.empty())
			  {
				  const std::array<f32, 2> scale{
					2.0f / static_cast<f32>(extent.width), 2.0f / static_cast<f32>(extent.height)};
				  const VkDeviceSize offset{0};

				  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_2d.pipeline);
				  vkCmdPushConstants(
					cmd, m_pipeline_2d.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(scale), scale.data());
				  vkCmdBindVertexBuffers(cmd, 0, 1, &frame.batch.handle, &offset);
				  for (const auto& batch : frame.texture_batches)
				  {
					  if (batch.vertex_count == 0)
						  continue;
					  const auto* texture = find_texture(batch.id);
					  if (texture == nullptr or texture->descriptor_set == VK_NULL_HANDLE)
						  continue;
					  vkCmdBindDescriptorSets(
						cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_2d.layout, 0, 1,
						&texture->descriptor_set, 0, nullptr);
					  vkCmdDraw(cmd, batch.vertex_count, 1, batch.first_vertex, 0);
				  }
			  }
		  });
	}

	std::expected<void, std::string> context::build_triangle_renderer()
	{
		shader_set<2> shaders{m_device};
		if (auto result = shaders.load_all(
			  std::filesystem::current_path() / "shaders", {"triangle.vert", "triangle.frag"});
			not result)
			return result;
		if (auto result = initialize_texture_descriptor(); not result)
			return result;
		image_rgba white_image{1, 1};
		white_image.at(0, 0) = rgba<u8>{255, 255, 255, 255};
		auto white_texture   = upload_image(white_image);
		if (not white_texture)
			return std::unexpected(std::format("Failed to create white fallback texture: {}", white_texture.error()));
		m_white_texture = *white_texture;

		const auto add_pipeline = [this](auto&&... args) -> std::expected<void, std::string>
		{
			auto pipeline = create_pipeline(std::forward<decltype(args)>(args)...);
			if (not pipeline)
				return std::unexpected(std::move(pipeline.error()));

			m_pipelines.push_back(std::move(*pipeline));
			return {};
		};

		return add_pipeline(shaders[0], shaders[1]);
	}

	std::expected<void, std::string> context::initialize_triangle_renderer()
	{
		deinitialize_triangle_renderer();

		auto result = build_triangle_renderer();
		if (not result)
			deinitialize_triangle_renderer();

		return result;
	}

	void context::deinitialize_triangle_renderer()
	{
		deinitialize_pipelines();
		destroy_texture_resources();
		if (m_texture_descriptor_pool != VK_NULL_HANDLE)
			vkDestroyDescriptorPool(m_device, m_texture_descriptor_pool, nullptr);
		m_texture_descriptor_pool = VK_NULL_HANDLE;
		if (m_texture_descriptor_layout != VK_NULL_HANDLE)
			vkDestroyDescriptorSetLayout(m_device, m_texture_descriptor_layout, nullptr);
		m_texture_descriptor_layout = VK_NULL_HANDLE;
		m_white_texture             = {0};
	}

	void context::upload_batch(frame_slot& frame, std::span<const vertex2d> batch) const noexcept
	{
		u32 count = static_cast<u32>(std::min<std::size_t>(batch.size(), max_batch_vertices));
		count -= count % 3;
		if (count != 0)
			std::memcpy(frame.batch.mapped, batch.data(), count * sizeof(vertex2d));
		frame.batch_count = count;
		frame.texture_batches.clear();
		for (u32 first = 0; first < count;)
		{
			const texture_id id{batch[first].texture_id};
			u32              end = first + 3;
			while (end < count and batch[end].texture_id == id.value)
				end += 3;
			frame.texture_batches.push_back({id, first, end - first});
			first = end;
		}
	}

	std::expected<void, std::string> context::initialize_renderer2d()
	{
		shader_set<2> shaders{m_device};
		if (auto result = shaders.load_all(
			  std::filesystem::current_path() / "shaders", {"batch2d.vert", "batch2d.frag"});
			not result)
			return result;

		const std::array<VkVertexInputBindingDescription, 1> bindings{{
		  {.binding = 0, .stride = sizeof(vertex2d), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
		}};

		const std::array<VkVertexInputAttributeDescription, 3> attributes{{
		  {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(vertex2d, v)},
		  {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(vertex2d, uv)},
		  {.location = 2, .binding = 0, .format = VK_FORMAT_R8G8B8A8_UNORM, .offset = offsetof(vertex2d, rgba)},
		}};

		const pipeline_desc desc{
		  .topology              = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
		  .cull_mode             = VK_CULL_MODE_NONE,
		  .push_stages           = VK_SHADER_STAGE_VERTEX_BIT,
		  .push_size             = sizeof(f32) * 2,
		  .descriptor_set_layout = m_texture_descriptor_layout,
		  .alpha_blend           = true,
		};

		auto pipeline = create_pipeline(shaders[0], shaders[1], bindings, attributes, desc);
		if (not pipeline)
			return std::unexpected(std::move(pipeline.error()));

		m_pipeline_2d = std::move(*pipeline);
		return {};
	}

	void context::deinitialize_renderer2d() { destroy_pipeline(m_pipeline_2d); }

	std::expected<void, std::string> context::initialize_scene_descriptors()
	{
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(m_physical_device, &properties);
		m_max_storage_buffer_range = properties.limits.maxStorageBufferRange;

		const std::array<VkDescriptorSetLayoutBinding, 2> bindings{{
		  VkDescriptorSetLayoutBinding{
			.binding = 0,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT},
		  VkDescriptorSetLayoutBinding{
			.binding = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_VERTEX_BIT},
		}};
		const VkDescriptorSetLayoutCreateInfo layout_info{
		  .sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		  .bindingCount = static_cast<u32>(bindings.size()),
		  .pBindings    = bindings.data(),
		};
		if (VkResult result = vkCreateDescriptorSetLayout(m_device, &layout_info, nullptr, &m_scene_descriptor_layout);
			result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to create scene descriptor set layout: {}", string_VkResult(result)));

		const std::array<VkDescriptorPoolSize, 2> pool_sizes{{
		  {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames_in_flight},
		  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frames_in_flight},
		}};
		const VkDescriptorPoolCreateInfo pool_info{
		  .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		  .maxSets       = frames_in_flight,
		  .poolSizeCount = static_cast<u32>(pool_sizes.size()),
		  .pPoolSizes    = pool_sizes.data(),
		};
		if (VkResult result = vkCreateDescriptorPool(m_device, &pool_info, nullptr, &m_scene_descriptor_pool);
			result != VK_SUCCESS)
		{
			vkDestroyDescriptorSetLayout(m_device, m_scene_descriptor_layout, nullptr);
			m_scene_descriptor_layout = VK_NULL_HANDLE;
			return std::unexpected(std::format("Failed to create scene descriptor pool: {}", string_VkResult(result)));
		}

		std::array<VkDescriptorSetLayout, frames_in_flight> layouts{};
		layouts.fill(m_scene_descriptor_layout);
		std::array<VkDescriptorSet, frames_in_flight> sets{};
		const VkDescriptorSetAllocateInfo allocate_info{
		  .sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		  .descriptorPool     = m_scene_descriptor_pool,
		  .descriptorSetCount = frames_in_flight,
		  .pSetLayouts        = layouts.data(),
		};
		if (VkResult result = vkAllocateDescriptorSets(m_device, &allocate_info, sets.data()); result != VK_SUCCESS)
		{
			vkDestroyDescriptorPool(m_device, m_scene_descriptor_pool, nullptr);
			vkDestroyDescriptorSetLayout(m_device, m_scene_descriptor_layout, nullptr);
			m_scene_descriptor_pool   = VK_NULL_HANDLE;
			m_scene_descriptor_layout = VK_NULL_HANDLE;
			return std::unexpected(std::format("Failed to allocate scene descriptor sets: {}", string_VkResult(result)));
		}

		for (u32 i = 0; i < frames_in_flight; ++i)
		{
			m_frames[i].scene_descriptor_set = sets[i];
			const std::array<VkDescriptorBufferInfo, 2> buffer_infos{{
			  VkDescriptorBufferInfo{
				.buffer = m_frames[i].scene.handle,
				.offset = 0,
				.range = sizeof(scene_uniform)},
			  VkDescriptorBufferInfo{
				.buffer = m_frames[i].mesh_instances.handle,
				.offset = 0,
				.range = m_frames[i].mesh_instances.size},
		}};
			const std::array<VkWriteDescriptorSet, 2> writes{{
			  VkWriteDescriptorSet{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = sets[i],
				.dstBinding = 0,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
				.pBufferInfo = &buffer_infos[0]},
			  VkWriteDescriptorSet{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = sets[i],
				.dstBinding = 1,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
				.pBufferInfo = &buffer_infos[1],
			  },
			}};
			vkUpdateDescriptorSets(m_device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
		}

		return {};
	}

	std::expected<void, std::string> context::initialize_mesh_renderer()
	{
		if (auto result = initialize_scene_descriptors(); not result)
			return result;

		shader_set<2> shaders{m_device};
		if (auto result = shaders.load_all(
			  std::filesystem::current_path() / "shaders", {"mesh.vert", "mesh.frag"});
			not result)
			return result;

		const std::array<VkVertexInputBindingDescription, 1> bindings{{
		  {.binding = 0, .stride = sizeof(mesh_vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
		}};

		const std::array<VkVertexInputAttributeDescription, 3> attributes{{
		  {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(mesh_vertex, position)},
		  {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = offsetof(mesh_vertex, normal)},
		  {.location = 2, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = offsetof(mesh_vertex, uv)},
		}};

		const pipeline_desc desc{
		  .topology                        = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
		  .cull_mode                       = VK_CULL_MODE_NONE,
		  .descriptor_set_layout           = m_texture_descriptor_layout,
		  .additional_descriptor_set_layout = m_scene_descriptor_layout,
		  .depth_test                      = true,
		  .depth_write                     = true,
		  .dynamic_depth                   = true,
		  .depth_format                    = m_depth_format,
		};

		auto pipeline = create_pipeline(shaders[0], shaders[1], bindings, attributes, desc);
		if (not pipeline)
			return std::unexpected(std::move(pipeline.error()));

		m_pipeline_mesh = std::move(*pipeline);
		return initialize_debug_line_pipeline();
	}

	std::expected<void, std::string> context::initialize_debug_line_pipeline()
	{
		shader_set<2> shaders{m_device};
		if (auto result = shaders.load_all(
			  std::filesystem::current_path() / "shaders", {"debug_line.vert", "debug_line.frag"});
			not result)
			return result;

		const std::array<VkVertexInputBindingDescription, 1> bindings{{
		  {.binding = 0, .stride = sizeof(debug_line_vertex), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX},
		}};
		const std::array<VkVertexInputAttributeDescription, 2> attributes{{
		  {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32B32_SFLOAT,
		   .offset = offsetof(debug_line_vertex, position)},
		  {.location = 1, .binding = 0, .format = VK_FORMAT_R8G8B8A8_UNORM,
		   .offset = offsetof(debug_line_vertex, rgba)},
		}};
		const pipeline_desc desc{
		  .topology              = VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
		  .cull_mode             = VK_CULL_MODE_NONE,
		  .descriptor_set_layout = m_scene_descriptor_layout,
		  .depth_test            = true,
		  .depth_write           = false,
		  .depth_format          = m_depth_format,
		};

		auto pipeline = create_pipeline(shaders[0], shaders[1], bindings, attributes, desc);
		if (not pipeline)
			return std::unexpected(std::move(pipeline.error()));

		m_pipeline_debug_lines = std::move(*pipeline);
		return {};
	}

	void context::deinitialize_mesh_renderer()
	{
		destroy_pipeline(m_pipeline_debug_lines);
		destroy_pipeline(m_pipeline_mesh);
		if (m_scene_descriptor_pool != VK_NULL_HANDLE)
			vkDestroyDescriptorPool(m_device, m_scene_descriptor_pool, nullptr);
		m_scene_descriptor_pool = VK_NULL_HANDLE;
		if (m_scene_descriptor_layout != VK_NULL_HANDLE)
			vkDestroyDescriptorSetLayout(m_device, m_scene_descriptor_layout, nullptr);
		m_scene_descriptor_layout = VK_NULL_HANDLE;
		for (auto& frame : m_frames)
			frame.scene_descriptor_set = VK_NULL_HANDLE;
	}
}
