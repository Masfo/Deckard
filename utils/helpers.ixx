export module deckard.helpers;
import deckard.log;

import std;
import deckard.as;
import deckard.types;
import deckard.assert;
import deckard.debug;

using namespace std::string_view_literals;
using namespace deckard::literals;

export namespace deckard
{
	template<arithmetic T>
	auto to_number(T input, int base = 10) -> std::optional<std::string>;

	template<arithmetic T = i32>
	auto to_number(std::string_view input, int base = 10) -> T;

	template<arithmetic T, arithmetic C = i32>
	auto to_number(T input, [[maybe_unused]] int base = 10) -> C;

	template<arithmetic T = i32>
	auto try_to_number(std::string_view input, int base = 10) -> std::expected<T, std::string>;

	template<arithmetic T = i32>
	auto try_to_number(std::optional<T> input, [[maybe_unused]] int base = 10) -> T;


	constexpr std::string_view whitespace_string{" \t\f\n\r\v"};


	// upto 0..n-1, P3060
	constexpr auto upto      = []<std::integral I>(I n) { return std::views::iota(I{}, n); };
	constexpr auto upto_from = []<std::integral I>(I s, I n) { return std::views::iota(s, n); };

	//  for(const auto &i: range(0,100,5))
	constexpr auto range = []<std::integral I, std::integral U>(I begin, U end, std::make_unsigned_t<I> stepsize = 0)
	{
		const bool descending = begin > end;

		if (stepsize == 0)
			stepsize = 1;

		I start, finish;
		if (descending)
		{
			const I steps = (begin - end) / stepsize;
			start         = begin - steps * stepsize;
			finish        = begin + 1;
		}
		else
		{
			start  = begin;
			finish = end;
		}

		return std::ranges::views::iota(start, finish) | std::ranges::views::stride(stepsize)
			   | std::ranges::views::transform(
				 [begin, start, descending](auto i) { return descending ? (begin - (i - start)) : i; });
	};

	// loop (n, n+1, n+..)
	constexpr auto loop = []<std::integral I>(I start = 0) { return std::views::iota(start); };

	// repeat
	// repeat<10> = [&] { log::println("xshift: {:X}", xshift.next()); };
	//
#ifdef __cpp_reflection
#error ("Use std::meta::reflect instead");

	template<typename E>
	requires std::is_enum_v<E>
	constexpr std::string enum_to_string(E value)
	{
		std::string result = "<unnamed>";
		[:expand(std::meta::enumerators_of(^E)):] >> [&]<auto e>
		{
			if (value == [:e:])
			{
				result = std::meta::identifier_of(e);
			}
		};
		return result;
	}
#endif


	template<size_t Count>
	struct repeat_t final
	{
		template<std::invocable Func>
		constexpr void operator=(Func&& f) const
		{
			size_t count = Count;
			while (count--)
				f();
		}
	};

	template<size_t Count>
	inline constexpr repeat_t<Count> repeat;

	export template<typename To, typename From>
	To load_as(const From from)
	{
		std::array<u8, sizeof(To)> buf{};
		if constexpr (requires { from.data(); })
			std::memcpy(buf.data(), from.data(), sizeof(To));
		else
			std::memcpy(buf.data(), from, sizeof(To));

		return std::bit_cast<To>(buf);
	}

	export template<std::integral To>
	std::optional<To> load_as(std::span<const u8> buf, std::size_t offset)
	{
		if (offset + sizeof(To) > buf.size())
			return {};

		To tmp{};
		std::memcpy(&tmp, buf.data() + offset, sizeof(To));
		return tmp;
	}

	export template<std::integral To>
	std::optional<To> load_as_be(const std::span<const u8> buffer, size_t offset)
	{
		auto v = load_as<To>(buffer, offset);
		return v ? std::byteswap(*v) : v;
	}

	export template<typename To, typename From>
	requires std::integral<To>
	To load_as_be(const From from)
	{
		return std::byteswap(load_as<To>(from));
	}

	export template<typename To, typename From>
	To load_as_le(const From from)
	{
		return load_as<To>(from);
	}

	template<typename T = u8>
	constexpr T bitmask(u8 size, u8 offset = 0)
	{
		return ((1 << size) - 1) << offset;
	}

	template<typename T>
	constexpr bool in_range(T a, T b, T c)
	{
		return c >= a and c <= b;
	}

	constexpr bool test_bit(u64 value, u32 bitindex) { return ((value >> bitindex) & 1) ? true : false; }

	export template<u64 Alignment>
	[[nodiscard]] bool is_pointer_aligned(const void* ptr)
	{
		static_assert(std::has_single_bit(Alignment), "Alignment must be power of two");
		return (reinterpret_cast<std::uintptr_t>(ptr) & (Alignment - 1)) == 0;
	}

	export template<pointer T>
	[[nodiscard]] constexpr bool is_pointer_aligned(const T ptr, u64 alignment)
	{
		return std::has_single_bit(alignment) and (reinterpret_cast<std::uintptr_t>(ptr) & (alignment - 1)) == 0;
	}

	export template<std::integral T>
	constexpr T read_le(std::span<const u8> buffer, u64 offset = 0)
	{
		assert::check(sizeof(T) <= buffer.size(), "read_le: out of bounds");

		auto bu = buffer.subspan(offset, sizeof(T));
		return as<T>(buffer.subspan(offset, sizeof(T)));
	}

	export template<std::integral T>
	constexpr T read_be(std::span<const u8> buffer, size_t offset = 0)
	{
		return std::byteswap(read_le<T>(buffer, offset));
	}

	export template<std::integral T>
	constexpr void write_le(std::span<u8> buffer, size_t offset, T value)
	{
		assert::check(offset + sizeof(T) <= buffer.size(), "write_le: out of bounds");
		using U = std::make_unsigned_t<T>;
		U v     = static_cast<U>(value);
		for (size_t i = 0; i < sizeof(T); ++i)
			buffer[offset + i] = static_cast<u8>((v >> (i * 8)) & 0xFFu);
	}

	export template<std::integral T>
	constexpr void write_le(std::span<u8> buffer, std::span<const T> data, size_t offset = 0)
	{
		assert::check(offset + data.size() * sizeof(T) <= buffer.size(), "write_le: out of bounds");

		for (size_t i = 0; i < data.size(); ++i)
			write_le<T>(buffer, offset + i * sizeof(T), data[i]);
	}

	export template<std::integral T>
	constexpr void write_be(std::span<u8> buffer, size_t offset, T value)
	{
		assert::check(offset + sizeof(T) <= buffer.size(), "write_be: out of bounds");
		if constexpr (sizeof(T) == 1)
			write_le<T>(buffer, offset, value);
		else
			write_le<T>(buffer, offset, std::byteswap(value));
	}

	export template<std::integral T>
	constexpr void write_be(std::span<u8> buffer, std::span<const T> data, size_t offset = 0)
	{
		assert::check(offset + data.size() * sizeof(T) <= buffer.size(), "write_be: out of bounds");

		for (size_t i = 0; i < data.size(); ++i)
			write_be<T>(buffer, offset + i * sizeof(T), data[i]);
	}

	//
	template<typename T>
	requires std::is_trivially_copyable_v<T>
	[[nodiscard]] auto to_bytes(const T& value) -> std::vector<u8>
	{
		auto byte_view = std::as_bytes(std::span{std::addressof(value), 1});
		return std::vector<u8>(byte_view.begin(), byte_view.end());
	}

	//

	template<typename T>
	concept ByteReinterpretable = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>;

	export template<ByteReinterpretable T>
	[[nodiscard]] auto as_byte_span(const T& obj) noexcept -> std::span<const std::byte>
	{
		return {reinterpret_cast<const std::byte*>(std::addressof(obj)), sizeof(T)};
	}

	// For structs/trivial types: view the raw bytes (same as as_byte_span, alias for clarity)
	export template<ByteReinterpretable T>
	[[nodiscard]] auto as_byte_span_be(const T& obj) noexcept -> std::span<const std::byte>
	{
		return {reinterpret_cast<const std::byte*>(std::addressof(obj)), sizeof(T)};
	}

	// For arithmetic types: view a pre-computed big-endian array as a span
	export template<arithmetic T>
	requires(not std::same_as<T, bool>)
	[[nodiscard]] constexpr auto as_byte_span_be(const std::array<std::byte, sizeof(T)>& be_arr) noexcept
	  -> std::span<const std::byte>
	{
		return {be_arr.data(), be_arr.size()};
	}

	export template<ByteReinterpretable T>
	[[nodiscard]] constexpr auto to_byte_array(const T& obj) noexcept -> std::array<std::byte, sizeof(T)>
	{
		return std::bit_cast<std::array<std::byte, sizeof(T)>>(obj);
	}

	export template<ByteReinterpretable T>
	[[nodiscard]] constexpr auto from_byte_array(const std::array<std::byte, sizeof(T)>& arr) noexcept -> T
	{
		return std::bit_cast<T>(arr);
	}

	export template<ByteReinterpretable T>
	[[nodiscard]] constexpr auto from_byte_array(std::span<const std::byte> span) noexcept -> T
	{
		assert::check(span.size() == sizeof(T), "from_byte_array: span size mismatch");
		std::array<std::byte, sizeof(T)> arr{};
		for (size_t i = 0; i < sizeof(T); ++i)
			arr[i] = span[i];
		return std::bit_cast<T>(arr);
	}

