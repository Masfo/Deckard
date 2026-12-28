module;
#include <windows.h>

#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR

#include <vulkan/vulkan.h>
#include <vulkan/vulkan_beta.h>
#include <vulkan/vulkan_win32.h>


export module deckard.vulkan;
import deckard.log;
export import deckard.vulkan.common;
export import deckard.vulkan.light;
export import deckard.mesh;
export import :core;
export import :shaders;
export import :pipeline;
import :utility;

import std;
import deckard.as;
import deckard.types;
import deckard.vec;
import deckard.matrix;
import deckard.colors;
import deckard.debug;
import deckard.assert;
import deckard.defer;
import deckard.image;

#ifndef _DEBUG
import deckard_build;
#endif

namespace fs  = std::filesystem;
namespace vec = deckard::vec;

namespace deckard::vulkan
{
	inline constexpr u32 frames_in_flight = 3;

	constexpr VkImageSubresourceRange color_range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

	constexpr rgb<f32> default_clear_rgb{0.0f, 0.5f, 0.75f};


	export struct buffer
	{
		VkBuffer              handle{};
		VkDeviceMemory        memory{};
		VkDeviceSize          memory_offset{};
		VkDeviceSize          allocation_size{};
		u32                   allocation_block{std::numeric_limits<u32>::max()};
		VkDeviceSize          size{};
		VkMemoryPropertyFlags memory_properties{};
		void*                 mapped{}; // non-null only for HOST_VISIBLE memory
	};

	struct image_resource
	{
		VkImage        handle{};
		VkDeviceMemory memory{};
		VkDeviceSize  memory_offset{};
		VkDeviceSize  allocation_size{};
		u32           allocation_block{std::numeric_limits<u32>::max()};
		VkImageView    view{};
		VkSampler      sampler{};
	};

	struct memory_range
	{
		VkDeviceSize offset{};
		VkDeviceSize size{};
	};

	struct memory_block
	{
		VkDeviceMemory        memory{};
		VkDeviceSize          size{};
		u32                   memory_type{};
		VkMemoryPropertyFlags properties{};
		bool                  image_memory{false};
		void*                 mapped{};
		std::vector<memory_range> free_ranges;
	};

	struct texture_resource
	{
		image_resource  image{};
		VkDescriptorSet descriptor_set{VK_NULL_HANDLE};
	};

	struct mesh_resource
	{
		buffer vertex{};
		buffer index{};
		u32    index_count{0};
	};

	struct mesh_instance
	{
		matrix::mat4             model;
		std::array<vec::vec4, 3> normal; // mat3 in std430: three columns, each padded to 16 bytes
		vec::vec4                color;  // RGB tint, W emissive strength
	};

	static_assert(std::is_standard_layout_v<mesh_instance>);
	static_assert(offsetof(mesh_instance, normal) == sizeof(matrix::mat4));
	static_assert(offsetof(mesh_instance, color) == sizeof(matrix::mat4) + 3 * sizeof(vec::vec4));
	static_assert(sizeof(mesh_instance) == 128);

	struct scene_uniform
	{
		matrix::mat4 view_projection;
		vec::vec4    light_position_intensity;
		vec::vec4    light_color_radius;
	};

	static_assert(sizeof(scene_uniform) == 96);

	struct texture_batch
	{
		texture_id id{};
		u32        first_vertex{};
		u32        vertex_count{};
	};

	struct frame_slot
	{
		VkCommandBuffer            cmd{};
		VkSemaphore                image_available{};
		buffer                     batch{};  // 2D batch vertices
		buffer                     scene{};  // view-projection and point light
		buffer                     mesh_instances{};
		buffer                     debug_lines{};
		VkDescriptorSet            scene_descriptor_set{VK_NULL_HANDLE};
		u32                        batch_count{0};
		u32                        debug_line_count{0};
		std::vector<texture_batch> texture_batches;
		u64                        timeline_value{0};
	};


	static_assert(sizeof(vec::vec2) == 2 * sizeof(f32));
	static_assert(std::is_standard_layout_v<vertex2d>);           // offsetof needs this

	// Context ########################################################

	export class context : public core
	{
	private:
		static constexpr u32 max_texture_count = 4096;
		static constexpr u32 max_mesh_count    = 4096;

