export module deckard.spatial:hashgrid;

import std;
import deckard.types;
import deckard.vec;
import deckard.geometry;

namespace deckard::spatial
{
	using namespace deckard::vec;

	export template<typename T>
	class hashgrid3d
	{
	public:
		using handle = u64;

		[[nodiscard]] static auto create(const vec3& cell_size, const vec3& origin = vec3{0})
			-> std::expected<hashgrid3d, std::string>
		{
			if (not valid(cell_size, origin))
				return std::unexpected("hashgrid3d: cell size must be positive and finite; origin must be finite");
			return hashgrid3d{cell_size, origin};
		}

		[[nodiscard]] usize size() const noexcept { return m_entries.size(); }
		[[nodiscard]] bool empty() const noexcept { return m_entries.empty(); }

		[[nodiscard]] std::optional<handle> insert(T value, const geometry::aabb& bounds)
		{
			auto cells = cells_for(bounds);
			if (not cells or m_next_handle == 0)
				return {};

			const auto id = m_next_handle++;
			m_entries.emplace(id, entry{std::move(value), bounds, *cells});
			for_each_cell(*cells, [this, id](cell current) { m_cells[current].push_back(id); });
			return id;
		}

		[[nodiscard]] bool update(handle id, const geometry::aabb& bounds)
		{
			auto item = m_entries.find(id);
			auto cells = cells_for(bounds);
			if (item == m_entries.end() or not cells)
				return false;

			remove_from_cells(id, item->second.cells);
			item->second.bounds = bounds;
			item->second.cells = *cells;
			for_each_cell(*cells, [this, id](cell current) { m_cells[current].push_back(id); });
			return true;
		}

		[[nodiscard]] bool erase(handle id)
		{
			auto item = m_entries.find(id);
			if (item == m_entries.end())
				return false;

			remove_from_cells(id, item->second.cells);
			m_entries.erase(item);
			return true;
		}

		template<typename F>
		void query(const geometry::aabb& bounds, F&& callback) const
		{
			auto cells = cells_for(bounds);
			if (not cells)
				return;

			std::unordered_set<handle> visited;
			for_each_cell(*cells, [this, &bounds, &callback, &visited](cell current)
			{
				auto bucket = m_cells.find(current);
				if (bucket == m_cells.end())
					return;

				for (const auto id : bucket->second)
					if (visited.insert(id).second)
					{
						auto item = m_entries.find(id);
						if (item != m_entries.end() and item->second.bounds.intersects(bounds))
							std::invoke(callback, id, std::as_const(item->second.value));
					}
			});
		}

		void clear() noexcept
		{
			m_cells.clear();
			m_entries.clear();
		}

	private:
		struct cell
		{
			i64 x;
			i64 y;
			i64 z;

			bool operator==(const cell&) const noexcept = default;
		};

		struct cell_hash
		{
			size_t operator()(const cell& value) const noexcept
			{
				auto seed = std::hash<i64>{}(value.x);
				seed ^= std::hash<i64>{}(value.y) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
				seed ^= std::hash<i64>{}(value.z) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
				return seed;
			}
		};

		struct cell_range
		{
			cell min;
			cell max;
		};

		struct entry
		{
			T value;
			geometry::aabb bounds;
			cell_range cells;
		};

		static bool valid(const vec3& cell_size, const vec3& origin)
		{
			return std::isfinite(cell_size.x) and std::isfinite(cell_size.y) and std::isfinite(cell_size.z)
				   and cell_size.x > 0 and cell_size.y > 0 and cell_size.z > 0 and std::isfinite(origin.x)
				   and std::isfinite(origin.y) and std::isfinite(origin.z);
		}

		static bool valid(const geometry::aabb& bounds)
		{
			return std::isfinite(bounds.min.x) and std::isfinite(bounds.min.y) and std::isfinite(bounds.min.z)
				   and std::isfinite(bounds.max.x) and std::isfinite(bounds.max.y) and std::isfinite(bounds.max.z)
				   and bounds.min.x <= bounds.max.x and bounds.min.y <= bounds.max.y and bounds.min.z <= bounds.max.z;
		}

		static std::optional<i64> coordinate(f32 position, f32 origin, f32 size)
		{
			const auto value = std::floor((static_cast<f64>(position) - origin) / size);
			const auto min = static_cast<f64>(std::numeric_limits<i64>::lowest());
			const auto max = static_cast<f64>(std::numeric_limits<i64>::max());
			if (not std::isfinite(value) or value < min or value >= max)
				return {};
			return static_cast<i64>(value);
		}

		std::optional<cell_range> cells_for(const geometry::aabb& bounds) const
		{
			if (not valid(bounds))
				return {};

			auto min_x = coordinate(bounds.min.x, m_origin.x, m_cell_size.x);
			auto min_y = coordinate(bounds.min.y, m_origin.y, m_cell_size.y);
			auto min_z = coordinate(bounds.min.z, m_origin.z, m_cell_size.z);
			auto max_x = coordinate(bounds.max.x, m_origin.x, m_cell_size.x);
			auto max_y = coordinate(bounds.max.y, m_origin.y, m_cell_size.y);
			auto max_z = coordinate(bounds.max.z, m_origin.z, m_cell_size.z);
			if (not min_x or not min_y or not min_z or not max_x or not max_y or not max_z)
				return {};

			return cell_range{{*min_x, *min_y, *min_z}, {*max_x, *max_y, *max_z}};
		}

		template<typename F>
		static void for_each_cell(const cell_range& range, F&& callback)
		{
			for (auto x = range.min.x;; ++x)
			{
				for (auto y = range.min.y;; ++y)
				{
					for (auto z = range.min.z;; ++z)
					{
						std::invoke(callback, cell{x, y, z});
						if (z == range.max.z)
							break;
					}
					if (y == range.max.y)
						break;
				}
				if (x == range.max.x)
					break;
			}
		}

		void remove_from_cells(handle id, const cell_range& range)
		{
			for_each_cell(range, [this, id](cell current)
			{
				auto bucket = m_cells.find(current);
				if (bucket == m_cells.end())
					return;

				std::erase(bucket->second, id);
				if (bucket->second.empty())
					m_cells.erase(bucket);
			});
		}

		hashgrid3d(const vec3& cell_size, const vec3& origin)
			: m_cell_size{cell_size}
			, m_origin{origin}
		{
		}

		vec3 m_cell_size;
		vec3 m_origin;
		std::unordered_map<cell, std::vector<handle>, cell_hash> m_cells;
		std::unordered_map<handle, entry> m_entries;
		handle m_next_handle{1};
	};

} // namespace deckard::spatial
