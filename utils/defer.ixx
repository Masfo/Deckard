export module deckard.defer;
import std;

export namespace deckard
{
	template<typename EF>
	class defer
	{
	private:
		template<typename Fn>
		static inline constexpr bool noexcept_ctor = std::is_nothrow_constructible_v<EF, Fn> or std::is_nothrow_constructible_v<EF, Fn &>;

		static inline constexpr bool noexcept_move = std::is_nothrow_move_constructible_v<EF> or std::is_nothrow_copy_constructible_v<EF>;

	public:
		template<typename Fn>
		explicit defer(Fn &&fn) noexcept(noexcept_ctor<Fn>)
			: exitfun(std::forward<Fn>(fn))
		{
		}

		defer(defer &&other) noexcept(noexcept_move)
			: active(std::exchange(other.active, false))
			, exitfun(std::move_if_noexcept(other.exitfun))
		{
		}

		defer(const defer &)            = delete;
		defer &operator=(defer &&)      = delete;
		defer &operator=(const defer &) = delete;

		~defer() noexcept
		{
			if (active)
				exitfun();
		}

		void cancel() noexcept { active = false; }

	private:
		bool active = true;
		EF   exitfun;
	};

	template<class EF>
	defer(EF) -> defer<EF>;

} // namespace deckard
