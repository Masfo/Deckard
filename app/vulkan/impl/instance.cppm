module;
#include <Windows.h>
#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;
import :core;
import :utility;

import std;
import deckard.debug;
import deckard.types;
import deckard.assert;
import deckard.as;

namespace deckard::vulkan
{
	[[nodiscard]] VkInstance core::instance() const noexcept { return m_instance; }

	std::expected<void, std::string> core::initialize_instance(u32 minimum_apiversion)
	{
		auto extensions = enumerate<VkExtensionProperties>(
		  [](u32* count, VkExtensionProperties* items)
		  { return vkEnumerateInstanceExtensionProperties(nullptr, count, items); });
		if (not extensions)
			return std::unexpected("Failed to enumerate instance extensions");
		m_available_extensions = std::move(*extensions);

		auto layers = enumerate<VkLayerProperties>(
		  [](u32* count, VkLayerProperties* items) { return vkEnumerateInstanceLayerProperties(count, items); });
		if (not layers)
			return std::unexpected("Failed to enumerate validator layers");
		m_available_layers = std::move(*layers);

		const VkApplicationInfo app_info{
		  .sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO,
		  .pApplicationName   = "Deckard",
		  .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
		  .pEngineName        = "Deckard",
#ifndef _DEBUG
		  .engineVersion = VK_MAKE_VERSION(
			deckard_build::build::major, deckard_build::build::minor, deckard_build::build::patch),
#endif
		  .apiVersion = minimum_apiversion,
		};

		const std::array<const char*, 5> required_extensions{
		  VK_KHR_SURFACE_EXTENSION_NAME,
		  VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
		  VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
		  // VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME,
		  // VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME,
		  VK_EXT_DEBUG_REPORT_EXTENSION_NAME,
		  VK_EXT_DEBUG_UTILS_EXTENSION_NAME};

		std::vector<const char*> enabled_layers;
#ifdef _DEBUG
		constexpr const char* validation_layer = "VK_LAYER_KHRONOS_validation";
		constexpr const char* crash_diagnostic_layer = "VK_LAYER_LUNARG_crash_diagnostic";
		enabled_layers.push_back(validation_layer);
		if (has_name(m_available_layers, crash_diagnostic_layer, layer_name))
			enabled_layers.push_back(crash_diagnostic_layer);
#endif

		for (const char* extension : required_extensions)
			if (not has_name(m_available_extensions, extension, extension_name))
				return std::unexpected(std::format("Required extension not found: {}", extension));

		for (const char* layer : enabled_layers)
			if (not has_name(m_available_layers, layer, layer_name))
				return std::unexpected(std::format("Required layer not found: {}", layer));

		const VkInstanceCreateInfo instance_info{
		  .sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
		  .pApplicationInfo        = &app_info,
		  .enabledLayerCount       = as<u32>(enabled_layers.size()),
		  .ppEnabledLayerNames     = enabled_layers.data(),
		  .enabledExtensionCount   = as<u32>(required_extensions.size()),
		  .ppEnabledExtensionNames = required_extensions.data(),
		};

		switch (const VkResult result = vkCreateInstance(&instance_info, nullptr, &m_instance))
		{
			case VK_SUCCESS: return {};
			case VK_ERROR_INCOMPATIBLE_DRIVER: return std::unexpected("Vulkan driver is not compatible.");
			case VK_ERROR_EXTENSION_NOT_PRESENT: return std::unexpected("Vulkan extension not present.");
			case VK_ERROR_LAYER_NOT_PRESENT: return std::unexpected("Vulkan layer not present.");
			default: return std::unexpected(std::format("Failed to create Vulkan instance: {}", string_VkResult(result)));
		}
	}

	void core::deinitialize_instance()
	{
		if (m_instance)
		{
			vkDestroyInstance(m_instance, nullptr);
			m_instance = VK_NULL_HANDLE;
		}
	}

} // namespace deckard::vulkan