		buffer*                  m_screenshot_buffer{nullptr};
		buffer                   m_screenshot_readback{};
		std::vector<memory_block> m_memory_blocks{};
		VkSwapchainKHR           m_swapchain{nullptr};
		VkSurfaceFormatKHR       m_surface_format{};
		VkExtent2D               m_swapchain_extent{};
		bool                     m_swapchain_transfer_src{false};
		u32                      swapchain_image_count{0};

		std::array<frame_slot, frames_in_flight> m_frames;

		bool m_needs_resize{false};

		// command buffer
		VkCommandPool                m_command_pool{nullptr};
		std::vector<VkCommandBuffer> m_command_buffers;
		u32                          m_command_buffer_index{0};

		// synchronization
		std::vector<VkSemaphore> m_image_available{};    // one per swapchain image
		std::vector<VkSemaphore> m_rendering_finished{}; // one per swapchain image

		VkSemaphore      m_in_flight_timeline{nullptr};
		std::vector<u64> m_in_flight_timeline_values;

		// images
		std::vector<VkImage>                            m_swapchain_images;
		std::vector<VkImageView>                        m_swapchain_image_views;
		std::array<texture_resource, max_texture_count> m_textures{};
		u32                                             m_texture_count{0};
		texture_id                                      m_white_texture{0};
		std::vector<mesh_resource>                      m_meshes{};
		u64 m_signal_value{0};     // timeline semaphore signal value for the current frame in flight
		u64 m_timeline_counter{0}; // timeline semaphore counter for the current frame in flight
		u32 m_currentframe{0};     // frame index for the current frame in flight

		// pipelines: [0] = triangle
		std::vector<pipeline_state> m_pipelines;
		pipeline_state              m_pipeline_2d{};
		pipeline_state              m_pipeline_mesh{};
		pipeline_state              m_pipeline_debug_lines{};
		std::vector<image_resource> m_depth_images{};
		VkFormat                    m_depth_format{default_depth_format};
		VkDescriptorSetLayout       m_texture_descriptor_layout{VK_NULL_HANDLE};
		VkDescriptorPool            m_texture_descriptor_pool{VK_NULL_HANDLE};
		VkDescriptorSetLayout       m_scene_descriptor_layout{VK_NULL_HANDLE};
		VkDescriptorPool            m_scene_descriptor_pool{VK_NULL_HANDLE};
		VkDeviceSize                m_max_storage_buffer_range{};
		light                        m_scene_light{
		  .position = {-2.0f, 4.0f, 3.0f}, .color = {1.0f, 0.95f, 0.85f}, .intensity = 2.5f, .radius = 10.0f};
		rgb<f32>       m_clear_rgb{default_clear_rgb};

		bool                                  vsync{true};

		// Device-level handles with a (device, handle, allocator) destroy function: destroy and reset.
		template<typename Handle, typename Fn>
		void destroy(Handle& handle, Fn destroy_fn) const noexcept
		{
			if (handle and m_device)
			{
				destroy_fn(m_device, handle, nullptr);
				handle = {};
			}
		}

		// impl/synchronization.cppm
		VkSemaphore create_semaphore(VkSemaphoreType type = VK_SEMAPHORE_TYPE_BINARY) const;
		void        assert_timeline(VkSemaphore semaphore) const;
		void        wait_for_timeline_semaphore(VkSemaphore semaphore, u64 value, u64 timeout = UINT64_MAX) const;
		[[nodiscard]] u64 get_timeline_semaphore_value(VkSemaphore semaphore) const;
		void              signal_timeline_semaphore(VkSemaphore semaphore, u64 value) const;
		std::expected<void, std::string> initialize_synchronization();
		void                             destroy_synchronization();
		std::expected<void, std::string> resize_synchronization();
		void                             deinitialize_synchronization();

	public:
		void set_vsync(bool enabled) noexcept { vsync = enabled; }

		void set_light(const light& source) noexcept { m_scene_light = source; }

