export module deckard.vec:vec2;

import std;
import deckard.debug;
import deckard.as;
import deckard.types;
import deckard.assert;
import deckard.utils.hash;
import deckard.math.utils;

namespace deckard::vec
{
	using namespace deckard::math;

	export template<arithmetic T>
	struct alignas(alignof(T)) generic_vec2
	{
		using type     = T;
		using vec_type = generic_vec2<T>;


		T x{0};
		T y{0};


		constexpr generic_vec2() = default;

		constexpr generic_vec2(T s)
			: x(s)
			, y(s)
		{
		}

		constexpr generic_vec2(const generic_vec2<T>& v)
			: x(v.x)
			, y(v.y)
		{
		}

		constexpr generic_vec2(T sx, T sy)
			: x(sx)
			, y(sy)
		{
		}

		template<arithmetic U>
		constexpr vec_type& operator+=(const generic_vec2<U>& rhs)
		{
			x += rhs.x;
			y += rhs.y;
			return *this;
		}

		constexpr bool has_zero() const
		requires(std::is_integral_v<T>)
		{
			return x == T{0} or y == T{0};
		}

		constexpr bool is_zero() const
		requires(std::is_integral_v<T>)
		{
			return x == T{0} and y == T{0};
		}

		constexpr bool has_zero() const
		requires(std::is_floating_point_v<T>)
		{
			return math::is_close_enough_zero(x) or math::is_close_enough_zero(y);
		}

		constexpr bool is_zero() const
		requires(std::is_floating_point_v<T>)
		{
			return equals(zero());
		}

		constexpr vec_type& operator++()
		{
			*this += vec_type(1);
			return *this;
		}

		constexpr vec_type operator++(int)
		{
			vec_type tmp = *this;
			*this += vec_type(1);
			return tmp;
		}

		constexpr vec_type& operator--()
		{
			*this -= vec_type(1);
			return *this;
		}

		constexpr vec_type operator--(int)
		{
			vec_type tmp = *this;
			*this -= vec_type(1);
			return tmp;
		}

		// unary
		constexpr vec_type operator-() { return vec_type{-x, -y}; }

		constexpr vec_type operator+() const { return *this; }

		void operator>>(T* v)
		{
			v[0] = x;
			v[1] = y;
		}

		void operator<<(T* v)
		{
			assert::check(v != nullptr, "input buffer null");

			x = v[0];
			y = v[1];
		}

		void operator<<=(T* v)
		{
			assert::check(v != nullptr, "input buffer null");
			x = v[0];
			y = v[1];
		}

		constexpr type operator[](size_t index)
		{
			switch (index)
			{
				case 0: return x;
				case 1: return y;
				default: assert::check(false, "generic_vec2: index out of bounds"); return T{0};
			}
		}

		constexpr type operator[](size_t index) const
		{
			switch (index)
			{
				case 0: return x;
				case 1: return y;
				default: assert::check(false, "generic_vec2: index out of bounds"); return T{0};
			}
		}

		constexpr auto operator<=>(const vec_type& other) const = default;

		constexpr bool operator==(const vec_type& other) const { return equals(other); }

		constexpr bool equals(const vec_type& other, const T epsilon = 0) const
		requires(std::is_integral_v<T>)
		{
			return is_close_enough(other, epsilon);
		}

		constexpr bool is_close_enough(const vec_type& lhs, T epsilon = 0) const
		requires(std::is_integral_v<T>)
		{
			return std::abs(x - lhs.x) == epsilon and std::abs(y - lhs.y) == epsilon;
		}

		constexpr bool equals(const vec_type& other, const T epsilon = T{0.0001}) const
		requires(std::is_floating_point_v<T>)
		{
			return is_close_enough(other, epsilon);
		}

		constexpr bool is_close_enough(const vec_type& lhs, T epsilon = T{0.0001}) const
		requires(std::is_floating_point_v<T>)
		{
			return math::is_close_enough(x, lhs.x, epsilon) and math::is_close_enough(y, lhs.y, epsilon);
		}

		[[nodiscard("Use the minimum value")]] constexpr vec_type min(const vec_type& other) const
		{
			return vec_type(std::min(x, other.x), std::min(y, other.y));
		}

		[[nodiscard("Use the maximum value")]] constexpr vec_type max(const vec_type& other) const
		{
			return vec_type(std::max(x, other.x), std::max(y, other.y));
		}

