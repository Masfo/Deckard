module;
#include <Windows.h>
#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;
import :utility;
import deckard.defer;
import deckard.image;

import std;
import deckard.types;

namespace deckard::vulkan
{
	namespace
	{
		constexpr VkImageSubresourceRange image_color_range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
	}

	void context::destroy_image(image_resource& image) noexcept
	{
		if (image.sampler != VK_NULL_HANDLE)
			vkDestroySampler(m_device, image.sampler, nullptr);
		if (image.view != VK_NULL_HANDLE)
			vkDestroyImageView(m_device, image.view, nullptr);
		if (image.handle != VK_NULL_HANDLE)
			vkDestroyImage(m_device, image.handle, nullptr);
		release_memory(image.allocation_block, image.memory_offset, image.allocation_size);
		image = {};
	}

	void context::destroy_texture_resources() noexcept
	{
		for (u32 i = 0; i < m_texture_count; ++i)
		{
			destroy_image(m_textures[i].image);
			m_textures[i].descriptor_set = VK_NULL_HANDLE;
		}
		m_texture_count = 0;
		m_white_texture = {0};
	}

	void context::deinitialize_textures() { destroy_texture_resources(); }

	[[nodiscard]] const texture_resource* context::find_texture(texture_id id) const noexcept
	{
		if (not id or id.value >= m_texture_count)
			return nullptr;
		return &m_textures[id.value];
	}

	void context::update_texture_descriptor(texture_resource& texture) const
	{
		if (texture.descriptor_set == VK_NULL_HANDLE or texture.image.view == VK_NULL_HANDLE)
			return;

		const VkDescriptorImageInfo image_info{
		  .sampler     = texture.image.sampler,
		  .imageView   = texture.image.view,
		  .imageLayout = m_unified_image_layouts ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};
		const VkWriteDescriptorSet write{
		  .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		  .dstSet          = texture.descriptor_set,
		  .dstBinding      = 0,
		  .descriptorCount = 1,
		  .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
		  .pImageInfo      = &image_info,
		};
		vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
	}