		std::expected<void, std::string> initialize(HWND hWnd, u32 apiversion = VK_API_VERSION_1_3)
		{
			return core::initialize(hWnd, apiversion)
			  .and_then([this] { return initialize_swapchain(); })
			  .and_then([this] { return initialize_swapchain_images(); })
			  .and_then([this] { return initialize_depth(); })
			  .and_then([this] { return initialize_command_buffers(); })
			  .and_then([this] { return initialize_frames(); })
			  .and_then([this] { return initialize_synchronization(); })
			  .and_then([this] { return initialize_triangle_renderer(); })
			  .and_then([this] { return initialize_renderer2d(); })
			  .and_then([this] { return initialize_mesh_renderer(); })
			  .and_then([this] { return record_clear_commands(); });
		}

		void deinitialize()
		{
			if (m_device != VK_NULL_HANDLE)
				vkDeviceWaitIdle(m_device);

			deinitialize_synchronization();
			deinitialize_renderer2d();
			deinitialize_mesh_renderer();
			deinitialize_meshes();
			deinitialize_frames();
			deinitialize_triangle_renderer();
			deinitialize_command_buffers();
			deinitialize_swapchain_images();
			deinitialize_depth();
			deinitialize_textures();
			if (m_screenshot_readback.handle != VK_NULL_HANDLE)
				destroy_buffer(m_screenshot_readback);
			deinitialize_memory_blocks();
			deinitialize_swapchain();
			core::deinitialize();
		}

		[[nodiscard]] bool resize()
		{
			const auto caps = query_surface_capabilities();
			if (not caps or caps->currentExtent.width == 0 or caps->currentExtent.height == 0)
				return false;

			vkDeviceWaitIdle(m_device);

			if (auto result = resize_swapchain()
								.and_then([this] { return resize_swapchain_images(); })
								.and_then([this] { return resize_depth(); })
								.and_then([this] { return resize_synchronization(); });
				not result)
			{
				log::println("resize failed: {}", result.error());
				return false;
			}


			for (auto& frame : m_frames)
			{
				destroy(frame.image_available, vkDestroySemaphore);
				frame.image_available = create_semaphore();
				if (frame.image_available == VK_NULL_HANDLE)
					return false;
				frame.timeline_value = 0;
			}

			m_timeline_counter = 0;
			m_currentframe     = 0;
			m_needs_resize     = false;


			return true;
		}

		[[nodiscard]] bool needs_resize() const noexcept { return m_needs_resize; }

		[[nodiscard]] const light& get_light() const noexcept { return m_scene_light; }

		bool draw(std::span<const vertex2d> batch = {}, std::span<const mesh_draw> meshes = {},
			  rgb<f32> clear_rgb = default_clear_rgb, const matrix::mat4& view_projection = {},
			  std::span<const debug_line_vertex> debug_lines = {});

		[[nodiscard]] std::expected<image_rgb, std::string> screenshot(
		  std::span<const vertex2d> batch = {}, std::span<const mesh_draw> meshes = {},
		  generic_color<f32, 3> clear_rgb = default_clear_rgb, const matrix::mat4& view_projection = {},
		  std::span<const debug_line_vertex> debug_lines = {});

	private:
	private:
		[[nodiscard]] std::optional<u32> find_memory_type(
		  u32 type_filter, VkMemoryPropertyFlags want, VkMemoryPropertyFlags preferred = 0) const;

		struct memory_allocation
		{
			VkDeviceMemory        memory{};
			VkDeviceSize          offset{};
			VkDeviceSize          size{};
			VkMemoryPropertyFlags properties{};
			void*                 mapped{};
			u32                   block{};
		};

		[[nodiscard]] static std::optional<VkDeviceSize> take_memory_range(
		  memory_block& block, VkDeviceSize size, VkDeviceSize alignment);

		[[nodiscard]] std::expected<memory_allocation, std::string> allocate_memory(
		  VkDeviceSize size, VkDeviceSize alignment, u32 type_filter, VkMemoryPropertyFlags required,
		  VkMemoryPropertyFlags preferred, bool image_memory, std::string_view label);

		void release_memory(u32 block_index, VkDeviceSize offset, VkDeviceSize size) noexcept;

		void deinitialize_memory_blocks() noexcept;

	private:
		// ############################################################
		// Buffer #####################################################
		// impl/buffer.cppm

