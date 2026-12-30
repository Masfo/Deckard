export module deckard.spatial:octree;

import std;
import deckard.types;
import deckard.vec;
import deckard.geometry;

namespace deckard::spatial
{
	using namespace deckard::vec;

	export template<typename T>
	class loose_octree
	{
	public:
		using handle = u64;

		[[nodiscard]] static auto create(
		  const geometry::aabb& bounds, f32 looseness = 1.5f, usize node_capacity = 8, usize max_depth = 8)
			-> std::expected<loose_octree, std::string>
		{
			if (not valid(bounds))
				return std::unexpected("loose_octree: root bounds must be finite and ordered");
			if (not std::isfinite(looseness) or looseness < 1.0f)
				return std::unexpected("loose_octree: looseness must be finite and at least 1");
			return loose_octree{bounds, looseness, node_capacity, max_depth};
		}

		[[nodiscard]] usize size() const noexcept { return m_items.size(); }
		[[nodiscard]] bool empty() const noexcept { return m_items.empty(); }

		[[nodiscard]] std::optional<handle> insert(T value, const geometry::aabb& bounds)
		{
			if (not valid(bounds) or not contains(m_root->loose, bounds) or m_next_handle == 0)
				return {};

			const auto id = m_next_handle++;
			auto item = std::make_unique<entry>(id, std::move(value), bounds);
			auto* item_ptr = item.get();
			m_items.emplace(id, item_ptr);
			insert_into(*m_root, std::move(item), 0);
			return id;
		}

		[[nodiscard]] bool update(handle id, const geometry::aabb& bounds)
		{
			auto found = m_items.find(id);
			if (found == m_items.end() or not valid(bounds) or not contains(m_root->loose, bounds))
				return false;

			auto* item = found->second;
			if (contains(item->owner->loose, bounds))
			{
				item->bounds = bounds;
				return true;
			}

			auto& entries = item->owner->entries;
			auto position = std::ranges::find_if(entries, [item](const auto& candidate) { return candidate.get() == item; });
			auto owned = std::move(*position);
			entries.erase(position);
			owned->bounds = bounds;
			insert_into(*m_root, std::move(owned), 0);
			return true;
		}

		[[nodiscard]] bool erase(handle id)
		{
			auto found = m_items.find(id);
			if (found == m_items.end())
				return false;

			auto* item = found->second;
			auto& entries = item->owner->entries;
			std::erase_if(entries, [item](const auto& candidate) { return candidate.get() == item; });
			m_items.erase(found);
			return true;
		}

		template<typename F>
		void query(const geometry::aabb& bounds, F&& callback) const
		{
			if (valid(bounds))
				query_node(*m_root, bounds, callback);
		}

		template<typename F>
		void query(const geometry::frustum& bounds, F&& callback) const
		{
			query_node(*m_root, bounds, callback);
		}

		void clear() noexcept
		{
			m_root->entries.clear();
			for (auto& child : m_root->children)
				child.reset();
			m_items.clear();
		}

	private:
		struct node;

		struct entry
		{
			handle id;
			T value;
			geometry::aabb bounds;
			node* owner{};

			entry(handle id, T value, const geometry::aabb& bounds)
				: id{id}
				, value{std::move(value)}
				, bounds{bounds}
			{
			}
		};

		struct node
		{
			geometry::aabb tight;
			geometry::aabb loose;
			std::vector<std::unique_ptr<entry>> entries;
			std::array<std::unique_ptr<node>, 8> children;

			node(const geometry::aabb& tight, const geometry::aabb& loose)
				: tight{tight}
				, loose{loose}
			{
			}
		};

		loose_octree(const geometry::aabb& bounds, f32 looseness, usize node_capacity, usize max_depth)
			: m_root{std::make_unique<node>(bounds, loose_bounds(bounds, looseness))}
			, m_looseness{looseness}
			, m_node_capacity{std::max<usize>(1, node_capacity)}
			, m_max_depth{max_depth}
		{
		}

