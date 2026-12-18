export module deckard.geometry:frustum;

import :plane;
import :aabb;

import deckard.types;
import deckard.math.utils;
import deckard.vec;

namespace deckard::geometry
{
	using namespace deckard::math;

	enum class frustum_plane
	{
		left   = 0,
		right  = 1,
		bottom = 2,
		top    = 3,
		near   = 4,
		far    = 5
	};

	export struct frustum
	{
		std::array<plane, 6> planes; // left, right, bottom, top, near, far

		[[nodiscard]] constexpr bool contains(vec3 const& point) const noexcept
		{
			for (const auto& p : planes)
			{
				if (p.distance_to(point) < 0.0f)
				{
					return false;
				}
			}
			return true;
		}
	};


	export bool intersects(const frustum& f, const aabb& box) noexcept
	{
		for (const auto& p : f.planes)
		{
			vec3 positive_vertex = box.min;
			if (p.normal.x >= 0)
				positive_vertex.x = box.max.x;
			if (p.normal.y >= 0)
				positive_vertex.y = box.max.y;
			if (p.normal.z >= 0)
				positive_vertex.z = box.max.z;
			if (p.distance_to(positive_vertex) < 0.0f)
				return false;
		}
		return true;
	}
} // namespace deckard::geometry