		// Creates a persistently mapped host-visible buffer. Cleans up after itself on failure.
		std::expected<void, std::string> create_buffer(
		  VkDeviceSize size, VkBufferUsageFlags usage, buffer& out, std::string_view label,
		  VkMemoryPropertyFlags required  = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		  VkMemoryPropertyFlags preferred = 0);

		void destroy_buffer(buffer& buf) noexcept;

		[[nodiscard]] std::expected<buffer, std::string> upload(
		  std::span<const std::byte> data, VkBufferUsageFlags usage, [[maybe_unused]] VkMemoryPropertyFlags properties);
		[[nodiscard]] std::expected<buffer, std::string> upload(
		  std::span<const f32> data, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties);

		// ############################################################
		// Instance ###################################################
		// impl/instance.cppm

		// ############################################################
		// Debug ######################################################
		// impl/debug.cppm

		void set_debug_name([[maybe_unused]] VkDevice dev, u64 handle, VkObjectType type, std::string_view name) noexcept;

		// ############################################################
		// Surface ####################################################
		// impl/surface.cppm

		[[nodiscard]] bool surface_extent_changed() const;

		// ############################################################
		// Device #####################################################
		// impl/device.cppm

		// ############################################################
		// Swapchain ##################################################
		// impl/swapchain.cppm

		std::expected<void, std::string> initialize_swapchain();

		std::expected<void, std::string> resize_swapchain();

		void deinitialize_swapchain();

		std::expected<void, std::string> initialize_swapchain_images();
		std::expected<void, std::string> resize_swapchain_images();
		void                             deinitialize_swapchain_images();

		[[nodiscard]] VkImage     get_swapchain_image(u32 index) const;
		[[nodiscard]] VkImageView get_swapchain_image_view(u32 index) const;

		// ############################################################
		// Image resources ############################################
		// impl/image.cppm

		void update_texture_descriptor(texture_resource& texture) const;
		[[nodiscard]] std::expected<texture_id, std::string> register_texture(image_resource& image);
		std::expected<void, std::string> initialize_texture_descriptor();
		void destroy_image(image_resource& image) noexcept;
		void destroy_texture_resources() noexcept;
		void deinitialize_textures();
		[[nodiscard]] const texture_resource* find_texture(texture_id id) const noexcept;

		// Mesh resources #############################################
		// impl/mesh.cppm

		[[nodiscard]] const mesh_resource* find_mesh(mesh_id id) const noexcept;
		void deinitialize_meshes() noexcept;

		// ############################################################
		// Command buffers ############################################
		// impl/command_buffer.cppm

		std::expected<void, std::string> allocate_command_buffers(std::span<VkCommandBuffer> out) const;
		std::expected<void, std::string> initialize_command_buffers();
		void                             deinitialize_command_buffers();
		[[nodiscard]] VkCommandBuffer&   get_command_buffer(u32 index);

		VkResult submit(VkSemaphore wait, VkCommandBuffer cmd, VkSemaphore rendering_finished, u64 signal_value) const;
		VkResult submit_command() const;
		VkResult submit_frame(const frame_slot& frame, u32 image_index, u64 signal_value) const;