		static bool valid(const geometry::aabb& bounds)
		{
			return std::isfinite(bounds.min.x) and std::isfinite(bounds.min.y) and std::isfinite(bounds.min.z)
				   and std::isfinite(bounds.max.x) and std::isfinite(bounds.max.y) and std::isfinite(bounds.max.z)
				   and bounds.min.x <= bounds.max.x and bounds.min.y <= bounds.max.y and bounds.min.z <= bounds.max.z;
		}

		static bool contains(const geometry::aabb& outer, const geometry::aabb& inner)
		{
			return inner.min.x >= outer.min.x and inner.min.y >= outer.min.y and inner.min.z >= outer.min.z
				   and inner.max.x <= outer.max.x and inner.max.y <= outer.max.y and inner.max.z <= outer.max.z;
		}

		static geometry::aabb loose_bounds(const geometry::aabb& bounds, f32 looseness)
		{
			const auto center = bounds.center();
			const auto half = (bounds.max - bounds.min) * (0.5f * looseness);
			return {center - half, center + half};
		}

		static geometry::aabb child_bounds(const geometry::aabb& bounds, usize index)
		{
			const auto center = bounds.center();
			return {
			  vec3{(index & 1) ? center.x : bounds.min.x, (index & 2) ? center.y : bounds.min.y,
				   (index & 4) ? center.z : bounds.min.z},
			  vec3{(index & 1) ? bounds.max.x : center.x, (index & 2) ? bounds.max.y : center.y,
				   (index & 4) ? bounds.max.z : center.z}};
		}

		static usize child_index(const geometry::aabb& bounds, const geometry::aabb& parent)
		{
			const auto center = bounds.center();
			const auto split = parent.center();
			return static_cast<usize>(center.x >= split.x) | (static_cast<usize>(center.y >= split.y) << 1)
				   | (static_cast<usize>(center.z >= split.z) << 2);
		}

		void split(node& parent, usize depth)
		{
			for (usize i = 0; i < parent.children.size(); ++i)
			{
				const auto bounds = child_bounds(parent.tight, i);
				parent.children[i] = std::make_unique<node>(bounds, loose_bounds(bounds, m_looseness));
			}

			auto old_entries = std::move(parent.entries);
			for (auto& item : old_entries)
			{
				const auto index = child_index(item->bounds, parent.tight);
				auto& child = *parent.children[index];
				if (depth < m_max_depth and contains(child.loose, item->bounds))
					insert_into(child, std::move(item), depth + 1);
				else
				{
					item->owner = &parent;
					parent.entries.push_back(std::move(item));
				}
			}
		}

		void insert_into(node& current, std::unique_ptr<entry> item, usize depth)
		{
			if (depth < m_max_depth and current.children[0])
			{
				const auto index = child_index(item->bounds, current.tight);
				auto& child = *current.children[index];
				if (contains(child.loose, item->bounds))
				{
					insert_into(child, std::move(item), depth + 1);
					return;
				}
			}

			item->owner = &current;
			current.entries.push_back(std::move(item));
			if (not current.children[0] and depth < m_max_depth and current.entries.size() > m_node_capacity)
				split(current, depth);
		}

		template<typename F>
		static void query_node(const node& current, const geometry::aabb& bounds, F& callback)
		{
			if (not current.loose.intersects(bounds))
				return;

			for (const auto& item : current.entries)
				if (item->bounds.intersects(bounds))
					std::invoke(callback, item->id, std::as_const(item->value));

			for (const auto& child : current.children)
				if (child)
					query_node(*child, bounds, callback);
		}

		template<typename F>
		static void query_node(const node& current, const geometry::frustum& frustum, F& callback)
		{
			if (not geometry::intersects(frustum, current.loose))
				return;

			for (const auto& item : current.entries)
				if (geometry::intersects(frustum, item->bounds))
					std::invoke(callback, item->id, std::as_const(item->value));

			for (const auto& child : current.children)
				if (child)
					query_node(*child, frustum, callback);
		}

		std::unique_ptr<node> m_root;
		std::unordered_map<handle, entry*> m_items;
		handle m_next_handle{1};
		f32 m_looseness;
		usize m_node_capacity;
		usize m_max_depth;
	};

} // namespace deckard::spatial