	[[nodiscard]] std::expected<texture_id, std::string> context::register_texture(image_resource& image)
	{
		if (image.view == VK_NULL_HANDLE or image.sampler == VK_NULL_HANDLE)
			return std::unexpected("Texture image view and sampler must be valid");
		if (m_texture_descriptor_pool == VK_NULL_HANDLE or m_texture_descriptor_layout == VK_NULL_HANDLE)
			return std::unexpected("Texture descriptors must be initialized before loading textures");
		if (m_texture_count >= max_texture_count)
			return std::unexpected("Texture table is full");

		const VkDescriptorSetAllocateInfo allocate_info{
		  .sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		  .descriptorPool     = m_texture_descriptor_pool,
		  .descriptorSetCount = 1,
		  .pSetLayouts        = &m_texture_descriptor_layout,
		};
		texture_resource texture{};
		if (VkResult result = vkAllocateDescriptorSets(m_device, &allocate_info, &texture.descriptor_set);
			result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to allocate texture descriptor set: {}", string_VkResult(result)));

		const texture_id id{m_texture_count};
		texture.image               = std::exchange(image, image_resource{});
		m_textures[m_texture_count] = texture;
		++m_texture_count;
		update_texture_descriptor(m_textures[id.value]);
		return id;
	}

	std::expected<void, std::string> context::initialize_texture_descriptor()
	{
		const VkDescriptorSetLayoutBinding binding{
		  .binding         = 0,
		  .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
		  .descriptorCount = 1,
		  .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
		};
		const VkDescriptorSetLayoutCreateInfo layout_info{
		  .sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		  .bindingCount = 1,
		  .pBindings    = &binding,
		};
		if (VkResult result = vkCreateDescriptorSetLayout(m_device, &layout_info, nullptr, &m_texture_descriptor_layout);
			result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to create texture descriptor set layout: {}", string_VkResult(result)));

		const VkDescriptorPoolSize       pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, max_texture_count};
		const VkDescriptorPoolCreateInfo pool_info{
		  .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		  .maxSets       = max_texture_count,
		  .poolSizeCount = 1,
		  .pPoolSizes    = &pool_size,
		};
		if (VkResult result = vkCreateDescriptorPool(m_device, &pool_info, nullptr, &m_texture_descriptor_pool);
			result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to create texture descriptor pool: {}", string_VkResult(result)));

		return {};
	}

	std::expected<void, std::string> context::initialize_depth()
	{
		if (m_device == VK_NULL_HANDLE)
			return std::unexpected("Vulkan device must be created before initializing the depth buffer");
		if (m_swapchain_extent.width == 0 or m_swapchain_extent.height == 0)
			return std::unexpected("Swapchain extent must be non-zero before initializing the depth buffer");

		deinitialize_depth();
		m_depth_images.resize(m_swapchain_images.size());

		const VkImageCreateInfo image_info{
		  .sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		  .imageType     = VK_IMAGE_TYPE_2D,
		  .format        = m_depth_format,
		  .extent        = {m_swapchain_extent.width, m_swapchain_extent.height, 1},
		  .mipLevels     = 1,
		  .arrayLayers   = 1,
		  .samples       = VK_SAMPLE_COUNT_1_BIT,
		  .tiling        = VK_IMAGE_TILING_OPTIMAL,
		  .usage         = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
		  .sharingMode   = VK_SHARING_MODE_EXCLUSIVE,
		  .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		};
		for (auto& depth : m_depth_images)
		{
			if (VkResult result = vkCreateImage(m_device, &image_info, nullptr, &depth.handle); result != VK_SUCCESS)
			{
				deinitialize_depth();
				return std::unexpected(std::format("Failed to create depth image: {}", string_VkResult(result)));
			}

			VkMemoryRequirements requirements{};
			vkGetImageMemoryRequirements(m_device, depth.handle, &requirements);
			auto allocation = allocate_memory(
			  requirements.size, requirements.alignment, requirements.memoryTypeBits,
			  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true, "depth image");
			if (not allocation)
			{
				deinitialize_depth();
				return std::unexpected(std::move(allocation.error()));
			}

			depth.memory           = allocation->memory;
			depth.memory_offset    = allocation->offset;
			depth.allocation_size  = allocation->size;
			depth.allocation_block = allocation->block;
			if (VkResult result = vkBindImageMemory(m_device, depth.handle, depth.memory, depth.memory_offset);
				result != VK_SUCCESS)
			{
				deinitialize_depth();
				return std::unexpected(std::format("Failed to bind depth image memory: {}", string_VkResult(result)));
			}

			const VkImageViewCreateInfo view_info{
			  .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
			  .image            = depth.handle,
			  .viewType         = VK_IMAGE_VIEW_TYPE_2D,
			  .format           = m_depth_format,
			  .subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1},
			};
			if (VkResult result = vkCreateImageView(m_device, &view_info, nullptr, &depth.view); result != VK_SUCCESS)
			{
				deinitialize_depth();
				return std::unexpected(std::format("Failed to create depth image view: {}", string_VkResult(result)));
			}
		}

		return {};
	}

	std::expected<void, std::string> context::resize_depth()
	{
		deinitialize_depth();
		return initialize_depth();
	}

	void context::deinitialize_depth() noexcept
	{
		if (m_device != VK_NULL_HANDLE)
			for (auto& depth : m_depth_images)
				destroy_image(depth);
		m_depth_images.clear();
	}

	std::expected<texture_id, std::string> context::upload_image(const image_rgba& image)
	{
		if (m_device == VK_NULL_HANDLE or m_graphics_queue == VK_NULL_HANDLE or m_command_pool == VK_NULL_HANDLE)
			return std::unexpected("Vulkan device, graphics queue, and command pool must be initialized");

		const auto pixels = image.raw_data();
		if (pixels.empty())
			return std::unexpected("Image data must not be empty");

		const u32 width  = image.width();
		const u32 height = image.height();
		if (width == 0 or height == 0)
			return std::unexpected("Image dimensions must not be zero");

		const std::size_t expected_size = std::size_t{width} * height * 4;
		if (pixels.size_bytes() != expected_size)
			return std::unexpected("Image data size does not match width * height * 4");

		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(m_physical_device, &properties);
		if (width > properties.limits.maxImageDimension2D or height > properties.limits.maxImageDimension2D)
			return std::unexpected("Image dimensions exceed the device's maximum 2D image dimension");

		buffer          staging{};
		image_resource  uploaded{};
		VkCommandBuffer command_buffer{VK_NULL_HANDLE};
		VkFence         fence{VK_NULL_HANDLE};

		defer guard{[&]
		{
			if (fence != VK_NULL_HANDLE)
				vkDestroyFence(m_device, fence, nullptr);
			if (command_buffer != VK_NULL_HANDLE)
				vkFreeCommandBuffers(m_device, m_command_pool, 1, &command_buffer);
			if (staging.handle != VK_NULL_HANDLE)
				destroy_buffer(staging);
			destroy_image(uploaded);
		}};

		if (auto result = create_buffer(pixels.size_bytes(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging, "image staging");
			not result)
			return std::unexpected(std::move(result.error()));
		std::memcpy(staging.mapped, pixels.data(), pixels.size_bytes());
		// Flush mapped ranges here if create_buffer can return non-coherent memory.

		const VkImageCreateInfo image_info{
		  .sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		  .imageType     = VK_IMAGE_TYPE_2D,
		  .format        = VK_FORMAT_R8G8B8A8_UNORM,
		  .extent        = {width, height, 1},
		  .mipLevels     = 1,
		  .arrayLayers   = 1,
		  .samples       = VK_SAMPLE_COUNT_1_BIT,
		  .tiling        = VK_IMAGE_TILING_OPTIMAL,
		  .usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		  .sharingMode   = VK_SHARING_MODE_EXCLUSIVE,
		  .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		};
		if (VkResult result = vkCreateImage(m_device, &image_info, nullptr, &uploaded.handle); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to create image: {}", string_VkResult(result)));

		VkMemoryRequirements requirements{};
		vkGetImageMemoryRequirements(m_device, uploaded.handle, &requirements);
		auto allocation = allocate_memory(
		  requirements.size, requirements.alignment, requirements.memoryTypeBits,
		  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, true, "sampled image");
		if (not allocation)
			return std::unexpected(std::move(allocation.error()));

		uploaded.memory           = allocation->memory;
		uploaded.memory_offset    = allocation->offset;
		uploaded.allocation_size  = allocation->size;
		uploaded.allocation_block = allocation->block;
		if (VkResult result = vkBindImageMemory(m_device, uploaded.handle, uploaded.memory, uploaded.memory_offset);
			result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to bind image memory: {}", string_VkResult(result)));

		const VkImageViewCreateInfo view_info{
		  .sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		  .image            = uploaded.handle,
		  .viewType         = VK_IMAGE_VIEW_TYPE_2D,
		  .format           = VK_FORMAT_R8G8B8A8_UNORM,
		  .subresourceRange = image_color_range,
		};
		if (VkResult result = vkCreateImageView(m_device, &view_info, nullptr, &uploaded.view); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to create uploaded image view: {}", string_VkResult(result)));

		const VkSamplerCreateInfo sampler_info{
		  .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		  .magFilter               = VK_FILTER_LINEAR,
		  .minFilter               = VK_FILTER_LINEAR,
		  .mipmapMode              = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		  .addressModeU            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		  .addressModeV            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		  .addressModeW            = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		  .mipLodBias              = 0.0f,
		  .anisotropyEnable        = VK_FALSE,
		  .maxAnisotropy           = 1.0f,
		  .compareEnable           = VK_FALSE,
		  .minLod                  = 0.0f,
		  .maxLod                  = 0.0f,
		  .borderColor             = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
		  .unnormalizedCoordinates = VK_FALSE,
		};
		if (VkResult result = vkCreateSampler(m_device, &sampler_info, nullptr, &uploaded.sampler); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to create uploaded image sampler: {}", string_VkResult(result)));

		const VkCommandBufferAllocateInfo allocate_info{
		  .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		  .commandPool        = m_command_pool,
		  .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		  .commandBufferCount = 1,
		};
		if (VkResult result = vkAllocateCommandBuffers(m_device, &allocate_info, &command_buffer); result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to allocate image upload command buffer: {}", string_VkResult(result)));

		const VkCommandBufferBeginInfo begin_info{
		  .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		  .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
		};
		if (VkResult result = vkBeginCommandBuffer(command_buffer, &begin_info); result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to begin image upload command buffer: {}", string_VkResult(result)));

		const VkImageLayout upload_layout
		  = m_unified_image_layouts ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		const VkImageLayout sampled_layout
		  = m_unified_image_layouts ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

		transition_image(
		  command_buffer,
		  uploaded.handle,
		  VK_PIPELINE_STAGE_2_NONE,
		  VK_ACCESS_2_NONE,
		  VK_PIPELINE_STAGE_2_COPY_BIT,
		  VK_ACCESS_2_TRANSFER_WRITE_BIT,
		  VK_IMAGE_LAYOUT_UNDEFINED,
		  upload_layout);

		const VkBufferImageCopy copy_region{
		  .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
		  .imageExtent      = {width, height, 1},
		};
		vkCmdCopyBufferToImage(command_buffer, staging.handle, uploaded.handle, upload_layout, 1, &copy_region);
		transition_image(
		  command_buffer,
		  uploaded.handle,
		  VK_PIPELINE_STAGE_2_COPY_BIT,
		  VK_ACCESS_2_TRANSFER_WRITE_BIT,
		  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
		  VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
		  upload_layout,
		  sampled_layout);

		if (VkResult result = vkEndCommandBuffer(command_buffer); result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to end image upload command buffer: {}", string_VkResult(result)));

		const VkFenceCreateInfo fence_info{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		if (VkResult result = vkCreateFence(m_device, &fence_info, nullptr, &fence); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to create upload fence: {}", string_VkResult(result)));

		const VkCommandBufferSubmitInfo command_buffer_info{
		  .sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
		  .commandBuffer = command_buffer,
		};
		const VkSubmitInfo2 submit_info{
		  .sType                  = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
		  .commandBufferInfoCount = 1,
		  .pCommandBufferInfos    = &command_buffer_info,
		};
		if (VkResult result = vkQueueSubmit2(m_graphics_queue, 1, &submit_info, fence); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to submit image upload: {}", string_VkResult(result)));

		if (VkResult result = vkWaitForFences(m_device, 1, &fence, VK_TRUE, std::numeric_limits<u64>::max());
			result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to wait for image upload: {}", string_VkResult(result)));

		if (VkResult result = vkQueueWaitIdle(m_graphics_queue); result != VK_SUCCESS)
			return std::unexpected(std::format("Failed to wait for graphics queue: {}", string_VkResult(result)));

		vkDestroyFence(m_device, fence, nullptr);
		fence = VK_NULL_HANDLE;
		vkFreeCommandBuffers(m_device, m_command_pool, 1, &command_buffer);
		command_buffer = VK_NULL_HANDLE;
		destroy_buffer(staging);
		staging      = {};
		auto texture = register_texture(uploaded);
		if (not texture)
			return std::unexpected(std::move(texture.error()));
		guard.cancel();
		return texture;
	}

	[[nodiscard]] std::expected<texture_id, std::string> context::load_texture(const std::filesystem::path& path)
	{
		auto image = deckard::image::load_png(path);
		if (not image)
			return std::unexpected(image.error());
		return upload_image(*image);
	}

	[[nodiscard]] texture_id context::default_texture() const noexcept { return m_white_texture; }
}
