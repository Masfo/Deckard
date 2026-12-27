module;
#include <Windows.h>
#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;

import std;
import deckard.types;

namespace deckard::vulkan
{
	std::expected<void, std::string> context::create_buffer(
	  VkDeviceSize size, VkBufferUsageFlags usage, buffer& out, std::string_view label,
	  VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred)
	{
		const VkBufferCreateInfo buffer_info{
		  .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		  .size        = size,
		  .usage       = usage,
		  .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
		};

		if (auto r = vkCreateBuffer(m_device, &buffer_info, nullptr, &out.handle); r != VK_SUCCESS)
		{
			destroy_buffer(out);
			return std::unexpected(std::format("Failed to create {} buffer: {}", label, string_VkResult(r)));
		}

		VkMemoryRequirements requirements{};
		vkGetBufferMemoryRequirements(m_device, out.handle, &requirements);

		auto allocation = allocate_memory(
		  requirements.size, requirements.alignment, requirements.memoryTypeBits, required, preferred, false, label);
		if (not allocation)
		{
			destroy_buffer(out);
			return std::unexpected(std::move(allocation.error()));
		}

		out.memory            = allocation->memory;
		out.memory_offset     = allocation->offset;
		out.allocation_size   = allocation->size;
		out.allocation_block  = allocation->block;
		out.memory_properties = allocation->properties;
		out.mapped            = allocation->mapped;

		if (auto r = vkBindBufferMemory(m_device, out.handle, out.memory, out.memory_offset); r != VK_SUCCESS)
		{
			destroy_buffer(out);
			return std::unexpected(std::format("Failed to bind {} memory: {}", label, string_VkResult(r)));
		}

		if ((required & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0 and out.mapped == nullptr)
		{
			destroy_buffer(out);
			return std::unexpected(std::format("{} buffer memory was not mapped", label));
		}

		out.size = size;
		set_debug_name(
		  m_device, reinterpret_cast<u64>(out.handle), VK_OBJECT_TYPE_BUFFER,
		  std::format("buffer_alloc: {}", label).c_str());
		return {};
	}

	void context::destroy_buffer(buffer& buf) noexcept
	{
		if (buf.handle != VK_NULL_HANDLE)
			vkDestroyBuffer(m_device, buf.handle, nullptr);
		release_memory(buf.allocation_block, buf.memory_offset, buf.allocation_size);
		buf = {};
	}

	[[nodiscard]] std::expected<buffer, std::string> context::upload(
	  std::span<const std::byte> data, VkBufferUsageFlags usage, [[maybe_unused]] VkMemoryPropertyFlags properties)
	{
		buffer buf{};
		if (auto result = create_buffer(data.size(), usage, buf, "upload buffer"); not result)
			return std::unexpected(std::format("Failed to create buffer: {}", result.error()));
		if (buf.mapped == nullptr)
		{
			destroy_buffer(buf);
			return std::unexpected("Upload buffer allocation is not host-visible");
		}
		std::memcpy(buf.mapped, data.data(), data.size());
		return buf;
	}

	[[nodiscard]] std::expected<buffer, std::string> context::upload(
	  std::span<const f32> data, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties)
	{
		return upload(std::as_bytes(data), usage, properties);
	}
}
