export module deckard.vulkan.common;

import std;
import deckard.types;
import deckard.vec;
import deckard.colors;
import deckard.matrix;

namespace deckard::vulkan
{

	export struct vertex2d
	{
		vec::vec2 v;
		vec::vec2 uv;
		u32       rgba;       // r | g<<8 | b<<16 | a<<24 -> bytes R,G,B,A in memory (little-endian)
		u32       texture_id; // Index into the context's stable texture table
	};

	export struct debug_line_vertex
	{
		vec::vec3 position;
		u32       rgba;
	};
	static_assert(std::is_standard_layout_v<debug_line_vertex>);

	export inline constexpr u32 max_batch_vertices = 3u * 32768u; // multiple of 3, ~2.25 MiB per frame slot

	export struct texture_id
	{
		u32 value{std::numeric_limits<u32>::max()};

		[[nodiscard]] explicit operator bool() const noexcept { return value != std::numeric_limits<u32>::max(); }

		[[nodiscard]] friend bool operator==(texture_id, texture_id) noexcept = default;
	};

	export struct mesh_id
	{
		u32 value{std::numeric_limits<u32>::max()};

		[[nodiscard]] explicit operator bool() const noexcept { return value != std::numeric_limits<u32>::max(); }

		[[nodiscard]] friend bool operator==(mesh_id, mesh_id) noexcept = default;
	};

	// One 3D draw submitted for the current frame.
	export struct mesh_draw
	{
		mesh_id             id{};
		texture_id          texture{};
		matrix::mat4             model{};  // column-major model transform
		std::array<vec::vec4, 3> normal{}; // columns of the inverse-transpose of the model matrix
		generic_color<f32, 3>    color{1.0f, 1.0f, 1.0f};
		f32                      emissive{0.0f};
	};
};