		[[nodiscard("Use the absolute value")]] constexpr vec_type abs() const { return vec_type(std::abs(x), std::abs(y)); }

		[[nodiscard("Use the distance value")]] constexpr u64 squared_distance(const vec_type& other) const noexcept
		requires std::integral<T>
		{
			const auto dx = static_cast<u64>(abs_diff(x, other.x));
			const auto dy = static_cast<u64>(abs_diff(y, other.y));
			return dx * dx + dy * dy;
		}

		[[nodiscard("Use the distance value")]] constexpr T squared_distance(const vec_type& other) const noexcept
		requires std::floating_point<T>
		{
			const T dx = x - other.x;
			const T dy = y - other.y;
			return dx * dx + dy * dy;
		}

		// distance
		[[nodiscard("Use the distance value")]] constexpr T distance(const vec_type& other) const
		requires(std::is_integral_v<T>)
		{
			T result{};

			auto tmp = abs_diff(x, other.x);
			result   = tmp * tmp;

			tmp = abs_diff(y, other.y);
			result += tmp * tmp;


			return as<T>(std::sqrt(result));
		}

		[[nodiscard("Use the distance value")]] constexpr T distance(const vec_type& other) const
		requires(std::is_floating_point_v<T>)
		{
			T result{};


			T tmp = as<T>(abs_diff(x, other.x));
			result += tmp * tmp;

			tmp = as<T>(abs_diff(y, other.y));
			result += tmp * tmp;

			return std::sqrt(result);
		}

		// manhattan distance
		[[nodiscard("Use the manhattan distance value")]] constexpr T manhattan_distance(const vec_type& other) const
		requires(std::is_integral_v<T>)
		{
			T result{};

			auto tmp = abs_diff(x, other.x);
			result += tmp;

			tmp = abs_diff(y, other.y);
			result += tmp;

			return result;
		}

		[[nodiscard("Use the manhattan distance value")]] constexpr T manhattan_distance(const vec_type& other) const
		requires(std::is_floating_point_v<T>)
		{
			T result{};


			T tmp = as<T>(abs_diff(x, other.x));
			result += tmp;

			tmp = as<T>(abs_diff(y, other.y));
			result += tmp;

			return result;
		}

		template<std::integral U = T>
		[[nodiscard("Use the length value")]] constexpr U length() const
		requires(std::is_integral_v<T>)

		{
			U result{};

			result = abs_diff(x, 0);
			result += abs_diff(y, 0);

			return result;
		}

		[[nodiscard("Use the length value")]] constexpr T length() const
		requires(std::is_floating_point_v<T>)
		{
			T result{0};

			result += x * x;
			result += y * y;

			return std::sqrt(result);
		}

		[[nodiscard("Use the length2 value")]] constexpr T length2() const
		requires(std::is_floating_point_v<T>)
		{
			return dot(*this);
		}

		constexpr void normalize()
		requires(std::is_floating_point_v<T>)
		{
			*this /= length();
		}

		[[nodiscard("Use the normalized vector")]] constexpr vec_type normalized() const
		requires(std::is_floating_point_v<T>)
		{
			return *this / length();
		}

		template<std::floating_point T = f32>
		[[nodiscard("Use the projected vector")]] constexpr vec_type project(const vec_type& other) const
		{
			if (other.has_zero())
			{
				dbg::trace("cannot project onto a zero vector: {} / {}", *this, other);
				return vec_type::zero();
			}

			auto dot_ab   = dot(other);
			auto b_length = other.length();

			T projection_scalar = dot_ab / (b_length * b_length);
			return other * projection_scalar;
		}

		[[nodiscard("Use the reflected vector")]] constexpr vec_type reflect(const vec_type& other) const
		requires(std::is_floating_point_v<T>)
		{
			const auto v(*this);
			return v - (other * v.dot(other) * 2);
		}

		[[nodiscard("Use the angle value")]] constexpr T angle(const vec_type& other) const
		requires(std::is_floating_point_v<T>)
		{
			if (has_zero() or other.has_zero())
			{
				dbg::trace("cannot take angle between zero vectors: {} / {}", *this, other);
				return T{0.0};
			}

			T cosTheta = dot(other) / (length() * other.length());

			return std::acos(cosTheta) * T(180.0) / std::numbers::pi_v<T>;
		}

