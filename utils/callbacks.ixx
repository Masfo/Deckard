export module deckard.callbacks;

import deckard.types;
import std;

namespace deckard
{

	// Fixed-capacity list of owning, non-throwing callbacks invoked in registration order.
	// Callbacks added during invoke() run on the next pass; clear() during invoke() stops iteration.
	//
	// Example:
	//   fixed_callbacks<4, int> on_hit;
	//   (void)on_hit.add([](int damage) noexcept { /* handle hit */ });
	//   on_hit.invoke(10);

	export template<u32 N, typename... Args>
	class fixed_callbacks
	{
		using callback_t = std::move_only_function<void(Args...) noexcept>;

		std::array<callback_t, N> callbacks{};
		u32                       count{0};

	public:
		fixed_callbacks()                                  = default;
		fixed_callbacks(const fixed_callbacks&)            = delete;
		fixed_callbacks& operator=(const fixed_callbacks&) = delete;
		fixed_callbacks(fixed_callbacks&&)                 = delete;
		fixed_callbacks& operator=(fixed_callbacks&&)      = delete;

		[[nodiscard]] bool add(callback_t callback) noexcept
		{
			if (count >= N or not callback)
				return false;

			callbacks[count++] = std::move(callback);
			return true;
		}

		template<typename F>
		requires std::is_nothrow_invocable_r_v<void, F&, Args...> and std::constructible_from<callback_t, F>
		[[nodiscard]] bool add(F&& f)
		{
			if (count >= N)
				return false;

			return add(callback_t{std::forward<F>(f)});
		}

		void invoke(Args... args) noexcept((std::is_nothrow_copy_constructible_v<Args> and ...))
		{
			const u32 n = count;
			for (u32 i = 0; i < n and i < count; ++i)
			{
				if (callbacks[i])
					callbacks[i](args...);
			}
		}

		[[nodiscard]] constexpr u32 size() const noexcept { return count; }

		[[nodiscard]] constexpr bool empty() const noexcept { return count == 0; }

		[[nodiscard]] constexpr bool full() const noexcept { return count >= N; }

		void clear() noexcept
		{
			const u32 n = std::exchange(count, 0);
			for (auto& callback : std::span{callbacks}.first(n))
			{
				auto dead = std::move(callback);
				callback  = nullptr;
			}
		}
	};

} // namespace deckard