		// Barrier (acquire -> attachment), dynamic rendering with a clear and `draw`, barrier (attachment -> present).
		template<std::invocable<VkCommandBuffer> Draw>
		std::expected<void, std::string> record_commands(
		  VkCommandBuffer cmd, VkCommandBufferUsageFlags usage, u32 image_index, VkExtent2D extent,
		  const generic_color<f32, 3>& clear_rgb, Draw&& draw)
		{
			const VkCommandBufferBeginInfo begin_info{
			  .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
			  .flags = usage,
			};
			if (auto result = vkBeginCommandBuffer(cmd, &begin_info); result != VK_SUCCESS)
				return std::unexpected(std::format("Failed to begin command buffer: {}", string_VkResult(result)));

			// srcStage matches the acquire semaphore's wait stage
			transition_image(
			  cmd,
			  m_swapchain_images[image_index],
			  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
			  VK_ACCESS_2_NONE,
			  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
			  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			  VK_IMAGE_LAYOUT_UNDEFINED,
			  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

			VkClearValue clear_value{};
			clear_value.color = {{clear_rgb.r, clear_rgb.g, clear_rgb.b, 1.0f}};

			const VkRenderingAttachmentInfo color_attachment{
			  .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
			  .imageView   = m_swapchain_image_views[image_index],
			  .imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL,
			  .loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
			  .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
			  .clearValue  = clear_value,
			};

			image_resource* depth = image_index < m_depth_images.size() ? &m_depth_images[image_index] : nullptr;
			const bool has_depth = depth != nullptr and depth->handle != VK_NULL_HANDLE and depth->view != VK_NULL_HANDLE;

			VkRenderingAttachmentInfo depth_attachment{
			  .sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
			  .imageView   = has_depth ? depth->view : VK_NULL_HANDLE,
			  .imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			  .loadOp      = VK_ATTACHMENT_LOAD_OP_CLEAR,
			  .storeOp     = VK_ATTACHMENT_STORE_OP_STORE,
			  .clearValue  = {.depthStencil = {1.0f, 0}},
			};

			if (has_depth)
			{
				// Contents are always cleared, so discarding the previous frame's layout is fine.
				transition_image(
				  cmd,
				  depth->handle,
				  VK_PIPELINE_STAGE_2_NONE,
				  VK_ACCESS_2_NONE,
				  VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
				  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				  VK_IMAGE_LAYOUT_UNDEFINED,
				  VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
				  VK_IMAGE_ASPECT_DEPTH_BIT);
			}

			const VkRect2D        render_area{{0, 0}, extent};
			const VkRenderingInfo render_info{
			  .sType                = VK_STRUCTURE_TYPE_RENDERING_INFO,
			  .renderArea           = render_area,
			  .layerCount           = 1,
			  .colorAttachmentCount = 1,
			  .pColorAttachments    = &color_attachment,
			  .pDepthAttachment     = has_depth ? &depth_attachment : nullptr,
			};

			vkCmdBeginRendering(cmd, &render_info);

			const VkViewport viewport{
			  0.0f, 0.0f, static_cast<f32>(extent.width), static_cast<f32>(extent.height), 0.0f, 1.0f};
			vkCmdSetViewport(cmd, 0, 1, &viewport);
			vkCmdSetScissor(cmd, 0, 1, &render_area);

			std::invoke(std::forward<Draw>(draw), cmd);

			vkCmdEndRendering(cmd);

			if (m_screenshot_buffer)
			{
				transition_image(
				  cmd,
				  m_swapchain_images[image_index],
				  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
				  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
				  VK_PIPELINE_STAGE_2_COPY_BIT,
				  VK_ACCESS_2_TRANSFER_READ_BIT,
				  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

				const VkBufferImageCopy copy_region{
				  .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
				  .imageExtent      = {extent.width, extent.height, 1},
				};
				vkCmdCopyImageToBuffer(
				  cmd,
				  m_swapchain_images[image_index],
				  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				  m_screenshot_buffer->handle,
				  1,
				  &copy_region);

				transition_image(
				  cmd,
				  m_swapchain_images[image_index],
				  VK_PIPELINE_STAGE_2_COPY_BIT,
				  VK_ACCESS_2_TRANSFER_READ_BIT,
				  VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
				  VK_ACCESS_2_NONE,
				  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				  VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
			}
			else
			{
				// Render writes become visible to presentation through the semaphore.
				transition_image(
				  cmd,
				  m_swapchain_images[image_index],
				  VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
				  VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
				  VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
				  VK_ACCESS_2_NONE,
				  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				  VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
			}

			if (auto result = vkEndCommandBuffer(cmd); result != VK_SUCCESS)
				return std::unexpected(std::format("Failed to end command buffer: {}", string_VkResult(result)));

			return {};
		}

		// Pipelines #################################################
		// impl/pipeline.cppm

		std::expected<pipeline_state, std::string> create_pipeline(
		  VkShaderModule vertex, VkShaderModule fragment, std::span<const VkVertexInputBindingDescription> bindings = {},
		  std::span<const VkVertexInputAttributeDescription> attributes = {}, const pipeline_desc& desc = {}) const;
		void destroy_pipeline(pipeline_state& state) const noexcept;
		void deinitialize_pipelines();

		// impl/renderer.cppm
		void draw_triangles(VkCommandBuffer cmd) const;

		// Pre-records the static command buffers (not used by draw(), which records per frame).
		std::expected<void, std::string> record_clear_commands();
		std::expected<void, std::string> record_frame(
		  const frame_slot& frame, u32 image_index, std::span<const mesh_draw> meshes,
		  const matrix::mat4& view_projection);
		std::expected<void, std::string> upload_mesh_instances(frame_slot& frame, std::span<const mesh_draw> meshes);
		std::expected<void, std::string> upload_debug_lines(
		  frame_slot& frame, std::span<const debug_line_vertex> debug_lines);
		std::expected<void, std::string> initialize_debug_line_pipeline();

		std::expected<void, std::string> build_triangle_renderer();

		std::expected<void, std::string> initialize_triangle_renderer();
		void deinitialize_triangle_renderer();

		// ############################################################
		// Frames #####################################################

		std::expected<void, std::string> initialize_frames()
		{
			assert::check(m_device != VK_NULL_HANDLE, "Vulkan device must be created before initializing frames");
			assert::check(m_command_pool != VK_NULL_HANDLE, "Command pool must be created before initializing frames");

			// Allocate every command buffer first and store them immediately, so a later
			// failure can always free them through deinitialize_frames().
			std::array<VkCommandBuffer, frames_in_flight> cmds{};
			if (auto result = allocate_command_buffers(cmds); not result)
				return result;

			for (u32 i = 0; i < frames_in_flight; ++i)
				m_frames[i] = frame_slot{.cmd = cmds[i]};

			for (auto& frame : m_frames)
			{
				frame.image_available = create_semaphore();
				if (frame.image_available == VK_NULL_HANDLE)
				{
					deinitialize_frames();
					return std::unexpected("Failed to create image_available semaphore");
				}

				auto result = create_buffer(
				  sizeof(vertex2d) * max_batch_vertices, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, frame.batch, "frame batch");
				if (result)
					result = create_buffer(
					  sizeof(scene_uniform), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, frame.scene, "scene uniform");
				if (result)
					result = create_buffer(
					  sizeof(mesh_instance) * 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
					  frame.mesh_instances, "mesh instances");

				if (not result)
				{
					deinitialize_frames();
					return result;
				}
			}

			return {};
		}

		void deinitialize_frames()
		{
			if (m_device == VK_NULL_HANDLE)
				return;

			vkDeviceWaitIdle(m_device);

			std::array<VkCommandBuffer, frames_in_flight> cmds{};
			u32                                           cmd_count{0};

			for (auto& frame : m_frames)
			{
				if (frame.cmd != VK_NULL_HANDLE)
					cmds[cmd_count++] = frame.cmd;

				destroy(frame.image_available, vkDestroySemaphore);
				destroy_buffer(frame.batch);
				destroy_buffer(frame.scene);
				destroy_buffer(frame.mesh_instances);
				destroy_buffer(frame.debug_lines);

				frame = {};
			}

			if (cmd_count > 0 and m_command_pool != VK_NULL_HANDLE)
				vkFreeCommandBuffers(m_device, m_command_pool, cmd_count, cmds.data());
		}

		void upload_batch(frame_slot& frame, std::span<const vertex2d> batch) const noexcept;

		// ############################################################
		// Renderer 2D ################################################

		std::expected<void, std::string> initialize_renderer2d();
		void deinitialize_renderer2d();

		// ############################################################
		// Depth buffer ###############################################
		// impl/image.cppm

		std::expected<void, std::string> initialize_depth();
		std::expected<void, std::string> resize_depth();
		void deinitialize_depth() noexcept;

		// ############################################################
		// Renderer 3D ################################################

		std::expected<void, std::string> initialize_scene_descriptors();
		std::expected<void, std::string> initialize_mesh_renderer();
		void deinitialize_mesh_renderer();

	public:
		std::expected<texture_id, std::string> upload_image(const image_rgba& image);
		[[nodiscard]] std::expected<texture_id, std::string> load_texture(const fs::path& path);
		[[nodiscard]] texture_id default_texture() const noexcept;
		[[nodiscard]] std::expected<mesh_id, std::string> upload_mesh(const mesh& source);

	}; // class context

} // namespace deckard::vulkan