		template<arithmetic U, arithmetic R>
		[[nodiscard("Use the clamped value")]] constexpr vec_type clamp(U low, R hi) const
		{

			if (low > hi)
				std::swap(low, hi);

			vec_type result{std::clamp<T>(x, low, hi), std::clamp<T>(y, low, hi)};
			return result;
		}

		[[nodiscard("Use the dot product value")]] constexpr type dot(const vec_type& other) const
		{
			return x * other.x + y * other.y;
		}

		[[nodiscard("Use the cross product")]] constexpr type cross(const vec_type& other) const
		{
			return (x * other.y) - (y * other.x);
		}

		[[nodiscard]] constexpr vec_type rotate(const T rad, const vec_type& pivot = vec_type{}) const
		requires(std::is_floating_point_v<T>)
		{
			const vec_type d = *this - pivot;
			const T        c = std::cos(rad);
			const T        s = std::sin(rad);
			return vec_type{pivot.x + c * d.x - s * d.y, pivot.y + s * d.x + c * d.y};
		}

		[[nodiscard]] constexpr vec_type rotate(const T rad) const
		requires(std::is_floating_point_v<T>)
		{
			const T c = std::cos(rad);
			const T s = std::sin(rad);
			return vec_type{c * x - s * y, s * x + c * y};
		}

		// lerp
		[[nodiscard]] constexpr vec_type lerp(const vec_type& other, const f32 t) const
		{
			return {std::lerp(x, other.x, t), std::lerp(y, other.y, t)};
		}

		// static
		inline static vec_type zero() { return vec_type(T{0}); }

		inline static vec_type one() { return vec_type(T{1}); }
	};

	// Free functions

	export template<arithmetic T>
	[[nodiscard]] constexpr generic_vec2<T> midpoint(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return {std::midpoint(lhs.x, rhs.x), std::midpoint(lhs.y, rhs.y)};
	}

