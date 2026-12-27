module;
#include <Windows.h>
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>

module deckard.vulkan;

import std;
import deckard.mesh;
import deckard.types;

namespace deckard::vulkan
{
	[[nodiscard]] const mesh_resource* context::find_mesh(mesh_id id) const noexcept
	{
		if (not id or id.value >= m_meshes.size())
			return nullptr;
		return &m_meshes[id.value];
	}

	void context::deinitialize_meshes() noexcept
	{
		if (m_device == VK_NULL_HANDLE)
			return;

		for (auto& mesh : m_meshes)
		{
			destroy_buffer(mesh.vertex);
			destroy_buffer(mesh.index);
		}
		m_meshes.clear();
	}

	[[nodiscard]] std::expected<mesh_id, std::string> context::upload_mesh(const mesh& source)
	{
		if (m_device == VK_NULL_HANDLE)
			return std::unexpected("Vulkan device must be initialized before uploading meshes");
		if (source.empty())
			return std::unexpected("Mesh must contain both vertices and indices");
		if (source.vertices.size() > std::numeric_limits<u32>::max()
			or source.indices.size() > std::numeric_limits<u32>::max())
			return std::unexpected("Mesh has too many vertices or indices");
		if (std::ranges::any_of(source.indices, [&](u32 index) { return index >= source.vertices.size(); }))
			return std::unexpected("Mesh index references a vertex outside the vertex array");
		if (m_meshes.size() >= max_mesh_count)
			return std::unexpected("Mesh table is full");

		mesh_resource resource{};
		if (auto result = create_buffer(
			  source.vertices.size() * sizeof(mesh_vertex),
			  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
			  resource.vertex,
			  "mesh vertex");
			not result)
			return std::unexpected(std::move(result.error()));

		if (auto result = create_buffer(
			  source.indices.size() * sizeof(u32), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, resource.index, "mesh index");
			not result)
		{
			destroy_buffer(resource.vertex);
			return std::unexpected(std::move(result.error()));
		}

		std::memcpy(resource.vertex.mapped, source.vertices.data(), source.vertices.size() * sizeof(mesh_vertex));
		std::memcpy(resource.index.mapped, source.indices.data(), source.indices.size() * sizeof(u32));
		resource.index_count = static_cast<u32>(source.indices.size());

		m_meshes.push_back(resource);
		return mesh_id{static_cast<u32>(m_meshes.size() - 1)};
	}
}
