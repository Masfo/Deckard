module;
#include <Windows.h>
#include <vulkan/vk_enum_string_helper.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;

import std;
import deckard.assert;
import deckard.types;

namespace deckard::vulkan
{
	std::optional<u32> context::find_memory_type(
	  u32 type_filter, VkMemoryPropertyFlags want, VkMemoryPropertyFlags preferred) const
	{
		VkPhysicalDeviceMemoryProperties mem_properties{};
		vkGetPhysicalDeviceMemoryProperties(m_physical_device, &mem_properties);

		std::optional<u32> fallback;
		for (u32 i = 0; i < mem_properties.memoryTypeCount; ++i)
			if ((type_filter & (1 << i)) and (mem_properties.memoryTypes[i].propertyFlags & want) == want)
			{
				if (preferred != 0 and (mem_properties.memoryTypes[i].propertyFlags & preferred) == preferred)
					return i;
				if (not fallback)
					fallback = i;
			}
		return fallback;
	}

	std::optional<VkDeviceSize> context::take_memory_range(
	  memory_block& block, VkDeviceSize size, VkDeviceSize alignment)
	{
		for (std::size_t i = 0; i < block.free_ranges.size(); ++i)
		{
			const memory_range range = block.free_ranges[i];
			const VkDeviceSize offset = (range.offset + alignment - 1) & ~(alignment - 1);
			if (offset < range.offset or offset - range.offset > range.size or size > range.size - (offset - range.offset))
				continue;

			block.free_ranges.erase(block.free_ranges.begin() + i);
			if (offset > range.offset)
				block.free_ranges.push_back({range.offset, offset - range.offset});
			const VkDeviceSize end = offset + size;
			if (end < range.offset + range.size)
				block.free_ranges.push_back({end, range.offset + range.size - end});
			return offset;
		}
		return std::nullopt;
	}

	std::expected<context::memory_allocation, std::string> context::allocate_memory(
	  VkDeviceSize size, VkDeviceSize alignment, u32 type_filter, VkMemoryPropertyFlags required,
	  VkMemoryPropertyFlags preferred, bool image_memory, std::string_view label)
	{
		const auto memory_type = find_memory_type(type_filter, required, preferred);
		if (not memory_type)
			return std::unexpected(std::format("Failed to find suitable memory type for {}", label));

		VkPhysicalDeviceMemoryProperties memory_properties{};
		vkGetPhysicalDeviceMemoryProperties(m_physical_device, &memory_properties);
		const VkMemoryPropertyFlags properties = memory_properties.memoryTypes[*memory_type].propertyFlags;

		for (u32 i = 0; i < m_memory_blocks.size(); ++i)
		{
			auto& block = m_memory_blocks[i];
			if (block.memory_type != *memory_type or block.image_memory != image_memory)
				continue;
			if (auto offset = take_memory_range(block, size, alignment))
				return memory_allocation{
				  block.memory, *offset, size, block.properties,
				  block.mapped ? static_cast<std::byte*>(block.mapped) + *offset : nullptr, i};
		}

		// Keep small resources in reusable blocks; image and buffer pools stay separate for
		// bufferImageGranularity requirements.
		constexpr VkDeviceSize small_allocation_threshold = 1024 * 1024;
		const VkDeviceSize    block_size = std::max(size, small_allocation_threshold);
		const VkMemoryAllocateInfo allocate_info{
		  .sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		  .allocationSize  = block_size,
		  .memoryTypeIndex = *memory_type,
		};

		memory_block block{
		  .size         = block_size,
		  .memory_type  = *memory_type,
		  .properties   = properties,
		  .image_memory = image_memory,
		  .free_ranges  = {{0, block_size}},
		};
		if (VkResult result = vkAllocateMemory(m_device, &allocate_info, nullptr, &block.memory); result != VK_SUCCESS)
			return std::unexpected(
			  std::format("Failed to allocate {} memory block: {}", label, string_VkResult(result)));

		if (not image_memory and (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0)
			if (VkResult result = vkMapMemory(m_device, block.memory, 0, VK_WHOLE_SIZE, 0, &block.mapped);
				result != VK_SUCCESS)
			{
				vkFreeMemory(m_device, block.memory, nullptr);
				return std::unexpected(
				  std::format("Failed to map {} memory block: {}", label, string_VkResult(result)));
			}

		m_memory_blocks.push_back(std::move(block));
		const u32 block_index = static_cast<u32>(m_memory_blocks.size() - 1);
		auto&    stored_block = m_memory_blocks.back();
		const auto offset = take_memory_range(stored_block, size, alignment);
		assert::check(offset.has_value(), "New Vulkan memory block could not satisfy its first allocation");
		return memory_allocation{
		  stored_block.memory, *offset, size, stored_block.properties,
		  stored_block.mapped ? static_cast<std::byte*>(stored_block.mapped) + *offset : nullptr, block_index};
	}

	void context::release_memory(u32 block_index, VkDeviceSize offset, VkDeviceSize size) noexcept
	{
		if (block_index >= m_memory_blocks.size() or size == 0)
			return;

		auto& block = m_memory_blocks[block_index];
		block.free_ranges.push_back({offset, size});
		std::ranges::sort(block.free_ranges, {}, &memory_range::offset);

		std::vector<memory_range> merged;
		merged.reserve(block.free_ranges.size());
		for (const auto& range : block.free_ranges)
		{
			if (not merged.empty() and merged.back().offset + merged.back().size >= range.offset)
				merged.back().size = std::max(
				  merged.back().offset + merged.back().size, range.offset + range.size) - merged.back().offset;
			else
				merged.push_back(range);
		}
		block.free_ranges = std::move(merged);
	}

	void context::deinitialize_memory_blocks() noexcept
	{
		for (auto& block : m_memory_blocks)
		{
			if (block.mapped != nullptr)
				vkUnmapMemory(m_device, block.memory);
			if (block.memory != VK_NULL_HANDLE)
				vkFreeMemory(m_device, block.memory, nullptr);
		}
		m_memory_blocks.clear();
	}
}