	// add
	export template<arithmetic T, arithmetic U>
	constexpr void operator+=(generic_vec2<T>& lhs, const U& scalar)
	{
		lhs += generic_vec2<T>(as<T>(scalar));
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator+(const generic_vec2<T>& lhs, const U& scalar)
	{
		generic_vec2<T> result(lhs);
		result += generic_vec2<T>(as<T>(scalar));
		return result;
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator+(const generic_vec2<T>& lhs, const generic_vec2<U>& rhs)
	{
		generic_vec2<T> result(lhs);
		result += rhs;
		return result;
	}

	// sub
	export template<arithmetic T, arithmetic U>
	constexpr void operator-=(generic_vec2<T>& lhs, const U& scalar)
	{
		lhs -= generic_vec2<T>(as<T>(scalar));
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator-(const generic_vec2<T>& lhs, const U& scalar)
	{
		generic_vec2<T> result(lhs);
		result -= generic_vec2<T>(as<T>(scalar));
		return result;
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator-(const generic_vec2<T>& lhs, const generic_vec2<U>& rhs)
	{
		generic_vec2<T> result(lhs);
		result -= rhs;
		return result;
	}

	export template<arithmetic T, arithmetic U>
	constexpr void operator-=(generic_vec2<T>& lhs, const generic_vec2<U>& rhs)
	{
		lhs.x -= rhs.x;
		lhs.y -= rhs.y;
	}

	// mul
	export template<arithmetic T, arithmetic U>
	constexpr void operator*=(generic_vec2<T>& lhs, const U& scalar)
	{
		lhs *= generic_vec2<T>(scalar);
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator*(const generic_vec2<T>& lhs, const U& scalar)
	{
		generic_vec2<T> result(lhs);
		result *= generic_vec2<T>(as<T>(scalar));
		return result;
	}

	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator*(const U& scalar, const generic_vec2<T>& rhs)
	{
		return rhs * scalar;
	}

	export template<arithmetic T>
	constexpr generic_vec2<T> operator*(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		generic_vec2<T> result(lhs);
		result *= rhs;
		return result;
	}

	export template<arithmetic T>
	constexpr void operator*=(generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		lhs.x *= rhs.x;
		lhs.y *= rhs.y;
	}

	// div
	export template<arithmetic T, arithmetic U>
	constexpr generic_vec2<T> operator/(const generic_vec2<T>& lhs, const U scalar)
	{
		if (math::is_close_enough_zero(as<T>(scalar)))
			dbg::panic("divide by zero: {} / {}", lhs, scalar);

		generic_vec2<T> result(lhs);
		result /= generic_vec2<T>(as<T>(scalar));
		return result;
	}

	export template<arithmetic T>
	constexpr generic_vec2<T> operator/(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		generic_vec2<T> result(lhs);
		result /= rhs;
		return result;
	}

	export template<arithmetic T>
	constexpr void operator/=(generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		if (rhs.has_zero())
			dbg::panic("divide by zero: {} / {}", lhs, rhs);

		lhs.x /= rhs.x;
		lhs.y /= rhs.y;
	}

	export template<arithmetic T, arithmetic U>
	constexpr void operator/=(generic_vec2<T>& lhs, const U& scalar)
	{
		lhs /= generic_vec2<T>(scalar);
	}

	// mod
	export template<arithmetic T, arithmetic U>
	constexpr void operator%=(generic_vec2<T>& lhs, const U& scalar)
	{
		lhs %= generic_vec2<T>(scalar);
	}

	export template<arithmetic T>
	constexpr void operator%=(generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	requires(std::is_integral_v<T>)
	{
		lhs.x = mod(lhs.x, rhs.x);
		lhs.y = mod(lhs.y, rhs.y);
	}

	export template<arithmetic T>
	constexpr void operator%=(generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	requires(std::is_floating_point_v<T>)
	{
		lhs.x = std::fmodf(lhs.x, rhs.x);
		lhs.y = std::fmodf(lhs.y, rhs.y);
	}

	export template<arithmetic T>
	constexpr auto operator%=(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		generic_vec2<T> result(lhs);
		result %= rhs;
		return result;
	}

	export template<arithmetic T>
	constexpr auto operator%(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		generic_vec2<T> result(lhs);
		result %= rhs;
		return result;
	}

	//

	export template<arithmetic T>
	[[nodiscard]] constexpr auto bounding_box(std::span<const generic_vec2<T>> points)
		-> std::pair<generic_vec2<T>, generic_vec2<T>>
	{
		assert::check(not points.empty(), "bounding_box: points cannot be empty");

		generic_vec2<T> lower = points.front();
		generic_vec2<T> upper = points.front();
		for (const auto& point : points.subspan(1))
		{
			lower.x = std::min(lower.x, point.x);
			lower.y = std::min(lower.y, point.y);
			upper.x = std::max(upper.x, point.x);
			upper.y = std::max(upper.y, point.y);
		}
		return {lower, upper};
	}

	export template<arithmetic T, typename... V>
	requires(std::same_as<generic_vec2<T>, std::remove_cvref_t<V>> and ...)
	[[nodiscard]] constexpr auto bounding_box(const generic_vec2<T>& first, const V&... rest)
		-> std::pair<generic_vec2<T>, generic_vec2<T>>
	{
		const std::array<generic_vec2<T>, sizeof...(V) + 1> points{first, rest...};
		return bounding_box(std::span<const generic_vec2<T>>{points});
	}

	export template<arithmetic T>
	[[nodiscard("Use the maximum value")]] constexpr auto min(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.min(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the maximum vector")]] constexpr auto max(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.max(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the absolute vector")]] constexpr auto abs(const generic_vec2<T>& lhs)
	{
		return lhs.abs();
	}

	export template<arithmetic T>
	[[nodiscard("Use the distance value")]] constexpr auto distance(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.distance(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the squared distance value")]] constexpr auto squared_distance(
	  const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.squared_distance(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the manhattan distance value")]] constexpr auto manhattan_distance(
	  const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.manhattan_distance(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the normalized vector")]] constexpr auto normalized(const generic_vec2<T>& lhs)
	{
		return lhs.normalized();
	}

	export template<arithmetic T, arithmetic U, arithmetic R>
	[[nodiscard("Use the clamped vector")]] constexpr auto clamp(const generic_vec2<T>& v, const U cmin, const R cmax)
	{
		return v.clamp(cmin, cmax);
	}

	export template<arithmetic T>
	[[nodiscard("Use the clamped value")]] constexpr auto dot(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.dot(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the cross product vector")]] constexpr auto cross(
	  const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.cross(rhs);
	}

	export template<std::floating_point T>
	[[nodiscard("Use the rotated vector")]] constexpr auto rotate(
	  const generic_vec2<T>& v, const generic_vec2<T>& axis, const T angle)
	{
		return v.rotate(axis, angle);
	}

	export template<arithmetic T>
	[[nodiscard("Use the length value")]] constexpr auto length(const generic_vec2<T>& rhs)
	{
		return rhs.length();
	}

	export template<arithmetic T>
	[[nodiscard("Use the length2 value")]] constexpr auto length2(const generic_vec2<T>& rhs)
	{
		return rhs.length2();
	}

	export template<std::floating_point T>
	[[nodiscard("Use the projected vector")]] constexpr generic_vec2<T> project(
	  const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.project(rhs);
	}

	export template<std::floating_point T>
	[[nodiscard("Use the angle value")]] constexpr auto angle(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.angle(rhs);
	}

	export template<std::floating_point T>
	[[nodiscard("Use the reflected vector")]] constexpr auto reflect(const generic_vec2<T>& lhs, const generic_vec2<T>& rhs)
	{
		return lhs.reflect(rhs);
	}

	export template<arithmetic T>
	[[nodiscard("Use the summed vector value")]] constexpr auto sum(const generic_vec2<T>& lhs)
	{
		return lhs.x + lhs.y;
	}

	export template<std::floating_point T>
	[[nodiscard("Use the cos vector")]] constexpr auto cos(const generic_vec2<T>& lhs)
	{
		return generic_vec2<T>(std::cos(lhs.x), std::cos(lhs.y));
	}

	export template<std::floating_point T>
	[[nodiscard("Use the sin vector")]] constexpr auto sin(const generic_vec2<T>& lhs)
	{
		return generic_vec2<T>(std::sin(lhs.x), std::sin(lhs.y));
	}

	export template<std::floating_point T>
	[[nodiscard("Use the lerped vector")]] constexpr auto lerp(
	  const generic_vec2<T>& lhs, const generic_vec2<T>& rhs, const T t)
	{
		return lhs.lerp(rhs, t);
	}

	

	

} // namespace deckard::vec

export namespace std
{
	using namespace deckard;
	using namespace deckard::vec;

	template<arithmetic T>
	struct hash<generic_vec2<T>>
	{
		size_t operator()(const generic_vec2<T>& value) const { return deckard::utils::hash_values(value.x, value.y); }
	};

	template<>
	struct hash<generic_vec2<i64>>
	{
		size_t operator()(const generic_vec2<i64>& value) const { return deckard::utils::hash_values(value.x, value.y); }
	};

	template<arithmetic T>
	struct formatter<generic_vec2<T>>
	{
		bool components_only = false;

		constexpr auto parse(std::format_parse_context& ctx)
		{
			auto it = ctx.begin();
			if (it != ctx.end() and *it == 'c')
			{
				components_only = true;
				++it;
			}
			if (it != ctx.end() and *it != '}')
				throw format_error("invalid vec2 format specifier");
			return it;
		}

		auto format(const generic_vec2<T>& v, std::format_context& ctx) const
		requires(std::is_floating_point_v<T>)
		{
			if (components_only)
				return std::format_to(ctx.out(), "{:.5f}, {:.5f}", v.x, v.y);
			return std::format_to(ctx.out(), "vec2({:.5f}, {:.5f})", v.x, v.y);
		}

		auto format(const generic_vec2<T>& v, std::format_context& ctx) const
		requires(std::is_integral_v<T>)
		{
			if (components_only)
				return std::format_to(ctx.out(), "{}, {}", v.x, v.y);
			return std::format_to(ctx.out(), "vec2({}, {})", v.x, v.y);
		}
	};

	template<arithmetic T, typename Allocator>
	struct formatter<vector<generic_vec2<T>, Allocator>>
	{
		bool no_brackets = false;

		constexpr auto parse(format_parse_context& ctx)
		{
			auto it = ctx.begin();
			if (it != ctx.end() and *it == 'n')
			{
				no_brackets = true;
				++it;
			}
			if (it != ctx.end() and *it != '}')
				throw format_error("invalid vector format specifier");
			return it;
		}

		auto format(const vector<generic_vec2<T>, Allocator>& values, format_context& ctx) const
		{
			auto out = ctx.out();
			if (not no_brackets)
				out = format_to(out, "[");

			bool first = true;
			for (const auto& value : values)
			{
				if (not first)
					out = format_to(out, ", ");
				out  = format_to(out, "{}", value);
				first = false;
			}

			if (not no_brackets)
				out = format_to(out, "]");
			return out;
		}
	};


} // namespace std