	export template<ByteReinterpretable T>
	[[nodiscard]] constexpr auto from_be_byte_array(std::span<const std::byte> span) noexcept -> T
	{
		assert::check(span.size() == sizeof(T), "from_be_byte_array: span size mismatch");
		std::array<std::byte, sizeof(T)> arr{};
		for (size_t i = 0; i < sizeof(T); ++i)
			arr[i] = span[i];
		return std::bit_cast<T>(arr);
	}

	//


	// to_hex
	struct HexOption
	{
		std::string delimiter{", "};
		u32         max_width{32};

		bool endian_swap{std::endian::native == std::endian::little};
		bool lowercase{false};
		bool show_hex{true};
	};

	export template<typename T>
	u64 to_hex(const std::span<T> input, std::span<u8> output, const HexOption& options = {})
	{
		u64 len{0};


		const u64 delimiter_len = input.size() == 1 ? 0 : as<u64>(options.delimiter.size());
		const u64 hex_len       = options.show_hex ? 2 : 0;

		const u64 stride = (sizeof(T) * 2) + delimiter_len + hex_len;
		const u64 maxlen = (as<u64>(input.size()) * stride) - delimiter_len;

		if (output.empty())
			return maxlen;

		if (input.empty())
			return 0;

		constexpr static std::array<u8, 32> HEX_LUT{
		  '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
		  '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
		const i32 lowercase_offset = options.lowercase ? 16 : 0;

		const bool show_hex = options.show_hex;

		auto output_byte = [&](size_t i, u32 offset, char b) -> bool
		{
			u32 index = as<u32>(i * stride + offset);
			if (index >= output.size())
				return false;

			output[index] = b;
			len += 1;
			return true;
		};

		// TODO: output width( ie, how often newlines)

		for (const auto [i, word] : std::views::enumerate(input))
		{

			const T input_word = options.endian_swap ? std::byteswap(word) : word;

			u32 offset = 0;

			if (show_hex)
			{
				if (not output_byte(i, offset++, '0'))
					break;
				if (not output_byte(i, offset++, 'x'))
					break;
			}

			for (u8 byteindex = 0; byteindex < sizeof(T); byteindex++)
			{
				using UT              = std::make_unsigned_t<T>;
				const u32 shift       = byteindex * 8u;
				const UT  mask        = static_cast<UT>(0xFFu) << shift;
				const u8  masked_byte = static_cast<u8>((static_cast<UT>(input_word) & mask) >> shift);

				if (not output_byte(i, offset++, HEX_LUT[((masked_byte) >> 4) + lowercase_offset]))
					break;
				if (not output_byte(i, offset++, HEX_LUT[((masked_byte) & 0xF) + lowercase_offset]))
					break;
			}


			for (size_t j = 0; (static_cast<u64>(i) < input.size() - 1) and (j < options.delimiter.size()); j++)
			{
				if (not output_byte(i, offset++, options.delimiter[j]))
					break;
			}
		}


		return len;
	}

	// TODO: limit output size
	export template<typename T>
	std::string to_hex_string(const std::span<T> input, const HexOption& options = {})
	{
		if (options.max_width == 0 or input.size() <= options.max_width)
		{
			std::string ret;
			auto        len = to_hex<T>(input, {}, options);
			ret.resize(len);
			(void)to_hex<T>(input, {as<u8*>(ret.data()), ret.size()}, options);
			return ret;
		}

		std::string ret;
		for (size_t i = 0; i < input.size(); i += options.max_width)
		{
			const size_t chunk_size = std::min<size_t>(options.max_width, input.size() - i);
			const auto   chunk      = input.subspan(i, chunk_size);

			auto        len = to_hex<T>(chunk, {}, options);
			std::string line(len, '\0');
			(void)to_hex<T>(chunk, {as<u8*>(line.data()), line.size()}, options);

			ret += line;
			if (i + options.max_width < input.size())
				ret += '\n';
		}
		return ret;
	}

	export std::string to_hex_string(const std::string_view input, const HexOption& options = {})
	{
		return to_hex_string(
		  std::span<const u8>(reinterpret_cast<const u8*>(input.data()), static_cast<std::size_t>(input.size())), options);
	}

	export std::string to_hex_string(const std::string_view input, size_t len, const HexOption& options = {})
	{
		return to_hex_string(
		  std::span<const u8>(reinterpret_cast<const u8*>(input.data()), static_cast<std::size_t>(len)), options);
	}

	std::span<u8> to_span(std::string_view sv)
	{
		return std::span<u8>(reinterpret_cast<u8*>(const_cast<char*>(sv.data())), static_cast<std::size_t>(sv.size()));
	}

	template<typename T>
	std::span<u8> to_span(const std::vector<T>& sv)
	{
		return std::span<u8>{
		  reinterpret_cast<u8*>(const_cast<T*>(sv.data())), static_cast<std::size_t>(sv.size() * sizeof(T))};
	}

	template<typename T>
	auto as_span_bytes(const T& array) -> std::span<const u8>
	{
		if constexpr (requires { array.data() and array.size(); })
			return {reinterpret_cast<const u8*>(array.data()), array.size() * sizeof(array[0])};
		else
		{
			assert::check(false, "as_span_bytes requires a container with data() and size()");
			return {};
		}
	}

	// slice span
	export template<size_t Count, typename T>
	auto slice(std::span<T> bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Count <= bytes.size(), "slice: out of bounds");

		return std::span<T, Count>(bytes.data(), Count);
	}

	export template<size_t Count, size_t Offset, typename T>
	auto slice(std::span<T> bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Offset + Count <= bytes.size(), "slice: out of bounds");

