module;
#include <version>

export module deckard.sparse_set;

import std;

#ifdef __cpp_lib_optional_ref
#error ("use optional ref instead");
#endif

namespace deckard
{
	export template<std::movable T>
	requires(not std::same_as<T, bool>)
	class sparseset
	{
		std::vector<std::uint32_t> m_ids;
		std::vector<T>             m_values;
		std::vector<std::uint32_t> m_sparse; // dense index + 1, 0 = empty

	public:
		[[nodiscard]] bool empty() const noexcept { return m_ids.empty(); }

		[[nodiscard]] std::size_t size() const noexcept { return m_ids.size(); }

		[[nodiscard]] bool contains(std::uint32_t id) const noexcept { return id < m_sparse.size() and m_sparse[id] != 0; }

		template<class... Args>
		std::pair<T&, bool> try_emplace(std::uint32_t id, Args&&... args)
		{
			if (contains(id))
				return {m_values[m_sparse[id] - 1], false};

			if (id >= m_sparse.size())
				m_sparse.resize(std::size_t{id} + 1);

			m_ids.push_back(id);
			try
			{
				m_values.emplace_back(std::forward<Args>(args)...);
			}
			catch (...)
			{
				m_ids.pop_back();
				throw;
			}

			m_sparse[id] = static_cast<std::uint32_t>(m_ids.size());
			return {m_values.back(), true};
		}

		template<class Self>
		[[nodiscard]] auto get(this Self& self, std::uint32_t id) noexcept
		{
			return self.contains(id) ? std::addressof(self.m_values[self.m_sparse[id] - 1]) : nullptr;
		}

		std::pair<T&, bool> insert(std::uint32_t id) { return try_emplace(id); }

		template<class U = T>
		std::pair<T&, bool> insert(std::uint32_t id, U&& value)
		{
			return try_emplace(id, std::forward<U>(value));
		}

		bool erase(std::uint32_t id) noexcept(std::is_nothrow_move_assignable_v<T>)
		{
			if (not contains(id))
				return false;

			const auto index = m_sparse[id] - 1;
			if (index != m_ids.size() - 1)
			{
				m_values[index]        = std::move(m_values.back());
				m_ids[index]           = m_ids.back();
				m_sparse[m_ids[index]] = index + 1;
			}

			m_ids.pop_back();
			m_values.pop_back();
			m_sparse[id] = 0;
			return true;
		}

		void clear() noexcept
		{
			m_ids.clear();
			m_values.clear();
			std::ranges::fill(m_sparse, 0);
		}

		[[nodiscard]] std::span<const std::uint32_t> ids() const noexcept { return m_ids; }

		template<class Self>
		[[nodiscard]] auto values(this Self& self) noexcept
		{
			return std::span{self.m_values};
		}
	};
} // namespace deckard
