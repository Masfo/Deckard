module;
#include <Windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

export module deckard.vulkan:core;

import std;
import deckard.log;
import deckard.types;

namespace deckard::vulkan
{
	export class core
	{
	public:
		using debug_callback_t = void(std::string_view, std::string_view, std::string_view);

		[[nodiscard]] VkPhysicalDevice physical_device() const noexcept { return m_physical_device; }
		[[nodiscard]] VkQueue graphics_queue() const noexcept { return m_graphics_queue; }

		void set_debug_callback(std::move_only_function<debug_callback_t> callback)
		{
			debug_callback = std::move(callback);
		}

		[[nodiscard]] static constexpr bool version_at_least(u32 version, u32 major, u32 minor) noexcept
		{
			return VK_API_VERSION_MAJOR(version) > major
				   or (VK_API_VERSION_MAJOR(version) == major and VK_API_VERSION_MINOR(version) >= minor);
		}

		std::expected<void, std::string> initialize(HWND hwnd, u32 api_version = VK_API_VERSION_1_3)
		{
			if (not version_at_least(api_version, 1, 3))
				return std::unexpected(std::format(
				  "Vulkan 1.3 or newer is required, requested {}.{}",
				  VK_API_VERSION_MAJOR(api_version),
				  VK_API_VERSION_MINOR(api_version)));

			u32 instance_version{};
			if (vkEnumerateInstanceVersion(&instance_version) != VK_SUCCESS)
				return std::unexpected("Failed to enumerate Vulkan instance version");

			if (not version_at_least(instance_version, 1, 3))
				return std::unexpected(std::format(
				  "Vulkan loader/runtime reports {}.{}.{}, 1.3 is required",
				  VK_API_VERSION_MAJOR(instance_version),
				  VK_API_VERSION_MINOR(instance_version),
				  VK_API_VERSION_PATCH(instance_version)));

			log::println("Vulkan instance version: {}.{}.{}",
						 VK_API_VERSION_MAJOR(instance_version),
						 VK_API_VERSION_MINOR(instance_version),
						 VK_API_VERSION_PATCH(instance_version));

			minimum_api_version = api_version;
			return initialize_instance(minimum_api_version)
			  .and_then([this] { return initialize_debug(); })
			  .and_then([this, hwnd] { return initialize_surface(hwnd); })
			  .and_then([this] { return initialize_device(); });
		}

		void deinitialize()
		{
			deinitialize_device();
			deinitialize_surface();
			deinitialize_debug();
			deinitialize_instance();
		}

	protected:
		VkInstance               m_instance{VK_NULL_HANDLE};
		VkDevice                 m_device{VK_NULL_HANDLE};
		VkPhysicalDevice         m_physical_device{VK_NULL_HANDLE};
		bool                     m_unified_image_layouts{false};
		VkQueue                  m_graphics_queue{VK_NULL_HANDLE};
		u32                      m_graphics_queue_family_index{0};
		VkSurfaceKHR             m_surface{VK_NULL_HANDLE};
		VkSurfaceCapabilitiesKHR m_surface_capabilities{};
		u32                      minimum_api_version{VK_API_VERSION_1_3};

		std::vector<VkLayerProperties>     m_available_layers;
		std::vector<VkExtensionProperties> m_available_extensions;
		std::vector<VkExtensionProperties> m_device_extensions;

		VkDebugUtilsMessengerEXT                  debug_messenger{VK_NULL_HANDLE};
		std::move_only_function<debug_callback_t> debug_callback;
		PFN_vkCreateDebugUtilsMessengerEXT        vkCreateDebugUtilsMessengerEXT{};
		PFN_vkSubmitDebugUtilsMessageEXT          vkSubmitDebugUtilsMessageEXT{};
		PFN_vkDestroyDebugUtilsMessengerEXT       vkDestroyDebugUtilsMessengerEXT{};

		template<typename Pfn>
		[[nodiscard]] Pfn load_instance_proc(const char* name) const noexcept
		{
			return reinterpret_cast<Pfn>(vkGetInstanceProcAddr(m_instance, name));
		}

		[[nodiscard]] VkInstance instance() const noexcept;
		std::expected<void, std::string> initialize_instance(u32 api_version);
		void deinitialize_instance();

		static VKAPI_ATTR VkBool32 VKAPI_CALL static_debug_callback(
		  VkDebugUtilsMessageSeverityFlagBitsEXT message_severity, VkDebugUtilsMessageTypeFlagsEXT message_type,
		  const VkDebugUtilsMessengerCallbackDataEXT* callback_data, void* userdata);
		std::expected<void, std::string> initialize_debug_functions();
		std::expected<void, std::string> initialize_debug();
		void deinitialize_debug();

		std::expected<void, std::string> initialize_surface(HWND hwnd);
		[[nodiscard]] std::expected<VkSurfaceCapabilitiesKHR, VkResult> query_surface_capabilities() const noexcept;
		std::expected<void, std::string> update_surface_capabilities();
		void deinitialize_surface();
		[[nodiscard]] VkSurfaceFormatKHR select_surface_format() const;
		[[nodiscard]] bool can_present_win32(u32 queue_family_index) const;
		std::expected<u32, std::string> select_queue_family_index();

		std::expected<void, std::string> select_physical_device();
		void log_device_info() const;
		std::expected<void, std::string> create_device();
		[[nodiscard]] VkDevice device() const noexcept;
		std::expected<void, std::string> initialize_device();
		void deinitialize_device();
	};
}