		return std::span<T, Count>(bytes.data() + Offset, Count);
	}

	// slice array
	export template<size_t Count, typename T, size_t N>
	auto slice(std::array<T, N>& bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Count <= bytes.size(), "slice: out of bounds");

		return std::span<T, Count>(bytes.data(), Count);
	}

	export template<size_t Count, typename T, size_t N>
	auto slice(const std::array<T, N>& bytes) -> std::span<const T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Count <= bytes.size(), "slice: out of bounds");

		return std::span<const T, Count>(bytes.data(), Count);
	}

	export template<size_t Count, size_t Offset, typename T, size_t N>
	auto slice(std::array<T, N>& bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Offset + Count <= bytes.size(), "slice: out of bounds");

		return std::span<T, Count>(bytes.data() + Offset, Count);
	}

	export template<size_t Count, size_t Offset, typename T, size_t N>
	auto slice(const std::array<T, N>& bytes) -> std::span<const T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Offset + Count <= bytes.size(), "slice: out of bounds");

		return std::span<const T, Count>(bytes.data() + Offset, Count);
	}

	// slice vector

	template<size_t Count, typename T>
	auto slice(std::vector<T>& bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Count <= bytes.size(), "slice: out of bounds");
		return std::span<T, Count>(bytes.data(), Count);
	}

	template<size_t Count, size_t Offset, typename T>
	auto slice(std::vector<T>& bytes) -> std::span<T, Count>
	{
		static_assert(Count > 0, "slice: Count must be > 0");
		assert::check(Offset + Count <= bytes.size(), "slice: out of bounds");
		return std::span<T, Count>(bytes.data() + Offset, Count);
	}

	// slice_copy
	export template<size_t Count, typename T>
	auto slice_copy(std::span<T> bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		static_assert(Count > 0, "slice_copy: Count must be > 0");
		assert::check(Count <= bytes.size(), "slice_copy: out of bounds");

		std::array<std::remove_cv_t<T>, Count> out{};
		std::ranges::copy_n(bytes.data(), Count, out.begin());
		return out;
	}

	export template<size_t Count, size_t Offset, typename T>
	auto slice_copy(std::span<T> bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		static_assert(Count > 0, "slice_copy: Count must be > 0");
		assert::check(Offset + Count <= bytes.size(), "slice_copy: out of bounds");

		std::array<std::remove_cv_t<T>, Count> out{};
		std::ranges::copy_n(bytes.data() + Offset, Count, out.begin());
		return out;
	}

	export template<size_t Count, typename T, size_t N>
	auto slice_copy(std::array<T, N>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count>(std::span<T>{bytes});
	}

	export template<size_t Count, typename T, size_t N>
	auto slice_copy(const std::array<T, N>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count>(std::span<const T>{bytes});
	}

	export template<size_t Count, size_t Offset, typename T, size_t N>
	auto slice_copy(std::array<T, N>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count, Offset>(std::span<T>{bytes});
	}

	export template<size_t Count, size_t Offset, typename T, size_t N>
	auto slice_copy(const std::array<T, N>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count, Offset>(std::span<const T>{bytes});
	}

	export template<size_t Count, typename T>
	auto slice_copy(std::vector<T>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count>(std::span<T>{bytes});
	}

	export template<size_t Count, typename T>
	auto slice_copy(const std::vector<T>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count>(std::span<const T>{bytes});
	}

	export template<size_t Count, size_t Offset, typename T>
	auto slice_copy(std::vector<T>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count, Offset>(std::span<T>{bytes});
	}

	export template<size_t Count, size_t Offset, typename T>
	auto slice_copy(const std::vector<T>& bytes) -> std::array<std::remove_cv_t<T>, Count>
	{
		return slice_copy<Count, Offset>(std::span<const T>{bytes});
	}

	//

	template<size_t N>
	[[nodiscard]] constexpr auto as_ro_bytes(const std::array<u8, N>& a) -> std::span<const std::byte>
	{
		if constexpr (N == 0)
			return {};
		auto first = as<const std::byte*>(a.data());
		return std::span<const std::byte>(first, first + N);
	}

	template<size_t N>
	[[nodiscard]] constexpr auto as_ro_bytes(std::array<u8, N>& a) -> std::span<const std::byte>
	{
		return as_ro_bytes(static_cast<const std::array<u8, N>&>(a));
	}

	[[nodiscard]] constexpr auto as_ro_bytes(std::span<u8> s) -> std::span<const std::byte>
	{
		if (s.empty())
			return {};
		auto first = as<const std::byte*>(s.data());
		return std::span<const std::byte>(first, first + s.size());
	}

	[[nodiscard]] constexpr auto as_ro_bytes(std::span<const u8> s) -> std::span<const std::byte>
	{
		if (s.empty())
			return {};
		auto first = as<const std::byte*>(s.data());
		return std::span<const std::byte>(first, first + s.size());
	}

	[[nodiscard]] constexpr auto as_ro_bytes(std::string_view s) -> std::span<const std::byte>
	{
		if (s.empty())
			return {};
		auto first = as<const std::byte*>(s.data());
		return std::span<const std::byte>(first, first + s.size());
	}

	[[nodiscard]] constexpr auto as_ro_bytes(const char* s, u32 len) -> std::span<const std::byte>
	{
		if (len == 0 or s == nullptr)
			return {};
		auto first = as<const std::byte*>(s);
		return std::span<const std::byte>(first, first + static_cast<size_t>(len));
	}

	/*
	 * ██████   ██████   █    █   ██████          ████    █    █   █████          █████     ████    ██████   ██████
	 *   ██       ██     ██  ██   █              █    █   ██   █   █    █         █    █   █    █     ██     █
	 *   ██       ██     █ ██ █   ████           ██████   █ █  █   █    █         █    █   ██████     ██     ████
	 *   ██       ██     █    █   █              █    █   █  █ █   █    █         █    █   █    █     ██     █
	 *   ██     ██████   █    █   ██████         █    █   █   ██   █████          █████    █    █     ██     ██████
	 */

	auto clock_now() { return std::chrono::steady_clock::now(); }

	auto local_time()
	{
		const auto                    now         = std::chrono::system_clock::now();
		const auto                    now_seconds = std::chrono::floor<std::chrono::seconds>(now);
		const std::chrono::zoned_time local_now{std::chrono::current_zone(), now_seconds};
		return std::format("{:%H:%M:%S}", local_now);
	}

	auto local_date()
	{
		std::chrono::zoned_time now{std::chrono::current_zone(), std::chrono::system_clock::now()};
		return std::format("{:%Y-%m-%d}", now);
	}

	template<typename TimeType = std::chrono::milliseconds>
	void clock_delta(std::string_view id, const decltype(clock_now()) start)
	{
		const auto duration = clock_now() - start;
		const auto took     = std::chrono::duration<f64, TimeType::period>(duration).count();

		if constexpr (is_debug_build)
		{
			if constexpr (std::is_same_v<TimeType, std::chrono::hours>)
				log::println("{} took {:.6f} hrs", id, took);
			else if constexpr (std::is_same_v<TimeType, std::chrono::minutes>)
				log::println("{} took {:.6f} min", id, took);
			else if constexpr (std::is_same_v<TimeType, std::chrono::seconds>)
				log::println("{} took {:.6f} s", id, took);
			else if constexpr (std::is_same_v<TimeType, std::chrono::milliseconds>)
				log::println("{} took {} ms", id, (i64)(took));
			else if constexpr (std::is_same_v<TimeType, std::chrono::microseconds>)
				log::println("{} took {} us", id, (i64)(took));
			else if constexpr (std::is_same_v<TimeType, std::chrono::nanoseconds>)
				log::println("{} took {} ns", id, (i64)(took));
			else
				log::println("{} took {} (unknown) ", id, (i64)(took));
		}
	}

	// epoch
	template<typename T = std::chrono::seconds>
	auto epoch() -> decltype(std::chrono::duration_cast<T>(std::chrono::system_clock::now().time_since_epoch()).count())
	{
		auto now = std::chrono::system_clock::now();

		if constexpr (std::is_same_v<T, std::chrono::seconds>)
			return std::chrono::duration_cast<T>(now.time_since_epoch()).count() & 0xFFFF'FFFF_u32;
		if constexpr (std::is_same_v<T, std::chrono::milliseconds>)
			return std::chrono::duration_cast<T>(now.time_since_epoch()).count() & 0xFFFF'FFFF'FFFF'FFFF_u64;
	}

	std::string timezone_as_string()
	{
		const auto zone     = std::chrono::current_zone()->get_info(std::chrono::system_clock::now());
		const auto zonename = std::chrono::current_zone()->name();
		return std::format("{} {}", zone.abbrev, zonename);
	}

	std::string day_month_year(std::string_view separator = ".")
	{
		auto time = std::chrono::system_clock::now();
		return std::format(
		  "{0:%d}{1}{0:%m}{1}{0:%Y}", std::chrono::zoned_time{std::chrono::current_zone(), time}, separator);
	}

	std::string hour_minute_second(std::string_view separator = ":")
	{

		auto time = std::chrono::system_clock::now();
		return std::format(
		  "{0:%H}{1}{0:%M}{1}{0:%OS}", std::chrono::zoned_time{std::chrono::current_zone(), time}, separator);
	}

	std::string current_time_as_string()
	{
		auto time = std::chrono::system_clock::now();
		return std::format("{:%T}", std::chrono::zoned_time{std::chrono::current_zone(), time});
	}

	std::string current_date_as_string()
	{
		auto epoch = std::chrono::system_clock::now();
		return std::format("{:%F}", std::chrono::zoned_time{std::chrono::current_zone(), epoch});
	}

	template<typename T, typename U>
	bool contains(const T& container, const U& element)
	{
		return std::ranges::contains(container, element);
	}

	// make_array
	template<class... Ts>
	constexpr std::array<typename std::decay<typename std::common_type<Ts...>::type>::type, sizeof...(Ts)> make_array(
	  Ts&&... ts)
	{
		return std::array<typename std::decay<typename std::common_type<Ts...>::type>::type, sizeof...(Ts)>{
		  std::forward<Ts>(ts)...};
	}

	template<typename T, typename... Args>
	std::array<T, sizeof...(Args)> make_array(Args... args)
	{
		return {static_cast<T>(args)...};
	}

	// make_vector
	template<class... Ts>
	constexpr std::vector<typename std::decay<typename std::common_type<Ts...>::type>::type> make_vector(Ts&&... ts)
	{
		return std::vector<typename std::decay<typename std::common_type<Ts...>::type>::type>{std::forward<Ts>(ts)...};
	}

	template<typename T, typename... Args>
	std::vector<T> make_vector(Args... args)
	{
		return {static_cast<T>(args)...};
	}

	// sum/product/subtract helpers
	template<arithmetic I, typename T>
	[[nodiscard]] constexpr I operand(const T& value, I neutral)
	{
		if constexpr (maybe_like<T>)
			return value ? operand<I>(*value, neutral) : neutral;
		else if constexpr (arithmetic<T>)
			return static_cast<I>(value);
		else
			return try_to_number<I>(value).value_or(neutral);
	}

	// ##############################################################################
	// sum ##########################################################################
	template<arithmetic A, arithmetic... Args>
	constexpr A sum(A a, A b, Args... args)
	{
		static_assert(can_sum_v<A, A>, "Cannot sum types");


		if constexpr (sizeof...(args) == 0)
			return a + b;
		else
			return sum(sum(a, b), args...);
	}

	template<std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
			 and (not maybe_like<std::ranges::range_value_t<Container>> or not std::same_as<Projection, std::identity>)
	auto sum(const Container& container, Projection projection = {})
	{
		using ValueType
		  = std::remove_cvref_t<std::invoke_result_t<Projection&, std::ranges::range_reference_t<const Container>>>;
		static_assert(can_sum_v<ValueType, ValueType>, "Cannot sum projected types on this container");

		return std::ranges::fold_left(container | std::views::transform(projection), ValueType{}, std::plus<>{});
	}

	template<std::ranges::input_range Container>
	requires maybe_like<std::ranges::range_value_t<Container>>
			 and std::integral<maybe_value_t<std::ranges::range_value_t<Container>>>
	[[nodiscard]] constexpr auto sum(const Container& container) -> maybe_value_t<std::ranges::range_value_t<Container>>
	{
		using ValueType = std::remove_cvref_t<std::ranges::range_value_t<Container>>;
		using T         = maybe_value_t<ValueType>;

		return std::ranges::fold_left(
		  container, T{}, [](T acc, const ValueType& value) -> T { return static_cast<T>(acc + operand<T>(value, T{0})); });
	}

	template<arithmetic I, std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
	[[nodiscard]] constexpr auto sum(const Container& container, Projection projection = {}) -> I
	{
		return std::ranges::fold_left(
		  container | std::views::transform(projection),
		  I{},
		  [](I acc, const auto& value) -> I { return static_cast<I>(acc + operand<I>(value, I{0})); });
	}

	// ##############################################################################
	// subtract #####################################################################
	template<class A, class... Args>
	constexpr A subtract(A a, A b, Args... args)
	{
		static_assert(can_subtract_v<A, A>, "Cannot subtract types");

		if constexpr (sizeof...(args) == 0)
			return a - b;
		else
			return subtract(subtract(a, b), args...);
	}

	template<std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
			 and (not maybe_like<std::ranges::range_value_t<Container>> or not std::same_as<Projection, std::identity>)
	auto subtract(const Container& container, Projection projection = {})
	{
		using ValueType
		  = std::remove_cvref_t<std::invoke_result_t<Projection&, std::ranges::range_reference_t<const Container>>>;
		static_assert(can_subtract_v<ValueType, ValueType>, "Cannot subtract projected types on this container");

		return std::ranges::fold_left(container | std::views::transform(projection), ValueType{}, std::minus<>{});
	}

	template<std::ranges::input_range Container>
	requires maybe_like<std::ranges::range_value_t<Container>>
			 and std::integral<maybe_value_t<std::ranges::range_value_t<Container>>>
	[[nodiscard]] constexpr auto subtract(const Container& container) -> maybe_value_t<std::ranges::range_value_t<Container>>
	{
		using ValueType = std::remove_cvref_t<std::ranges::range_value_t<Container>>;
		using T         = maybe_value_t<ValueType>;

		return std::ranges::fold_left_first(
				 container | std::views::transform([](const ValueType& value) { return operand<T>(value, T{0}); }),
				 [](T acc, T v) -> T { return static_cast<T>(acc - v); })
		  .value_or(T{});
	}

	template<arithmetic I, std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
	[[nodiscard]] constexpr auto subtract(const Container& container, Projection projection = {}) -> I
	{
		return std::ranges::fold_left_first(
				 container | std::views::transform(projection)
				   | std::views::transform([](const auto& value) { return operand<I>(value, I{0}); }),
				 [](I acc, I value) -> I { return static_cast<I>(acc - value); })
		  .value_or(I{});
	}

	// ##############################################################################
	// product ######################################################################
	template<class A, class... Args>
	constexpr A product(A a, A b, Args... args)
	{
		static_assert(can_multiply_v<A, A>, "Cannot multiply types");

		if constexpr (sizeof...(args) == 0)
			return a * b;
		else
			return product(product(a, b), args...);
	}

	template<std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
			 and (not maybe_like<std::ranges::range_value_t<Container>> or not std::same_as<Projection, std::identity>)
	auto product(const Container& container, Projection projection = {})
	{
		using ValueType
		  = std::remove_cvref_t<std::invoke_result_t<Projection&, std::ranges::range_reference_t<const Container>>>;
		static_assert(can_multiply_v<ValueType, ValueType>, "Cannot multiply projected types on this container");

		return std::ranges::fold_left(container | std::views::transform(projection), ValueType{1}, std::multiplies<>{});
	}

	template<std::ranges::input_range Container>
	requires maybe_like<std::ranges::range_value_t<Container>>
			 and std::integral<maybe_value_t<std::ranges::range_value_t<Container>>>
	[[nodiscard]] constexpr auto product(const Container& container) -> maybe_value_t<std::ranges::range_value_t<Container>>
	{
		using ValueType = std::remove_cvref_t<std::ranges::range_value_t<Container>>;
		using T         = maybe_value_t<ValueType>;

		return std::ranges::fold_left(
		  container | std::views::transform([](const ValueType& value) { return operand<T>(value, T{1}); }),
		  T{1},
		  [](T acc, T v) -> T { return static_cast<T>(acc * v); });
	}

	template<arithmetic I, std::ranges::input_range Container, typename Projection = std::identity>
	requires std::ranges::input_range<const Container>
			 and std::invocable<Projection&, std::ranges::range_reference_t<const Container>>
	[[nodiscard]] constexpr auto product(const Container& container, Projection projection = {}) -> I
	{
		return std::ranges::fold_left(
		  container | std::views::transform(projection)
			| std::views::transform([](const auto& value) { return operand<I>(value, I{1}); }),
		  I{1},
		  [](I acc, I v) -> I { return static_cast<I>(acc * v); });
	}

	// ##############################################################################
	// compare ######################################################################
	template<typename T, typename... Values>
	constexpr bool is_any_of(const T& target, const Values&... values)
	requires(std::equality_comparable_with<T, Values> && ...)
	{
		return ((target == values) or ...);
	}

	template<typename T, typename... Values>
	constexpr bool is_none_of(const T& target, const Values&... values)
	requires(std::equality_comparable_with<T, Values> && ...)
	{
		return ((target != values) and ...);
	}

	// min
	template<std::integral A, std::integral... Args>
	constexpr A vmin(A a, A b, Args... args)
	{
		if constexpr (sizeof...(args) == 0)
			return std::min(a, b);
		else
			return vmin(vmin(a, b), args...);
	}

	template<std::ranges::input_range Container>
	auto min(const Container& container)
	{
		assert::check(not container.empty(), "empty container");

		return *std::ranges::min_element(container);
	}

	// max
	template<std::integral A, std::integral... Args>
	constexpr A vmax(A a, A b, Args... args)
	{
		if constexpr (sizeof...(args) == 0)
			return std::max(a, b);
		else
			return vmax(vmax(a, b), args...);
	}

	template<std::ranges::input_range Container>
	auto max(const Container& container)
	{
		assert::check(not container.empty(), "empty container");
		return *std::ranges::max_element(container);
	}

	// lcm
	template<std::integral A, std::integral... Args>
	constexpr A vlcm(A a, A b, Args... args)
	{
		if constexpr (sizeof...(args) == 0)
			return std::lcm(a, b);
		else
			return vlcm(vlcm(a, b), args...);
	}

	// gcd
	template<std::integral A, std::integral... Args>
	constexpr A vgcd(A a, A b, Args... args)
	{
		if constexpr (sizeof...(args) == 0)
			return std::gcd(a, b);
		else
			return vgcd(vgcd(a, b), args...);
	}

	// push
	auto vpush = [](auto& vec, auto&&... items) { (vec.push_back(std::forward<decltype(items)>(items)), ...); };

	// vsort
	template<sortable... Ts>
	void vsort(Ts&... vs)
	{
		(std::ranges::sort(vs), ...);
	}

	auto try_to_string(const auto input, i32 base = 10) -> std::optional<std::string>
	{
		char buffer[32]{0};


		auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), input, base);
		if (ec != std::errc())
			return {};

		return buffer;
	}

	// concat
	template<std::unsigned_integral T = u64>
	T concat(T x, T y)
	{
		size_t pow{10};
		while (y >= pow)
			pow *= 10;
		return x * pow + y;
	}

	template<std::integral T>
	T concat(T x, T y)
	{
		return as<T>(concat(as<u64>(x), as<u64>(y)));
	}

	template<arithmetic A, arithmetic... Args>
	constexpr A concat(A a, A b, Args... args)
	{
		if constexpr (sizeof...(args) == 0)
			return concat(a, b);
		else
			return concat(concat(a, b), args...);
	}

	template<std::size_t GROUP, std::integral T, std::size_t N>
	requires(GROUP > 0 and N % GROUP == 0)
	auto concat(const std::array<T, N>& values)
	{
		std::array<T, N / GROUP> result{};
		for (std::size_t group = 0; group < result.size(); ++group)
		{
			T value = values[group * GROUP];
			for (std::size_t i = 1; i < GROUP; ++i)
				value = concat(value, values[group * GROUP + i]);
			result[group] = value;
		}
		if constexpr (N / GROUP == 1)
			return result[0];
		else
			return result;
	}

	// concat/vector
	template<std::ranges::input_range... Rs>
	auto concat(const Rs... rs)
	{

		using TYPE = std::common_type_t<std::decay_t<Rs>...>;
		TYPE ret{};
		ret.reserve((rs.size() + ...));

		(std::ranges::copy(rs.begin(), rs.end(), std::back_inserter(ret)), ...);
		return ret;
	}

	template<typename Type, std::size_t... sizes>
	auto concat(const std::array<Type, sizes>&... arrays)
	{
		std::array<Type, (sizes + ...)> result;
		std::size_t                     index{};

		((std::copy_n(arrays.begin(), sizes, result.begin() + index), index += sizes), ...);

		return result;
	}

	// ##############################################################################
	// ##############################################################################

	bool is_equal(std::span<const u8> a, std::span<const u8> b)
	{
		if (a.size() != b.size())
			return false;

		return std::ranges::equal(a, b);
	}

	// ##############################################################################
	// ##############################################################################
	// ##############################################################################

	// unique permutation util
	template<typename T>
	auto unique_permutation_util(std::span<T> span, u64 count, bool unique_check = false) -> std::vector<std::vector<T>>
	{
		if (count == 0)
			count = span.size();

		if (count > span.size())
			return {};

		std::vector<std::vector<T>> results;
		std::vector<T>              current;
		current.reserve(count);
		std::vector<u8> used(span.size(), 0);

		std::ranges::sort(span);

		auto generate = [&](this auto& self)
		{
			if (current.size() == count)
			{
				results.emplace_back(current);
				return;
			}
			for (u64 i = 0; i < span.size(); ++i)
			{
				if (used[i])
					continue;

				// unique check
				if (unique_check and i > 0 and span[i] == span[i - 1] and not used[i - 1])
					continue;

				current.push_back(span[i]);
				used[i] = 1;
				self();
				used[i] = 0;
				current.pop_back();
			}
		};

		generate();
		std::ranges::sort(results);

		return results;
	}

	template<typename T>
	auto permutations_generator_util(
		std::span<const T> span, u64 remaining, std::vector<u8>& used, std::vector<T>& current)
		-> std::generator<std::vector<T>>
	{
		if (remaining == 0)
		{
			co_yield current;
			co_return;
		}

		for (u64 i = 0; i < span.size(); ++i)
		{
			if (used[i])
				continue;

			current.push_back(span[i]);
			used[i] = 1;
			for (auto permutation : permutations_generator_util(span, remaining - 1, used, current))
				co_yield permutation;
			used[i] = 0;
			current.pop_back();
		}
	}

	template<typename T>
	auto permutations_values_generator_util(std::vector<T> values, u64 count) -> std::generator<std::vector<T>>
	{
		std::ranges::sort(values);
		if (count == 0)
			count = values.size();
		if (count > values.size())
			co_return;

		std::vector<u8> used(values.size(), 0);
		std::vector<T> current;
		current.reserve(count);
		for (auto permutation : permutations_generator_util(std::span<const T>{values}, count, used, current))
			co_yield permutation;
	}

	auto permutations_string_generator_util(std::vector<char> values, u64 count) -> std::generator<std::string>
	{
		for (const auto& permutation : permutations_values_generator_util(std::move(values), count))
			co_yield std::string(permutation.begin(), permutation.end());
	}

	template<typename T>
	auto permutations_collect(std::span<T> span, std::size_t count) -> std::vector<std::vector<T>>
	{
		return unique_permutation_util(span, count, false);
	}

	template<basic_container T>
	auto permutations_collect(const T& container, size_t count = 0) -> std::vector<std::vector<typename T::value_type>>
	{
		std::vector<typename T::value_type> vec(container.begin(), container.end());
		return unique_permutation_util(std::span{vec}, count, false);
	}

	auto permutations_collect(std::string_view str, std::size_t count = 0) -> std::vector<std::string>
	{
		std::vector<char> vec(str.begin(), str.end());
		auto              result = permutations_collect(std::span<char>(vec.data(), vec.size()), count);

		std::vector<std::string> strings;
		for (const auto& perm : result)
			strings.emplace_back(perm.begin(), perm.end());


		return strings;
	}

	template<typename T>
	auto permutations(std::span<T> span, u64 count = 0)
		-> std::generator<std::vector<std::remove_cv_t<T>>>
	{
		using value_type = std::remove_cv_t<T>;
		std::vector<value_type> values(span.begin(), span.end());
		return permutations_values_generator_util(std::move(values), count);
	}

	template<non_string_container T>
	auto permutations(const T& container, u64 count = 0)
		-> std::generator<std::vector<typename T::value_type>>
	{
		std::vector<typename T::value_type> values(container.begin(), container.end());
		return permutations_values_generator_util(std::move(values), count);
	}

	auto permutations(std::string_view str, u64 count = 0) -> std::generator<std::string>
	{
		std::vector<char> values(str.begin(), str.end());
		return permutations_string_generator_util(std::move(values), count);
	}

	// unique permutation
	template<typename T>
	auto unique_permutations(std::span<T> span, u64 count) -> std::vector<std::vector<T>>
	{
		return unique_permutation_util(span, count, true);
	}

	template<non_string_container T>
	auto unique_permutations(const T& container, u64 count = 0) -> std::vector<std::vector<typename T::value_type>>
	{
		std::vector<typename T::value_type> vec(container.begin(), container.end());
		return unique_permutation_util(std::span{vec}, count, true);
	}

	auto unique_permutations(std::string_view str, u64 count = 0) -> std::vector<std::string>
	{
		std::vector<char> vec(str.begin(), str.end());
		auto              result = unique_permutations(std::span<char>(vec.data(), vec.size()), count);

		std::vector<std::string> strings;
		for (const auto& perm : result)
			strings.emplace_back(perm.begin(), perm.end());


		return strings;
	}

	// combinations
	template<typename T>
	auto combinations_util(std::span<T> span, u64 count) -> std::vector<std::vector<T>>
	{
		if (count == 0)
			count = span.size();

		if (count > span.size())
			return {};

		std::ranges::sort(span);

		std::vector<std::vector<T>> result;
		std::vector<T>              current;
		current.reserve(count);

		auto generate = [&](this auto& self, u64 start, u64 remaining)
		{
			if (remaining == 0)
			{
				result.emplace_back(current);
				return;
			}
			for (u64 i = start; i < span.size(); ++i)
			{
				current.push_back(span[i]);
				self(i + 1, remaining - 1);
				current.pop_back();
			}
		};
		generate(0, count);

		std::ranges::sort(result);

		return result;
	}

	template<typename T>
	auto combinations_collect(std::span<T> span, u64 count = 0) -> std::vector<std::vector<T>>
	{
		return combinations_util(span, count);
	}

	template<non_string_container T>
	auto combinations_collect(const T& container, u64 count = 0) -> std::vector<std::vector<typename T::value_type>>
	{
		std::vector<typename T::value_type> vec(container.begin(), container.end());
		return combinations_util(std::span{vec}, count);
	}

	auto combinations_collect(std::string_view str, u64 count = 0) -> std::vector<std::string>
	{
		std::vector<char> vec(str.begin(), str.end());
		auto              result = combinations_collect(std::span<char>(vec.data(), vec.size()), count);

		std::vector<std::string> strings;
		for (const auto& perm : result)
			strings.emplace_back(perm.begin(), perm.end());


		return strings;
	}

	template<typename T>
	auto combinations_generator_util(std::span<const T> span, u64 remaining, u64 start, std::vector<T>& current)
		-> std::generator<std::vector<T>>
	{
		if (remaining == 0)
		{
			co_yield current;
			co_return;
		}
		if (remaining > span.size() - start)
			co_return;

		for (u64 i = start; i <= span.size() - remaining; ++i)
		{
			current.push_back(span[i]);
			for (auto combination : combinations_generator_util(span, remaining - 1, i + 1, current))
				co_yield combination;
			current.pop_back();
		}
	}

	template<typename T>
	auto combinations(std::span<T> span, u64 count = 0)
		-> std::generator<std::vector<std::remove_cv_t<T>>>
	{
		using value_type = std::remove_cv_t<T>;
		std::vector<value_type> values(span.begin(), span.end());
		std::ranges::sort(values);

		if (count == 0)
			count = values.size();
		if (count > values.size())
			co_return;

		std::vector<value_type> current;
		current.reserve(count);
		for (auto combination : combinations_generator_util(std::span<const value_type>{values}, count, 0, current))
			co_yield combination;
	}

	template<non_string_container T>
	auto combinations(const T& container, u64 count = 0)
		-> std::generator<std::vector<typename T::value_type>>
	{
		std::vector<typename T::value_type> values(container.begin(), container.end());
		for (auto combination : combinations(std::span{values}, count))
			co_yield combination;
	}

	auto combinations(std::string_view str, u64 count = 0) -> std::generator<std::string>
	{
		std::vector<char> values(str.begin(), str.end());
		for (const auto& combination : combinations(std::span{values}, count))
			co_yield std::string(combination.begin(), combination.end());
	}

	// ##############################################################################
	// ##############################################################################



	template<std::size_t N, typename T, std::size_t... I>
	auto cartesian_product_impl(std::span<const T> input, std::index_sequence<I...>) -> std::generator<std::array<T, N>>
	{
		if constexpr (N == 0)
			co_yield std::array<T, 0>{};
		else
		{
			for (auto&& product : std::views::cartesian_product((static_cast<void>(I), input)...))
				co_yield std::apply([](const auto&... values) { return std::array<T, N>{values...}; }, product);
		}
	}

	template<std::size_t N, typename T>
	auto cartesian_product(std::span<const T> input) -> std::generator<std::array<T, N>>
	{
		return cartesian_product_impl<N>(input, std::make_index_sequence<N>{});
	}

	template<std::size_t N, typename T>
	auto cartesian_product_collect(std::span<const T> input) -> std::vector<std::array<T, N>>
	{
		std::vector<std::array<T, N>> result;
		for (auto&& product : cartesian_product<N>(input))
			result.push_back(product);
		return result;
	}

	template<typename T>
	auto cartesian_product_dynamic_impl(
		std::span<const T> input, std::size_t remaining, std::vector<T>& current) -> std::generator<std::vector<T>>
	{
		if (remaining == 0)
		{
			co_yield current;
			co_return;
		}

		for (const auto& value : input)
		{
			current.push_back(value);
			for (auto product : cartesian_product_dynamic_impl(input, remaining - 1, current))
				co_yield product;
			current.pop_back();
		}
	}

	template<typename T>
	auto cartesian_product(std::span<const T> input, std::size_t dimensions) -> std::generator<std::vector<T>>
	{
		std::vector<T> current;
		current.reserve(dimensions);
		for (auto product : cartesian_product_dynamic_impl(input, dimensions, current))
			co_yield product;
	}

	template<typename T>
	auto cartesian_product_collect(std::span<const T> input, std::size_t dimensions) -> std::vector<std::vector<T>>
	{
		std::vector<std::vector<T>> result;
		for (auto&& product : cartesian_product(input, dimensions))
			result.push_back(product);
		return result;
	}


	// ##############################################################################

	template<typename T>
	auto unique_util(const std::span<T> span) -> std::vector<T>
	{
		std::vector<T> result;
		result.reserve(span.size());

		std::unordered_set<T> seen;

		for (const auto& item : span)
		{
			if (seen.contains(item))
				continue;
			seen.insert(item);
			result.emplace_back(item);
		}

		return result;
	}

	template<typename T>
	auto unique(const T& v) -> std::vector<T>
	{
		auto copy = v;
		return unique_util<T>(std::span{copy});
	}

	template<typename T>
	auto unique(const std::vector<T>& v) -> std::vector<T>
	{
		auto copy = v;
		return unique_util<T>(copy);
	}

	template<typename T>
	auto unique(std::span<T> span) -> std::vector<T>
	{
		return unique_util(span);
	}

	template<typename T, size_t N>
	auto unique(const std::array<T, N>& arr) -> std::vector<T>
	{
		auto copy = arr;
		return unique_util<T>(copy);
	}

	auto unique(std::string_view str) -> std::string
	{
		auto res = unique(std::span<char>(const_cast<char*>(str.data()), static_cast<std::size_t>(str.size())));
		return std::string{res.begin(), res.end()};
	}

	template<arithmetic T>
	auto unique(std::string_view str) -> T
	{
		std::unordered_set s(str.begin(), str.end());
		return as<T>(s.size());
	}

	auto unique(const std::string& str) -> std::string { return unique(std::string_view{str}); }

	// ##############################################################################
	//
	//
	//
	// ##############################################################################

	// isrange
	template<typename T>
	bool isrange(T c, T a, T b)
	{
		return (c >= a) && (c <= b);
	}

	template<arithmetic T>
	auto try_to_number(std::string_view input, int base) -> std::expected<T, std::string>
	{
		auto is_valid_for_base = [](std::string_view s, int base) -> bool
		{
			if (s.empty())
				return false;
			for (char c : s)
			{
				int digit = std::isdigit(c)   ? (c - '0')
							: std::isalpha(c) ? (std::tolower(c) - 'a' + 10)
											  : base; // invalid char → force fail
				if (digit >= base)
					return false;
			}
			return true;
		};

		if (input.empty())
			return std::unexpected("Empty string");

		if (input.starts_with('+'))
			input.remove_prefix(1);

		int parse_base = base;
		if (input.starts_with("0x") || input.starts_with("0X"))
		{
			if (is_valid_for_base(input.substr(2), 16))
			{
				input.remove_prefix(2);
				parse_base = 16;
			}
		}
		else if (input.starts_with("0b") || input.starts_with("0B"))
		{
			if (is_valid_for_base(input.substr(2), 2))
			{
				input.remove_prefix(2);
				parse_base = 2;
			}
		}
		else if (input.starts_with('#'))
		{
			if (is_valid_for_base(input.substr(1), 16))
			{
				input.remove_prefix(1);
				parse_base = 16;
			}
		}

		T val{};

		if constexpr (std::is_floating_point_v<T>)
		{
			auto [ptr, ec] = std::from_chars(input.data(), input.data() + input.size(), val);
			if (ec == std::errc() and ptr == input.data() + input.size())
				return val;

			return std::unexpected(std::format("try_to_number: Failed to convert to float: {}", input));
		}

		if constexpr (std::is_integral_v<T>)
		{
			auto [ptr, ec]{std::from_chars(input.data(), input.data() + input.size(), val, parse_base)};

			if (ec != std::errc{})
			{
				if (ec == std::errc::result_out_of_range)
					return std::unexpected(std::format("try_to_number: Out of range: {}(base {})", input, parse_base));

				return std::unexpected(std::format("try_to_number: Failed to convert: {}(base {})", input, parse_base));
			}

			// re-encode
			if (base != 10 and parse_base != base)
			{
				char buf[64]{};
				auto [p, ec2] = std::to_chars(buf, buf + sizeof(buf), val, base);
				if (ec2 != std::errc{})
					return std::unexpected(std::format("try_to_number: Failed to re-encode to base {}", base));

				T reencoded{};
				auto [p2, ec3] = std::from_chars(buf, p, reencoded, 10);
				if (ec3 != std::errc{})
					return std::unexpected(std::format("try_to_number: Failed to parse re-encoded value"));

				return reencoded;
			}

			return val;
		}
	}

	template<arithmetic T>
	auto to_number(std::string_view input, [[maybe_unused]] int base) -> T
	{
		if (input.empty())
			return T{0};

		if (auto result = try_to_number<T>(input, base); result)
			return *result;


		log::println("to_number(\"{}\"): failed to convert to number", input);
		return T{0};
	}

	template<typename T>
	concept ContainerResize = requires(T a) {
		a.size();
		a.resize(0);
		a.begin();
		a.rbegin();
	};

	// move index
	template<basic_container T>
	void move_index(T& v, size_t oldIndex, size_t newIndex)
	{
		if (oldIndex > v.size() || newIndex > v.size() || oldIndex == newIndex)
			return;

		if (oldIndex > newIndex)
			std::rotate(v.rend() - oldIndex - 1, v.rend() - oldIndex, v.rend() - newIndex);
		else
			std::rotate(v.begin() + oldIndex, v.begin() + oldIndex + 1, v.begin() + newIndex + 1);
	}

	// index_of
	template<non_string_container T, typename U>
	auto try_index_of(const T& v, U find) -> std::optional<u64>
	{
		auto result = std::ranges::find(v, find);
		if (result == v.end())
			return {};

		return std::ranges::distance(v.begin(), result);
	}

	auto try_index_of(std::string_view input, std::string_view substr) -> std::optional<u64>
	{
		auto found = input.find(substr);
		if (found == std::string_view::npos)
			return {};

		return found;
	}

	// take n elements
	template<ContainerResize T>
	auto take(const T& container, size_t count)
	{

		if (count >= container.size())
			return container;

		T result{};
		result.resize(count);
		std::ranges::copy_n(container.begin(), count, result.begin());
		return result;
	}

	template<size_t RSize, typename T, size_t S>
	auto take(const std::array<T, S>& container)
	{
		assert::check(RSize <= container.size(), "Count is larger than the container");


		std::array<T, RSize> result{};
		std::ranges::copy_n(container.begin(), RSize, result.begin());
		return result;
	}

	namespace detail
	{
		template<std::unsigned_integral T>
		[[nodiscard]] constexpr T pow10(std::size_t n) noexcept
		{
			T result{1};
			while (n--)
				result *= 10;
			return result;
		}

		template<std::unsigned_integral T>
		[[nodiscard]] constexpr std::size_t digit_count(T value) noexcept
		{
			std::size_t count{1};
			while (value >= 10)
			{
				value /= 10;
				++count;
			}
			return count;
		}

		template<std::unsigned_integral U>
		[[nodiscard]] constexpr U head_unsigned(U value, std::size_t count) noexcept
		{
			const auto digits = digit_count(value);
			if (count >= digits)
				return value;
			if (count == 0)
				return 0;
			return value / pow10<U>(digits - count);
		}

		template<std::unsigned_integral U>
		[[nodiscard]] constexpr U tail_unsigned(U value, std::size_t count) noexcept
		{
			if (count >= digit_count(value))
				return value;
			if (count == 0)
				return 0;
			return value % pow10<U>(count);
		}

		// Applies `op` to |value| and restores the sign. Safe for INT_MIN.
		template<std::integral T, typename F>
		[[nodiscard]] constexpr T with_magnitude(T value, F&& op) noexcept
		{
			using U = std::make_unsigned_t<T>;

			if constexpr (std::is_signed_v<T>)
			{
				if (value < 0)
				{
					const U magnitude = U{0} - static_cast<U>(value);
					return static_cast<T>(U{0} - op(magnitude));
				}
			}
			return static_cast<T>(op(static_cast<U>(value)));
		}
	} // namespace detail

	template<std::integral T>
	requires(not std::same_as<T, bool>)
	[[nodiscard]] constexpr T head(T value, std::size_t count) noexcept
	{
		return detail::with_magnitude(value, [count](auto m) { return detail::head_unsigned(m, count); });
	}

	template<std::integral T>
	requires(not std::same_as<T, bool>)
	[[nodiscard]] constexpr T tail(T value, std::size_t count) noexcept
	{
		return detail::with_magnitude(value, [count](auto m) { return detail::tail_unsigned(m, count); });
	}

	// head, from index
	template<ContainerResize T>
	auto head(const T& container, size_t count)
	{
		if (count >= container.size())
			return container;

		T result{};
		result.resize(count);
		std::ranges::copy_n(container.begin(), count, result.begin());
		return result;
	}

	template<ContainerResize T>
	auto head(const T& container)
	{
		assert::check(container.size() > 0, "Container must have one or more elements");

		return container[0];
	}

	template<size_t COUNT, typename T, size_t S>
	[[nodiscard]] constexpr auto head(const std::array<T, S>& container)
	{
		static_assert(COUNT <= S, "Can't head longer than container");

		return [&]<size_t... I>(std::index_sequence<I...>)
		{ return std::array<T, COUNT>{container[I]...}; }(std::make_index_sequence<COUNT>{});
	}

	template<size_t COUNT, ContainerResize T>
	auto head(const T& container)
	{
		assert::check(container.size() >= COUNT, "Container must have 1 or more elements");
		return std::span{container}.template first<COUNT>();
	}

	// tail, from end
	template<ContainerResize T>
	auto tail(const T& container, size_t count = 1)
	{
		if (count == 0)
			return T{};

		if (count >= container.size())
			return container;

		T result{};
		result.resize(count);
		std::ranges::copy_n(container.begin() + container.size() - count, result.size(), result.begin());
		return result;
	}

	// tail-array
	template<size_t I, typename T, size_t S>
	auto tail(const std::array<T, S>& container)
	{
		static_assert(I <= S, "Can't tail longer than container");
		std::array<T, I> result{};
		std::ranges::copy_n(container.begin() + S - I, I, result.begin());
		return result;
	}

	// last n elements
	template<ContainerResize T>
	auto last(const T& container, size_t count)
	{
		assert::check(count <= container.size(), "Count is larger than the container");

		if (count == container.size())
			return container;

		T result{};
		result.resize(count);
		std::ranges::copy_n(container.rbegin(), count, result.rbegin());
		return result;
	}

	// last array
	template<size_t RSize, typename T, size_t S>
	auto last(const std::array<T, S>& container)
	{
		assert::check(RSize <= container.size(), "Count is larger than the container");


		std::array<T, RSize> result{};
		std::ranges::copy_n(container.rbegin(), RSize, result.rbegin());
		return result;
	}

	template<std::unsigned_integral T>
	constexpr T pow10(T n)
	{
		T result = 1;
		for (size_t i = 1; i <= n; ++i)
			result *= 10;
		return result;
	}

	// even
	struct even_fn
	{
		template<arithmetic T>
		auto operator()(T&& v) const -> bool
		{
			return (v & 1) == 0;
		}

		template<arithmetic T>
		friend auto operator|(T&& v, even_fn fun)
		{
			return fun(std::forward<T>(v));
		}
	};

	constexpr even_fn is_even;

	// odd
	struct odd_fn
	{
		template<arithmetic T>
		auto operator()(T&& v) const -> bool
		{
			return (v & 1) != 0;
		}

		template<arithmetic T>
		friend auto operator|(T&& v, odd_fn fun)
		{
			return fun(std::forward<T>(v));
		}
	};

	constexpr odd_fn is_odd;

	struct fn_wrapper
	{
		template<std::ranges::input_range R, std::invocable<std::ranges::range_value_t<R>> Pred>
		auto operator()(R&& range, Pred&& pred) const
		{
			// Return a lazy transformed view
			return std::forward<R>(range) | std::ranges::views::transform(std::forward<Pred>(pred));
		}
	};

	size_t int_log2(uint64_t x) { return 63 - std::countl_zero(x | 1); }

	template<std::integral T>
	T round_up(T value, T multiple)
	{
		if (multiple == 0)
			return value;

		T divided = (value + multiple - 1) / multiple;
		return divided * multiple;
	}

	export template<std::integral T>
	T round_down(T value, T multiple)
	{
		if (multiple == 0)
			return value;

		return (value / multiple) * multiple;
	}

	export template<u64 Nearest, std::unsigned_integral T>
	T round_to_nearest(T value)
	{
		static_assert(Nearest > 0, "Nearest must be greater than 0");
		static_assert(Nearest <= static_cast<u64>(std::numeric_limits<T>::max()), "Nearest does not fit in T");

		const T mod = value % static_cast<T>(Nearest);
		if (mod * 2 >= Nearest)
		{
			if (value > (std::numeric_limits<T>::max() - (Nearest - mod)))
				return (value / static_cast<T>(Nearest)) * static_cast<T>(Nearest);
			return value + (static_cast<T>(Nearest) - mod);
		}
		return value - mod;
	}

	template<u64 Nearest, std::signed_integral T>
	T round_to_nearest(T value)
	{
		static_assert(Nearest > 0, "Nearest must be greater than 0");
		static_assert(Nearest <= static_cast<u64>(std::numeric_limits<T>::max()), "Nearest does not fit in T");

		const T nearest = static_cast<T>(Nearest);
		const T mod     = value % nearest;

		if (mod == 0)
			return value;

		const T abs_mod = mod < 0 ? -mod : mod;
		if (abs_mod * 2 >= nearest)
			return value - mod + (value < 0 ? -nearest : nearest);

		return value - mod;
	}

	// return nth digit from the right: (12345,3) returns the 100ths digit 3
	template<std::integral T>
	T nth_digit(T num, i32 n)
	{
		T   divisor = 1;
		T   base    = 10;
		i32 exp     = n - 1;

		while (exp > 0)
		{
			if (exp % 2 == 1)
				divisor *= base;

			base *= base;
			exp /= 2;
		}

		if constexpr (std::is_unsigned_v<T>)
			return (num / divisor) % 10;
		else
		{
			T abs_num = num > 0 ? num : -num;
			return (abs_num / divisor) % 10;
		}
	}

#ifdef _DEBUG
	// count_digits, only positives, takes abs
	size_t count_digits(const u64 v)
	{
		if (v == 0)
			return 1;
		return static_cast<size_t>(std::log10(v) + 1);
	}

	template<std::signed_integral T>
	size_t count_digits(T v)
	{
		const u64 magnitude = v < 0 ? static_cast<u64>(-(v + 1)) + 1 : static_cast<u64>(v);
		return count_digits(magnitude);
	}
#else

	// count_digits, only positives, takes abs
	size_t count_digits(const u64 v)
	{
		constexpr uint64_t table[] = {
		  9,
		  99,
		  999,
		  9999,
		  99999,
		  999'999,
		  9'999'999,
		  99'999'999,
		  999'999'999,
		  9'999'999'999,
		  99'999'999'999,
		  999'999'999'999,
		  9'999'999'999'999,
		  99'999'999'999'999,
		  999'999'999'999'999ull,
		  9'999'999'999'999'999ull,
		  99'999'999'999'999'999ull,
		  999'999'999'999'999'999ull,
		  9'999'999'999'999'999'999ull};

		size_t y = (19 * int_log2(v) >> 6);
		y += v > table[y];
		return y + 1;
	}

	template<std::signed_integral T>
	size_t count_digits(T v)
	{
		return count_digits(as<u64>(v < 0 ? -v : v));
	}
#endif

	template<arithmetic T>
	constexpr auto split_digit(T v) -> std::pair<T, T>
	{
		const auto digit_count = count_digits(v);
		assert::check(digit_count > 1, "Cannot split single digit");

		auto divisor = as<T>(pow10(digit_count / 2));

		T r1 = static_cast<T>(v / divisor);
		T r2 = static_cast<T>(v - r1 * divisor);
		if constexpr (std::is_unsigned_v<T>)
			return std::make_pair(r1, r2);
		else
			return std::make_pair(r1, r2 < 0 ? -r2 : r2);
	}

	// Prettys
	std::string human_readable_bytes(u64 bytes)
	{
		constexpr std::array<char[6], 9> unit{{"bytes", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB", "ZiB", "YiB"}};

		auto count = static_cast<f64>(bytes);
		u64  suffix{0};

		while (count >= static_cast<f64>(1_KiB) and suffix < unit.size() - 1)
		{
			suffix++;
			count /= static_cast<f64>(1_KiB);
		}

		if (std::fabs(count - std::floor(count)) == 0.0)
			return std::format("{} {}", static_cast<u64>(count), unit[suffix]);
		return std::format("{:.2f} {}", count, unit[suffix]);
	}

	std::string pretty_bytes(u64 bytes)
	{

		std::string ret;
		ret.reserve(64);

		std::function<void(u64, std::string_view)> add_unit = [&bytes, &ret](u64 unit, std::string_view unitstr)
		{
			if (unit == 0)
			{
				if (bytes > 0)
					ret += std::format("{}{} byte{}", (ret.empty() ? "" : ", "), bytes, bytes > 1 ? "s" : "");
				return;
			}

			u64 count = 0;
			while (bytes >= unit)
			{
				bytes -= unit;
				count += 1;
			}

			if (count > 0)
				ret += std::format("{}{} {}", (ret.empty() ? "" : ", "), count, unitstr);
		};

		add_unit(1024 * 1_TiB, "PiB");
		add_unit(1_TiB, "TiB");
		add_unit(1_GiB, "GiB");
		add_unit(1_MiB, "MiB");
		add_unit(1_KiB, "KiB");
		add_unit(0, "bytes");

		return ret;
	}

	template<typename T, typename R>
	std::string pretty_time(std::chrono::duration<T, R> duration)
	{

		auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(duration);
		duration -= milliseconds;

		auto seconds = std::chrono::duration_cast<std::chrono::seconds>(milliseconds);
		milliseconds -= seconds;

		auto minutes = std::chrono::duration_cast<std::chrono::minutes>(seconds);
		seconds -= minutes;

		auto hours = std::chrono::duration_cast<std::chrono::hours>(minutes);
		minutes -= hours;

		auto days = std::chrono::duration_cast<std::chrono::days>(hours);
		hours -= days;

		auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(duration);
		duration -= microseconds;


		std::string result;
		result.reserve(64);


		if (days.count() > 0)
			result += std::format("{} ", days);
		if (hours.count() > 0)
			result += std::format("{} ", hours);
		if (minutes.count() > 0)
			result += std::format("{} ", minutes);
		if (seconds.count() > 0)
			result += std::format("{} ", seconds);
		if (milliseconds.count() > 0)
			result += std::format("{} ", milliseconds);
		if (microseconds.count() > 0)
			result += std::format("{} ", microseconds);
		if (duration.count() > 0)
			result += std::format("{}", duration);


		if (result.back() == ' ')
			result.resize(result.size() - 1);
		result.shrink_to_fit();

		return result;
	}

	// ###############################


	// ###############################

	void delta_encode(std::span<u8> input)
	{
		if (input.empty())
			return;

		u8 last = 0;
		for (auto& i : input)
		{
			u8 current = i;
			i          = current - last;
			last       = current;
		}
	}

	void delta_decode(std::span<u8> input)
	{
		if (input.empty())
			return;

		u8 last = 0;
		for (auto& i : input)
		{
			u8 delta = i;
			i        = delta + last;
			last     = i;
		}
	}

	// ####################################################################################
	// ####################################################################################
	//		█████    ██████    ████    ██████   ██████   █    █   ██████
	//		█    █     ██     █          ██     █         █  █      ██
	//		█████      ██     █  ███     ██     ████       ██       ██
	//		█    █     ██     █    █     ██     █         █  █      ██
	//		█████    ██████    ████      ██     ██████   █    █     ██
	// ####################################################################################
	//
	//		#####    ######    ####    ######   ######   #    #   ######
	//		#    #     ##     #          ##     #         #  #      ##
	//		#####      ##     #  ###     ##     ####       ##       ##
	//		#    #     ##     #    #     ##     #         #  #      ##
	//		#####    ######    ####      ##     ######   #    #     ##
	//
	// ####################################################################################

	struct Glyph
	{
		std::array<uint8_t, 5> rows;
		int                    width = 6;
	};

	const std::unordered_map<char, Glyph> GLYPHS = {
	  {'A', {{{0b01'1110, 0b10'0001, 0b11'1111, 0b10'0001, 0b10'0001}}}},
	  {'B', {{{0b11'1110, 0b10'0001, 0b11'1110, 0b10'0001, 0b11'1110}}}},
	  {'C', {{{0b01'1111, 0b10'0000, 0b10'0000, 0b10'0000, 0b01'1111}}}},
	  {'D', {{{0b11'1110, 0b10'0001, 0b10'0001, 0b10'0001, 0b11'1110}}}},
	  {'E', {{{0b11'1111, 0b10'0000, 0b11'1100, 0b10'0000, 0b11'1111}}}},
	  {'F', {{{0b11'1111, 0b10'0000, 0b11'1100, 0b10'0000, 0b10'0000}}}},
	  {'G', {{{0b01'1111, 0b10'0000, 0b10'0111, 0b10'0001, 0b01'1111}}}},
	  {'H', {{{0b10'0001, 0b10'0001, 0b11'1111, 0b10'0001, 0b10'0001}}}},
	  {'I', {{{0b11'1111, 0b00'1100, 0b00'1100, 0b00'1100, 0b11'1111}}}},
	  {'J', {{{0b00'1111, 0b00'0001, 0b00'0001, 0b10'0001, 0b01'1110}}}},
	  {'K', {{{0b10'0011, 0b10'0100, 0b11'1000, 0b10'0100, 0b10'0011}}}},
	  {'L', {{{0b10'0000, 0b10'0000, 0b10'0000, 0b10'0000, 0b11'1111}}}},
	  {'M', {{{0b10'0001, 0b11'0011, 0b10'1101, 0b10'0001, 0b10'0001}}}},
	  {'N', {{{0b10'0001, 0b11'0001, 0b10'1001, 0b10'0101, 0b10'0011}}}},
	  {'O', {{{0b01'1110, 0b10'0001, 0b10'0001, 0b10'0001, 0b01'1110}}}},
	  {'P', {{{0b11'1110, 0b10'0001, 0b11'1110, 0b10'0000, 0b10'0000}}}},
	  {'Q', {{{0b01'1110, 0b10'0001, 0b10'0001, 0b10'0011, 0b01'1111}}}},
	  {'R', {{{0b11'1110, 0b10'0001, 0b11'1110, 0b10'0010, 0b10'0001}}}},
	  {'S', {{{0b01'1111, 0b10'0000, 0b01'1110, 0b00'0001, 0b11'1110}}}},
	  {'T', {{{0b11'1111, 0b00'1100, 0b00'1100, 0b00'1100, 0b00'1100}}}},
	  {'U', {{{0b10'0001, 0b10'0001, 0b10'0001, 0b10'0001, 0b01'1110}}}},
	  {'V', {{{0b10'0001, 0b10'0001, 0b10'0001, 0b01'0010, 0b00'1100}}}},
	  {'W', {{{0b10'0001, 0b10'0001, 0b10'1101, 0b11'0011, 0b10'0001}}}},
	  {'X', {{{0b10'0001, 0b01'0010, 0b00'1100, 0b01'0010, 0b10'0001}}}},
	  {'Y', {{{0b10'0001, 0b01'0010, 0b00'1100, 0b00'1100, 0b00'1100}}}},
	  {'Z', {{{0b11'1111, 0b00'0010, 0b00'0100, 0b00'1000, 0b11'1111}}}},
	  {'0', {{{0b01'1110, 0b10'0011, 0b10'0101, 0b11'0001, 0b01'1110}}}},
	  {'1', {{{0b00'1100, 0b01'1100, 0b00'1100, 0b00'1100, 0b11'1111}}}},
	  {'2', {{{0b01'1110, 0b10'0001, 0b00'0110, 0b01'1000, 0b11'1111}}}},
	  {'3', {{{0b11'1110, 0b00'0001, 0b01'1110, 0b00'0001, 0b11'1110}}}},
	  {'4', {{{0b10'0001, 0b10'0001, 0b11'1111, 0b00'0001, 0b00'0001}}}},
	  {'5', {{{0b11'1111, 0b10'0000, 0b11'1110, 0b00'0001, 0b11'1110}}}},
	  {'6', {{{0b01'1111, 0b10'0000, 0b11'1110, 0b10'0001, 0b01'1110}}}},
	  {'7', {{{0b11'1111, 0b00'0001, 0b00'0010, 0b00'0100, 0b00'0100}}}},
	  {'8', {{{0b01'1110, 0b10'0001, 0b01'1110, 0b10'0001, 0b01'1110}}}},
	  {'9', {{{0b01'1110, 0b10'0001, 0b01'1111, 0b00'0001, 0b11'1110}}}},
	  {' ', {{{0b00'0000, 0b00'0000, 0b00'0000, 0b00'0000, 0b00'0000}}, 3}},
	  {'?', {{{0b01'1110, 0b10'0001, 0b00'0110, 0b00'0000, 0b00'0100}}}},
	  {'.', {{{0b00'0000, 0b00'0000, 0b00'0000, 0b00'0000, 0b00'1100}}}},
	  {'-', {{{0b00'0000, 0b00'0000, 0b11'1110, 0b00'0000, 0b00'0000}}, 5}},
	  {'!', {{{0b00'1100, 0b00'1100, 0b00'1100, 0b00'0000, 0b00'1100}}, 4}},
	  {',', {{{0b0'0000, 0b0'0000, 0b0'0000, 0b0'0100, 0b0'1000}}}},
	  {'.', {{{0b0'0000, 0b0'0000, 0b0'0000, 0b0'0100, 0b0'0100}}}},
	  {':', {{{0b0'0000, 0b0'0100, 0b0'0000, 0b0'0100, 0b0'0000}}}},
	  {';', {{{0b0'0000, 0b0'0100, 0b0'0000, 0b0'0100, 0b0'1000}}}},
	  {'#', {{{0b0'1010, 0b1'1111, 0b0'1010, 0b1'1111, 0b0'1010}}}},
	  {'%', {{{0b1'1001, 0b1'1010, 0b0'0100, 0b0'1011, 0b1'0011}}}},
	  {'*', {{{0b0'0100, 0b1'0101, 0b0'1110, 0b1'0101, 0b0'0100}}}}

	};

	[[nodiscard]]
	std::string big_text(std::string_view text)
	{
		constexpr int              ROWS   = 5;
		constexpr std::string_view FILLED = "█";
		constexpr std::string_view EMPTY  = " ";

		std::array<std::string, ROWS> lines;

		for (char c : text)
		{
			const char   upper = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			const auto   it    = GLYPHS.find(upper);
			const Glyph& g     = (it != GLYPHS.end()) ? it->second : GLYPHS.at('?');


			for (int row = 0; row < ROWS; ++row)
			{
				for (int col = 0; col < g.width; ++col)
				{
					// MSB = leftmost: shift right by (width-1-col) to get current bit
					const bool filled = (g.rows[row] >> (g.width - 1 - col)) & 1;
					lines[row] += filled ? FILLED : EMPTY;
				}
				lines[row] += ' '; // letter spacing
			}
		}

		std::string result;
		result.reserve(ROWS * (text.size() * 8));
		for (const auto& line : lines)
		{
			result += line;
			result += '\n';
		}
		return result;
	}

	export bool has_bom_utf8(std::span<const u8> data)
	{
		return data.size() >= 3 and data[0] == 0xEF and data[1] == 0xBB and data[2] == 0xBF;
	}

	namespace detail
	{
		[[nodiscard]] constexpr auto is_suspicious(u8 b) noexcept -> bool
		{
			constexpr auto allowed_controls = std::array<u8, 5>{
			  0x09,
			  0x0A,
			  0x0B,
			  0x0C,
			  0x0D,
			};
			if (b >= 0x20 && b <= 0x7E)
				return false;
			if (b >= 0x80)
				return false;
			return not std::ranges::contains(allowed_controls, b);
		}

	} // namespace detail

	// detect binary content: 0-100
	export f32 binary_percentage(std::span<const u8> buffer)
	{
		constexpr u64 k_sample_max    = 4096;
		constexpr u64 k_sample_passes = 4;
		std::mt19937  rng{std::random_device{}()};

		if (buffer.empty() or has_bom_utf8(buffer))
			return 0.0f;

		if (buffer.size() <= k_sample_max)
		{
			const f64 suspicious = static_cast<f64>(std::ranges::count_if(buffer, detail::is_suspicious));
			return static_cast<f32>((suspicious / static_cast<f64>(buffer.size())) * 100.0);
		}

		const u64                          max_offset = buffer.size() - k_sample_max;
		std::uniform_int_distribution<u64> dist{0, max_offset};

		f64 total_suspicious = 0.0;
		f64 total_bytes      = 0.0;

		for (u64 i = 0; i < k_sample_passes; ++i)
		{
			const auto window = buffer.subspan(dist(rng), k_sample_max);
			total_suspicious += static_cast<f64>(std::ranges::count_if(window, detail::is_suspicious));
			total_bytes += static_cast<f64>(window.size());
		}

		return static_cast<f32>((total_suspicious / total_bytes) * 100.0);
	}

} // namespace deckard
