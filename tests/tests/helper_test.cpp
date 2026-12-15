#include <catch2/catch_all.hpp>


import std;
import deckard.views;
import deckard.callbacks;
import deckard.helpers;
import deckard.stringhelper;
import deckard.types;
import deckard.as;
import deckard.enums;
import deckard.vec;
import deckard.circular_buffer;


using namespace deckard;
using namespace deckard::string;
using namespace deckard::literals;
using namespace deckard::vec;

using namespace std::string_literals;
using namespace std::string_view_literals;
using namespace std::chrono_literals;

int free_function() noexcept { return 555; }

class function_class
{
public:
	int method(int i) noexcept { return i * 2; }

	void void_method(int i) noexcept { (void)i; }
};

TEST_CASE("invoke_if", "[invoke_if]")
{


	using void_callback       = std::move_only_function<void() noexcept>;
	using void_callback_param = std::move_only_function<void(int) noexcept>;
	using callback            = std::move_only_function<int() noexcept>;
	using callback_param      = std::move_only_function<int(int) noexcept>;

	void_callback       valid_void_callable       = []() noexcept { };
	void_callback_param valid_void_callable_param = [](int x) noexcept { (void)x; };

	void_callback       invalid_void_callable;
	void_callback_param invalid_void_callable_param;

	callback       valid_callable       = []() noexcept { return 42; };
	callback_param valid_callable_param = [](int x) noexcept { return x * 2; };

	callback       invalid_callable;
	callback_param invalid_callable_param;

	using callback_param3                 = std::move_only_function<int(int, int, int) noexcept>;
	callback_param3 valid_callable_param3 = [](int x, int y, int z) noexcept { return x + y + z; };

	SECTION("valid callable")
	{
		if (auto r = invoke_if(valid_callable); r)
			CHECK(r.value() == 42);

		if (auto r = invoke_if(valid_void_callable); r)
			CHECK(r.has_value());

		if (auto r = invoke_if(valid_callable_param, 21); r)
			CHECK(r.value() == 42);

		if (auto r = invoke_if(valid_void_callable_param, 21); r)
			CHECK(r.has_value());

		if (auto r = invoke_if(valid_callable_param3, 10, 20, 30); r)
			CHECK(r.value() == 60);
	}

	SECTION("conditional true")
	{
		if (auto r = invoke_if(true, valid_callable); r)
			CHECK(r.value() == 42);

		if (auto r = invoke_if(true, valid_void_callable); r)
			CHECK(r.has_value());

		if (auto r = invoke_if(true, valid_callable_param, 21); r)
			CHECK(r.value() == 42);

		if (auto r = invoke_if(true, valid_void_callable_param, 21); r)
			CHECK(r.has_value());
	}

	SECTION("invalid callable")
	{
		if (auto r = invoke_if(invalid_callable); not r)
			CHECK(r.error() == invoke_error::callable_invalid);

		if (auto r = invoke_if(invalid_void_callable); not r)
			CHECK(r.error() == invoke_error::callable_invalid);

		if (auto r = invoke_if(invalid_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::callable_invalid);

		if (auto r = invoke_if(invalid_void_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::callable_invalid);
	}

	SECTION("conditional false")
	{
		if (auto r = invoke_if(false, valid_callable); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, valid_void_callable); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, valid_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, valid_void_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);
	}

	SECTION("conditional false with invalid callable")
	{
		if (auto r = invoke_if(false, invalid_callable); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, invalid_void_callable); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, invalid_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(false, invalid_void_callable_param, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);
	}

	SECTION("raw lambdas")
	{
		auto lambda = [](int x, int y) noexcept { return x + y; };
		if (auto r = invoke_if(lambda, 21, 21); r)
			CHECK(r.value() == 42);

		int (*fn_ptr)(int) = [](int x) noexcept { return x * 2; };
		if (auto r = invoke_if(fn_ptr, 21); r)
			CHECK(r.value() == 42);

		int (*null_fn_ptr)(int) = nullptr;
		if (auto r = invoke_if(null_fn_ptr, 21); not r)
			CHECK(r.error() == invoke_error::callable_invalid);

		if (auto r = invoke_if(false, lambda, 21, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(free_function); r)
			CHECK(r.value() == 555);

		if (auto r = invoke_if(&function_class::method, function_class{}, 21); r)
			CHECK(r.value() == 42);


		if (auto r = invoke_if(false, &function_class::method, function_class{}, 21); not r)
			CHECK(r.error() == invoke_error::conditional_failed);

		if (auto r = invoke_if(&function_class::void_method, function_class{}, 21); r)
			CHECK(r.has_value());

		function_class obj;
		if (auto r = invoke_if(&function_class::method, &obj, 21); r)
			CHECK(r.value() == 42);
	}

	SECTION("argument forward")
	{
		auto move_fn = [](std::unique_ptr<int> ptr) noexcept { return *ptr; };
		auto ptr     = std::make_unique<int>(42);

		if (auto r = invoke_if(move_fn, std::move(ptr)); r)
			CHECK(r.value() == 42);
	}
}

void free_function_for_fixed(int& x) noexcept { x *= 2; }

TEST_CASE("fixed_callbacks", "[fixed_callbacks]")
{
	using namespace Catch;


	fixed_callbacks<3, int> callbacks{};

	int call_count{0};
	int last_value{0};

	SECTION("add and invoke")
	{
		call_count = 0;

		(void)callbacks.add(
		  [&](int x) noexcept
		  {
			  CHECK(x == 42);
			  ++call_count;
		  });

		(void)callbacks.add(
		  [&](int x) noexcept
		  {
			  CHECK(x * 2 == 84);
			  ++call_count;
		  });

		(void)callbacks.add([&](int x) noexcept { last_value = x; });

		callbacks.invoke(42);
		CHECK(call_count == 2);
		CHECK(last_value == 42);
	}
	SECTION("size and empty")
	{

		CHECK(callbacks.empty());
		CHECK(callbacks.size() == 0);
		(void)callbacks.add([](int x) noexcept { (void)x; });
		CHECK(not callbacks.empty());
		CHECK(callbacks.size() == 1);
		CHECK(last_value == 0);
	}


	SECTION("clear")
	{
		(void)callbacks.add([](int x) noexcept { (void)x; });
		callbacks.clear();
		CHECK(callbacks.empty());
		CHECK(callbacks.size() == 0);
	}

	//
	fixed_callbacks<2, float, std::string> small_callbacks{};

	SECTION("add and invoke with different types")
	{
		float       last_float{0.0f};
		std::string last_string;

		(void)small_callbacks.add(
		  [&](float f, std::string s) noexcept
		  {
			  last_float  = f;
			  last_string = std::move(s);
		  });

		small_callbacks.invoke(3.14f, "test");

		CHECK(last_float == Approx(3.14f));
		CHECK(last_string == "test");
	}

	SECTION("free function")
	{
		fixed_callbacks<2, int&> cb{};
		int                      result = 21;
		REQUIRE(cb.add(free_function_for_fixed));
		REQUIRE(cb.size() == 1);

		cb.invoke(result);
		CHECK(result == 42);
	}

	class function_class_fixed
	{
	public:
		void method(int i) noexcept { x = i * 2; }

		int get() const noexcept { return x; }

	private:
		int x{0};
	};

	SECTION("function class")
	{
		fixed_callbacks<2, function_class_fixed&, int> cb{};
		function_class_fixed                           obj{};
		REQUIRE(cb.add(&function_class_fixed::method));
		REQUIRE(cb.size() == 1);

		cb.invoke(obj, 21);

		CHECK(obj.get() == 42);
	}
}

TEST_CASE("float bits uint", "[float][bits][uint]")
{
	using namespace Catch;

	SECTION("float_bits_to_uint")
	{
		CHECK(float_bits_to_uint(1.0f) == 0x3F80'0000_u32);
		CHECK(float_bits_to_uint(-1.0f) == 0xBF80'0000_u32);
		CHECK(float_bits_to_uint(0.0f) == 0x0000'0000_u32);
		CHECK(float_bits_to_uint(-0.0f) == 0x8000'0000_u32);
		CHECK(float_bits_to_uint(123.456f) == 0x42F6'E979_u32);
		CHECK(float_bits_to_uint(1.0) == 0x3FF0'0000'0000'0000_u64);
		CHECK(float_bits_to_uint(-1.0) == 0xBFF0'0000'0000'0000_u64);
		CHECK(float_bits_to_uint(0.0) == 0x0000'0000'0000'0000_u64);
		CHECK(float_bits_to_uint(-0.0) == 0x8000'0000'0000'0000_u64);
		CHECK(float_bits_to_uint(123.456) == 0x405E'DD2F'1A9F'BE77_u64);
	}

	SECTION("uint_bits_to_float")
	{
		CHECK(uint_bits_to_float(0x3F80'0000_u32) == 1.0f);
		CHECK(uint_bits_to_float(0xBF80'0000_u32) == -1.0f);
		CHECK(uint_bits_to_float(0x0000'0000_u32) == 0.0f);
		CHECK(uint_bits_to_float(0x8000'0000_u32) == -0.0f);
		CHECK(uint_bits_to_float(0x42F6'E979_u32) == Approx(123.456f).margin(0.000001f));
		CHECK(uint_bits_to_float(0x3FF0'0000'0000'0000_u64) == 1.0);
		CHECK(uint_bits_to_float(0xBFF0'0000'0000'0000_u64) == -1.0);
		CHECK(uint_bits_to_float(0x0000'0000'0000'0000_u64) == 0.0);
		CHECK(uint_bits_to_float(0x8000'0000'0000'0000_u64) == -0.0);
		CHECK(uint_bits_to_float(0x405E'DD2F'1A9F'BE77_u64) == Approx(123.456).margin(0.000001));
	}
}

TEST_CASE("circular_buffer", "[circular_buffer]")
{
	circular_buffer<int> buffer(3);
	SECTION("initial state")
	{
		CHECK(buffer.size() == 0);
		CHECK(buffer.capacity() == 3);

		buffer.push(1);
		CHECK(buffer.size() == 1);

		buffer.push(2);
		CHECK(buffer.size() == 2);

		buffer.push(3);
		CHECK(buffer.size() == 3);

	}

	SECTION("push and access")
	{
		buffer.push(1);
		buffer.push(2);
		buffer.push(3);
		CHECK(buffer.size() == 3);
		CHECK(buffer[0] == 1);
		CHECK(buffer[1] == 2);
		CHECK(buffer[2] == 3);
		buffer.push(4);
		CHECK(buffer.size() == 3);
		CHECK(buffer[0] == 2);
		CHECK(buffer[1] == 3);
		CHECK(buffer[2] == 4);
	}

	SECTION("string")
	{
		circular_buffer<std::string> str_buffer(2);
		str_buffer.push("Hello");
		str_buffer.push("World");
		CHECK(str_buffer.size() == 2);
		CHECK(str_buffer[0] == "Hello");
		CHECK(str_buffer[1] == "World");
		str_buffer.push("New");
		CHECK(str_buffer.size() == 2);
		CHECK(str_buffer[0] == "World");
		CHECK(str_buffer[1] == "New");
	}


	SECTION("clear")
	{
		buffer.push(1);
		buffer.push(2);
		buffer.clear();
		CHECK(buffer.size() == 0);
	}

	

}




TEST_CASE("as", "[as]")
{
	SECTION("string to number")
	{

		CHECK(123 == as<i32>("123"));
		CHECK(123.456f == as<f32>("123.456"));
		CHECK(-123.456f == as<f32>("-123.456"));
		CHECK(456.654 == as<f64>("456.654"));
		CHECK(128 == as<u8>("128"));
		CHECK(666 == as<i16>("#29A"));


		std::string_view hex_str = "0x29a";
		CHECK(as<u32>(hex_str, 8) == 1232);
		CHECK(as<std::string>(666u, 8) == "1232");
	}
	SECTION("number to string")
	{
		CHECK("ffff"sv == as<std::string>(0xFFFF, 16));
		CHECK(0xFFFF == as<u32>("0xFFFF", 16));
	}

	SECTION("float to integer")
	{
		CHECK(123 == as<i32>(123.456f));
		CHECK(-456 == as<i32>(-456.456f));
	}

	SECTION("float to float") { }

	SECTION("load_as/load_as_be") { }

} // namespace deckard::helpers

TEST_CASE("helpers", "[helpers]")
{

	SECTION("read_le/read_be")
	{
		std::array<u8, 8> buf{0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x00};

		CHECK(read_le<u8>(buf) == 0x77_u8);
		CHECK(read_le<u16>(buf) == 0x6677_u16);
		CHECK(read_le<u32>(buf) == 0x4455'6677_u32);
		CHECK(read_le<u64>(buf) == 0x0011'2233'4455'6677_u64);

		CHECK(read_be<u8>(buf) == 0x77_u8);
		CHECK(read_be<u16>(buf) == 0x7766_u16);
		CHECK(read_be<u32>(buf) == 0x7766'5544_u32);
		CHECK(read_be<u64>(buf) == 0x7766'5544'3322'1100_u64);

		// Signed
		{
			std::array<u8, 1> neg{0xFE_u8};
			CHECK(read_le<i8>(neg) == static_cast<i8>(-2)); // 0xFE
			CHECK(read_be<i8>(neg) == static_cast<i8>(-2)); // 0xFE
		}
		{
			std::array<u8, 2> neg{0xFE_u8, 0xFF_u8};
			CHECK(read_le<i16>(neg) == static_cast<i16>(-2));
			CHECK(read_be<i16>(neg) == static_cast<i16>(0xFEFF)); // -257
		}
		{
			std::array<u8, 2> neg_be{0xFF_u8, 0xFE_u8};
			CHECK(read_be<i16>(neg_be) == static_cast<i16>(-2));
			CHECK(read_le<i16>(neg_be) == static_cast<i16>(0xFEFF)); // -257
		}
		{
			std::array<u8, 4> neg{0xFE_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8};
			CHECK(read_le<i32>(neg) == static_cast<i32>(-2));
			CHECK(read_be<i32>(neg) == static_cast<i32>(0xFEFF'FFFF)); // -16777217
		}
		{
			std::array<u8, 4> neg_be{0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFE_u8};
			CHECK(read_be<i32>(neg_be) == static_cast<i32>(-2));
			CHECK(read_le<i32>(neg_be) == static_cast<i32>(0xFEFF'FFFF)); // -16777217
		}
		{
			std::array<u8, 8> neg{0xFE_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8};
			CHECK(read_le<i64>(neg) == static_cast<i64>(-2));
			CHECK(read_be<i64>(neg) == static_cast<i64>(0xFEFF'FFFF'FFFF'FFFF)); // -72057594037927937
		}
		{
			std::array<u8, 8> neg_be{0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFF_u8, 0xFE_u8};
			CHECK(read_be<i64>(neg_be) == static_cast<i64>(-2));
			CHECK(read_le<i64>(neg_be) == static_cast<i64>(0xFEFF'FFFF'FFFF'FFFF)); // -72057594037927937
		}
	}

	SECTION("read_le/read_be offset")
	{
		std::array<u8, 10> buf{0x99, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x00};
		CHECK(read_le<u8>(buf, 1) == 0x88_u8);
		CHECK(read_le<u16>(buf, 2) == 0x6677_u16);
		CHECK(read_le<u32>(buf, 3) == 0x3344'5566_u32);
		CHECK(read_le<u64>(buf, 2) == 0x0011'2233'4455'6677_u64);

		CHECK(read_be<u8>(buf, 1) == 0x88_u8);
		CHECK(read_be<u16>(buf, 2) == 0x7766_u16);
		CHECK(read_be<u32>(buf, 3) == 0x6655'4433_u32);
		CHECK(read_be<u64>(buf, 2) == 0x7766'5544'3322'1100_u64);

		// signed with offset
		std::array<u8, 10> s{0xAA_u8, 0xFE_u8, 0xBB_u8, 0xCC_u8, 0xDD_u8, 0xEE_u8, 0xFF_u8, 0x11_u8, 0x22_u8, 0x33_u8};
		CHECK(read_le<i8>(s, 1) == static_cast<i8>(0xFE));                    // -2
		CHECK(read_le<i16>(s, 1) == static_cast<i16>(0xBBFE));                // -17410
		CHECK(read_le<i32>(s, 1) == static_cast<i32>(0xDDCC'BBFE));           // -573785090
		CHECK(read_le<i64>(s, 1) == static_cast<i64>(0x2211'FFEE'DDCC'BBFE)); // 2450205651927358462

		CHECK(read_be<i8>(s, 1) == static_cast<i8>(0xFE));                    // -2
		CHECK(read_be<i16>(s, 1) == static_cast<i16>(0xFEBB));                // -325
		CHECK(read_be<i32>(s, 1) == static_cast<i32>(0xFEBB'CCDD));           // -21246947
		CHECK(read_be<i64>(s, 1) == static_cast<i64>(0xFEBB'CCDD'EEFF'1122)); // -36242258794888862
	}

	SECTION("write_le/write_be")
	{
		std::array<u8, 32> buf{};
		std::fill(buf.begin(), buf.end(), 0_u8);

		write_le<u8>(buf, 0, 0x12_u8);
		CHECK(buf[0] == 0x12_u8);

		write_be<u8>(buf, 1, 0x34_u8);
		CHECK(buf[1] == 0x34_u8);

		write_le<u16>(buf, 0, 0x1234_u16);
		CHECK(buf[0] == 0x34_u8);
		CHECK(buf[1] == 0x12_u8);

		write_be<u16>(buf, 2, 0x1234_u16);
		CHECK(buf[2] == 0x12_u8);
		CHECK(buf[3] == 0x34_u8);

		write_le<u32>(buf, 4, 0x1122'3344_u32);
		CHECK(buf[4] == 0x44_u8);
		CHECK(buf[5] == 0x33_u8);
		CHECK(buf[6] == 0x22_u8);
		CHECK(buf[7] == 0x11_u8);

		write_be<u32>(buf, 8, 0x1122'3344_u32);
		CHECK(buf[8] == 0x11_u8);
		CHECK(buf[9] == 0x22_u8);
		CHECK(buf[10] == 0x33_u8);
		CHECK(buf[11] == 0x44_u8);

		write_le<u64>(buf, 16, 0x1122'3344'5566'7788_u64);
		CHECK(buf[16] == 0x88_u8);
		CHECK(buf[17] == 0x77_u8);
		CHECK(buf[18] == 0x66_u8);
		CHECK(buf[19] == 0x55_u8);
		CHECK(buf[20] == 0x44_u8);
		CHECK(buf[21] == 0x33_u8);
		CHECK(buf[22] == 0x22_u8);
		CHECK(buf[23] == 0x11_u8);

		write_be<u64>(buf, 24, 0x1122'3344'5566'7788_u64);
		CHECK(buf[24] == 0x11_u8);
		CHECK(buf[25] == 0x22_u8);
		CHECK(buf[26] == 0x33_u8);
		CHECK(buf[27] == 0x44_u8);
		CHECK(buf[28] == 0x55_u8);
		CHECK(buf[29] == 0x66_u8);
		CHECK(buf[30] == 0x77_u8);
		CHECK(buf[31] == 0x88_u8);

		write_le<i16>(buf, 12, static_cast<i16>(-2));
		CHECK(buf[12] == 0xFE_u8);
		CHECK(buf[13] == 0xFF_u8);

		write_be<i16>(buf, 14, static_cast<i16>(-2));
		CHECK(buf[14] == 0xFF_u8);
		CHECK(buf[15] == 0xFE_u8);
	}

	SECTION("write_be/write_le span")
	{
		std::array<u8, 4> buf{0};
		std::array<u8, 2> data{0x11, 0x22};

		CHECK(buf[0] == 0);
		CHECK(buf[1] == 0);
		CHECK(buf[2] == 0);
		CHECK(buf[3] == 0);

		write_le<u8>(buf, data, 0);

		CHECK(buf[0] == 0x11);
		CHECK(buf[1] == 0x22);
		CHECK(buf[2] == 0);
		CHECK(buf[3] == 0);

		//

		std::array<u16, 2> buf16{0x3344, 0x5566};
		write_be<u16>(buf, buf16, 0);
		CHECK(buf[0] == 0x33);
		CHECK(buf[1] == 0x44);
		CHECK(buf[2] == 0x55);
		CHECK(buf[3] == 0x66);

		write_le<u16>(buf, buf16, 0);
		CHECK(buf[0] == 0x44);
		CHECK(buf[1] == 0x33);
		CHECK(buf[2] == 0x66);
		CHECK(buf[3] == 0x55);

		//

		std::array<u32, 1> buf32{0xAABB'CCDD};
		write_be<u32>(buf, buf32, 0);
		CHECK(buf[0] == 0xAA);
		CHECK(buf[1] == 0xBB);
		CHECK(buf[2] == 0xCC);
		CHECK(buf[3] == 0xDD);
	}

	SECTION("replace")
	{
		std::string input("hello|world");
		input = replace(input, "|", "=");

		CHECK(input == "hello=world");
	}

	SECTION("transpose vector ints")
	{
		// const std::array<i32, 3>                first_row{1, 2, 3};
		// const std::array<i32, 2>                second_row{4, 5};
		// const std::vector<std::span<const i32>> matrix{std::span<const i32>{first_row}, std::span<const i32>{second_row}};
		// const std::vector<std::vector<i32>>     expected{{1, 4}, {2, 5}, {3, 0}};
		// CHECK(transpose(matrix) == expected);
	}

	SECTION("transpose string vectors")
	{
		// const std::vector<std::string_view> input{"ab", "c"};
		// CHECK(transpose(input) == std::vector<std::string_view>{"ac", "b "});
		//
		// const std::array<i32, 2> first_row{1, 2};
		// const std::array<i32, 1> second_row{3};
		// const std::vector<std::span<const i32>> matrix{
		//   std::span<const i32>{first_row}, std::span<const i32>{second_row}};
		// const std::vector<std::vector<i32>> expected{{1, 3}, {2, 0}};
		// CHECK(transpose(matrix) == expected);
	}

	SECTION("split")
	{
		std::string input("hello|world");
		auto        splitted = split(input, "|");

		CHECK(splitted.size() == 2);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "world");

		auto [first, second] = split<i32, i32>("12,34", ",");
		CHECK(first == 12);
		CHECK(second == 34);

		auto [first_point, second_point] = split<ivec2, ivec2>("12,34|5,3", "|");
		CHECK(first_point == ivec2{12, 34});
		CHECK(second_point == ivec2{5, 3});

		auto [point3, point4] = split<ivec3, ivec4>("1,2,3|4,5,6,7", "|");
		CHECK(point3 == ivec3{1, 2, 3});
		CHECK(point4 == ivec4{4, 5, 6, 7});

		ivec2 point        = split<ivec2>("10,20", ",");
		ivec3 color        = split<ivec3>("10,20,30", ",");
		ivec3 spaced_color = split<ivec3>("1024, 256, 1024", ", ");
		CHECK(point == ivec2{10, 20});
		CHECK(color == ivec3{10, 20, 30});
		CHECK(spaced_color == ivec3{1024, 256, 1024});

		std::string_view input_view = input;
		auto             split_view = split<std::string_view>(input_view, "|");
		CHECK(split_view.size() == 2);
		CHECK(split_view[0] == "hello"sv);
		CHECK(split_view[1] == "world"sv);


		input    = "aa,bb.cc";
		splitted = split(input, ",.");
		CHECK(splitted.size() == 3);
		CHECK(splitted[0] == "aa");
		CHECK(splitted[1] == "bb");
		CHECK(splitted[2] == "cc");


		input    = "rrgwru, gwubwg, wgbbw, bwb, ugrgw, uwgguuw, wuggb, bgwb, ubrr, grruuub, rwbwgbub, wwwggg, uuw";
		splitted = split(input, ", ");
		CHECK(splitted.size() == 13);
	}


	SECTION("split_exact")
	{
		std::string input("hello||world|dog||cat");
		auto        splitted = split_exact(input, "||");

		CHECK(splitted.size() == 3);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "world|dog");
		CHECK(splitted[2] == "cat");

		auto [first, second] = split_exact<i32, i32>("12||34", "||");
		CHECK(first == 12);
		CHECK(second == 34);
	}

	SECTION("split_exact")
	{
		std::string input("hello||||world|dog||cat");
		auto        splitted = split_exact(input, "||", true);

		CHECK(splitted.size() == 4);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "");
		CHECK(splitted[2] == "world|dog");
		CHECK(splitted[3] == "cat");
	}

	SECTION("split_exact")
	{
		std::string input("helloWORLDmagic");
		auto        splitted = split_exact(input, 5);

		CHECK(splitted.size() == 2);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "WORLDmagic");

		auto [first, second] = split_exact<i32, i32>("12345", 2);
		CHECK(first == 12);
		CHECK(second == 345);

		auto [letter, number] = split_exact<char, i32>("R128", 1);
		CHECK(letter == 'R');
		CHECK(number == 128);

		auto [first_text, second_text] = split_exact<std::string, std::string>("helloWORLD", 5);
		CHECK(first_text == "hello");
		CHECK(second_text == "WORLD");
	}

	SECTION("split_stride")
	{
		std::string input("helloWORLDmagic");
		auto        splitted = split_stride(input, 5);

		CHECK(splitted.size() == 3);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "WORLD");
		CHECK(splitted[2] == "magic");

		auto values = split_stride<i32>("123456", 2);
		CHECK(values == std::vector<i32>{12, 34, 56});
	}

	SECTION("split_once")
	{
		std::string input("hello|world|123");
		auto        splitted = split_once(input, "|");

		CHECK(splitted.size() == 2);
		CHECK(splitted[0] == "hello");
		CHECK(splitted[1] == "world|123");

		auto [letter, number] = split_once<char, i32>("R128", "12");
		CHECK(letter == 'R');
		CHECK(number == 8);
	}

	SECTION("trim")
	{
		CHECK(trim_front("\t\n hello \n\t") == "hello \n\t");
		CHECK(trim_back("\t\n hello \n\t") == "\t\n hello");
		CHECK(trim("\t\n hello \n\t") == "hello");
	}

	SECTION("match")
	{
		CHECK(true == match("*X*", "helloXworld"));
		CHECK(false == match("*Y*", "helloXworld"));

		CHECK(true == match("?X*world", "XXworld"));
		CHECK(false == match("?X*world", "XYworld"));
	}

	SECTION("ints/static")
	{
		auto [p1, p2, p3, p4] = ints<4>("p=-66,34 v=45,56");

		CHECK(p1 == -66);
		CHECK(p2 == 34);
		CHECK(p3 == 45);
		CHECK(p4 == 56);

		auto [u1, u2, u3] = ints<u32, u32, u32>("123-456,789");
		CHECK(u1 == 123);
		CHECK(u2 == 456);
		CHECK(u3 == 789);

		auto [s1, s2, s3] = ints<i32, i32, i32>("123-456,789");
		CHECK(s1 == 123);
		CHECK(s2 == -456);
		CHECK(s3 == 789);

		const auto unsigned_array = ints<3, u32>("123-456,789");
		CHECK((unsigned_array == std::array<u32, 3>{123, 456, 789}));


		i64 t1 = ints<1>("hello 123");
		CHECK(t1 == 123);
	}

	SECTION("ints/dynamic")
	{
		auto ps = ints("0: p=12,34 v=-45,56");
		CHECK(ps.size() == 5);
		CHECK(ps[0] == 0);
		CHECK(ps[1] == 12);
		CHECK(ps[2] == 34);
		CHECK(ps[3] == -45);
		CHECK(ps[4] == 56);

		const auto unsigned_values = ints<u32>("123-456,789");
		CHECK((unsigned_values == std::vector<u32>{123, 456, 789}));


		std::string csv("1,5,9,7,5,6,7,8,9");
		auto        pcsv = ints(csv);
		CHECK(pcsv.size() == 9);
		CHECK(pcsv[0] == 1);
		CHECK(pcsv[1] == 5);
		CHECK(pcsv[2] == 9);
		CHECK(pcsv[3] == 7);
		CHECK(pcsv[4] == 5);
		CHECK(pcsv[5] == 6);
		CHECK(pcsv[6] == 7);
		CHECK(pcsv[7] == 8);
		CHECK(pcsv[8] == 9);
	}


	SECTION("try_index_of")
	{
		// array
		std::array<u32, 8> input{10, 20, 30, 40, 50, 60, 70, 80};

		auto idx = try_index_of(input, 40);
		CHECK(idx.has_value());
		CHECK(*idx == 3);

		// string
		idx = try_index_of("hello world lazy dog"sv, "world");
		CHECK(idx.has_value());
		CHECK(6 == *idx);

		idx = try_index_of("hello world lazy dog"sv, "l");
		CHECK(idx.has_value());
		CHECK(2 == *idx);

		idx = try_index_of("hello world lazy dog"sv, "Q");
		CHECK(not idx.has_value());
	}

	SECTION("take")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{10, 20, 30};

		auto first = take(input, 3);
		CHECK(first.size() == 3);
		CHECK(first == real);

		CHECK(take(input, 10).size() == 8);
	}

	SECTION("take array")
	{
		std::array<u32, 8> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::array<u32, 3> real{10, 20, 30};


		auto first = take<3>(input);
		CHECK(first.size() == 3);
		CHECK(first == real);
	}

	SECTION("head")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{10, 20, 30};

		auto first = head(input, 3);
		CHECK(first.size() == real.size());
		CHECK(first == real);
	}

	SECTION("head")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{10, 20, 30, 40, 50, 60, 70, 80};

		auto first = head(input, 10);
		CHECK(first.size() == real.size());
		CHECK(first == real);

		CHECK(head(input, 0).empty());
	}

	SECTION("head/tail integers") 
	{ 
		CHECK(head(123'456, 3) == 123);
		CHECK(head(-123'456, 3) == -123);
		
		CHECK(tail(123'456, 3) == 456);
		CHECK(tail(-123'456, 3) == -456);


	}

	SECTION("head-array")
	{
		std::array<u32, 8> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::array<u32, 3> real{10, 20, 30};

		auto first = head<3>(input);
		CHECK(first.size() == real.size());
		CHECK(first == real);
	}

	SECTION("tail")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{40, 50, 60, 70, 80};

		auto first = tail(input, 5);
		CHECK(first.size() == real.size());
		CHECK(first == real);

		CHECK(tail(input, 0).empty());
	}


	SECTION("tail")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{10, 20, 30, 40, 50, 60, 70, 80};

		auto first = tail(input, 10);
		CHECK(first.size() == real.size());
		CHECK(first == real);
	}

	SECTION("tail-array")
	{
		std::array<u32, 8> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::array<u32, 5> real{40, 50, 60, 70, 80};

		auto first = tail<5>(input);
		CHECK(first.size() == real.size());
		CHECK(first == real);
	}


	SECTION("last")
	{
		std::vector<u32> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::vector<u32> real{60, 70, 80};

		auto lastof = last(input, 3);
		CHECK(lastof.size() == 3);
		CHECK(lastof == real);
	}

	SECTION("last array")
	{
		std::array<u32, 8> input{10, 20, 30, 40, 50, 60, 70, 80};
		std::array<u32, 3> real{60, 70, 80};


		auto first = last<3>(input);
		CHECK(first.size() == 3);
		CHECK(first == real);
	}


	SECTION("transpose vector")
	{
		std::vector<std::vector<int>> input      = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
		auto                          transposed = transpose(input);
		CHECK(transposed.size() == 3);
		CHECK(transposed[0] == std::vector<int>{1, 4, 7});
		CHECK(transposed[1] == std::vector<int>{2, 5, 8});
		CHECK(transposed[2] == std::vector<int>{3, 6, 9});

		const std::vector<std::vector<int>> non_square{{1, 2, 3}, {4, 5, 6}};
		const std::vector<std::vector<int>> non_square_expected{{1, 4}, {2, 5}, {3, 6}};
		CHECK(transpose(non_square) == non_square_expected);

		const std::array<std::array<int, 2>, 3> array_matrix{{{1, 2}, {3, 4}, {5, 6}}};
		const std::vector<std::vector<int>>     array_expected{{1, 3, 5}, {2, 4, 6}};
		CHECK(transpose(array_matrix) == array_expected);

		const std::vector<std::vector<int>> ragged{{1, 2, 3}, {4, 5}};
		const std::vector<std::vector<int>> padded_expected{{1, 4}, {2, 5}, {3, -1}};
		CHECK(transpose(ragged, -1) == padded_expected);
		CHECK(rotate_cw(ragged, -1) == std::vector<std::vector<int>>{{4, 1}, {5, 2}, {-1, 3}});
		CHECK(rotate_ccw(ragged, -1) == std::vector<std::vector<int>>{{3, -1}, {2, 5}, {1, 4}});
	}


	SECTION("strip-range")
	{
		std::string input("+ABC123DEF-");

		input = strip(input, 'A', 'Z');
		CHECK(input == "+123-");
	}

	SECTION("strip default")
	{
		std::string input("+ABC\n 123 DEF-");
		input = strip(input);
		CHECK(input == "+ABC123DEF-");
	}

	SECTION("strip")
	{
		std::string input("+ABC123DEF-");

		input = strip(input, "123+-BDF");
		CHECK(input == "ACE");


		input = "+ABC123DEF-\0";
		input = strip(input, '\0');
		CHECK(input == "+ABC123DEF-");
	}

	SECTION("strip-option")
	{
		std::string input("+ABC x 123 y DEF-");

		using enum string::option;
		input = strip(input, w | u | d);
		CHECK(input == "+xy-");

		CHECK("123" == strip("123abcABC\t#", a | w | s));
	}

	SECTION("count")
	{
		CHECK(5 == count("hello world"sv, "lo"));
		CHECK(0 == count("hello"sv, "xyz"));
		CHECK(4 == count("aabbcc aa"sv, "a"));
	}


	SECTION("count_exact")
	{
		CHECK(1 == count_exact("hello world"sv, "lo"));
		CHECK(0 == count_exact("hello"sv, "xyz"));
		CHECK(2 == count_exact("aabbcc aa"sv, "aa"));
		CHECK(0 == count_exact("hello"sv, ""));
	}

	SECTION("strip-single-char")
	{
		std::string input("hello world");

		input = strip(input, 'l');
		CHECK(input == "heo word");
	}

	SECTION("histogram")
	{
		auto hist = histogram("banana");
		CHECK(hist.size() == 3);
		CHECK(hist.at('b') == 1);
		CHECK(hist.at('a') == 3);
		CHECK(hist.at('n') == 2);

		hist = histogram("monkey");
		CHECK(hist.size() == 6);
		CHECK(hist.at('m') == 1);
		CHECK(hist.at('o') == 1);
		CHECK(hist.at('n') == 1);
		CHECK(hist.at('k') == 1);
		CHECK(hist.at('e') == 1);
		CHECK(hist.at('y') == 1);
	}

	SECTION("include only")
	{
		using enum string::option;

		CHECK("123" == include_only("ABC123DEF", d));
		CHECK("abc" == include_only("abc123ABC!@#", l));
		CHECK("ABC" == include_only("abc123ABC!@#", u));
		CHECK("abcABC" == include_only("abc123ABC!@#", a));
		CHECK("abc123ABC" == include_only("abc123ABC!@#", an));
		CHECK(" \t" == include_only("abc \t123", w));
		CHECK("!@#" == include_only("abc123ABC!@#", s));
		CHECK("abc123ABC" == include_only("abc123ABC!@#", alphanum));
		CHECK("abc123ABC!@# \t" == include_only("abc123ABC!@# \t", all));
		CHECK("abc_def" == include_only("abc_def123", l, "_"));
	}

	SECTION("exclude only")
	{
		using enum string::option;

		CHECK("ABCDEF" == exclude_only("ABC123DEF", d));
		CHECK("123" == exclude_only("abc123ABC!@#", l | u | s));
		CHECK("abc123" == exclude_only("abc123ABC!@#", u | s));
		CHECK("123" == exclude_only("abc_def123", a, "_"));
	}

	SECTION("split_to_vector")
	{
		auto split_values = split<i32>("10,20", ",");
		CHECK(split_values == std::vector<i32>{10, 20});

		auto ints_v = split_to_vector<i32>("1 2 3 4 5");
		CHECK(ints_v.size() == 5);
		CHECK(ints_v[0] == 1);
		CHECK(ints_v[4] == 5);

		auto strs = split_to_vector<std::string>("a,b,c", ",");
		CHECK(strs.size() == 3);
		CHECK(strs[0] == "a");
		CHECK(strs[1] == "b");
		CHECK(strs[2] == "c");
	}

	SECTION("split_to_vector/sized")
	{
		auto v = split_to_vector<i32, 3>("10 20 30 40 50");
		CHECK(v.size() == 3);
		CHECK(v[0] == 10);
		CHECK(v[1] == 20);
		CHECK(v[2] == 30);
	}

	SECTION("slice")
	{
		std::vector<int> v = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
		std::span<int>   sp(v);

		auto f1 = slice<3>(sp);
		CHECK(f1.size() == 3);
		CHECK(f1[0] == 0);
		CHECK(f1[1] == 1);
		CHECK(f1[2] == 2);

		auto f2 = slice<3, 2>(sp);
		CHECK(f2.size() == 3);
		CHECK(f2[0] == 2);
		CHECK(f2[1] == 3);
		CHECK(f2[2] == 4);

		std::array<int, 5> a{10, 11, 12, 13, 14};
		auto               f5 = slice<2>(a);
		CHECK(f5[0] == 10);
		CHECK(f5[1] == 11);

		auto f6 = slice<2, 2>(a);
		CHECK(f6[0] == 12);
		CHECK(f6[1] == 13);
	}

	SECTION("slice_copy")
	{
		std::vector<int> v = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
		std::span<int>   sp(v);

		auto a1 = slice_copy<3>(sp);
		CHECK(a1 == std::array<int, 3>{0, 1, 2});

		auto a2 = slice_copy<3, 2>(sp);
		CHECK(a2 == std::array<int, 3>{2, 3, 4});

		std::array<int, 5> a{10, 11, 12, 13, 14};
		auto               a5 = slice_copy<2>(a);
		CHECK(a5 == std::array<int, 2>{10, 11});

		auto a6 = slice_copy<2, 2>(a);
		CHECK(a6 == std::array<int, 2>{12, 13});
	}


	SECTION("try_to_string")
	{
		auto a = try_to_string(0xFFFF, 16);
		CHECK(a.has_value() == true);
		CHECK("ffff" == *a);

		a = try_to_string(0xFFFF);
		CHECK(a.has_value() == true);
		CHECK("65535" == *a);

		a = try_to_string(-256, 16);
		CHECK(a.has_value() == true);
		CHECK("-100" == *a);
	}

	SECTION("sum / product")
	{
		std::vector<i32> v{1, 2, 3, 4, 5};
		CHECK(sum(v) == 15);
		CHECK(sum(v, [](i32 value) { return value * 2; }) == 30);
		CHECK(product(v) == 120);
		CHECK(subtract<i32>(v) == -13);

		std::vector<std::string> vs{"1", "2", "3", "4", "5"};
		CHECK(sum(vs) == "12345"sv);
		CHECK(sum<i64>(vs) == 15);
		CHECK(sum<f64>(vs) == 15.0);
		CHECK(subtract<f64>(vs) == -13.0);
		CHECK(product<f64>(vs) == 120.0);

		std::vector<std::pair<std::string, i32>> vpair{{"a", 1}, {"b", 2}, {"c", 3}};
		CHECK(sum(vpair, [](const auto& p) { return p.second; }) == 6);
		CHECK(subtract(vpair, [](const auto& p) { return p.second; }) == -6);
		CHECK(product(vpair, [](const auto& p) { return p.second; }) == 6);
		CHECK(subtract<f64>(vpair, [](const auto& p) { return p.second; }) == -4.0);
		CHECK(product<f64>(vpair, [](const auto& p) { return p.second; }) == 6.0);


		std::vector<std::optional<i64>> vopt{1, 2, 3, std::nullopt, 4, 5};
		CHECK(sum<i64>(vopt) == 15);
		CHECK(product<i64>(vopt) == 120);
		CHECK(subtract<i64>(vopt) == -13);


		CHECK(sum(vopt) == 15);
		CHECK(product(vopt) == 120);
		CHECK(subtract(vopt) == -13);
	}

	SECTION("group_by")
	{

		// group by value
		{
			std::vector<u64> vs{1, 2, 3, 4, 0xFF, 6, 7, 8, 9, 10, 0xFF, 12, 13, 14};

			std::vector<std::vector<u64>> groups;

			for (const auto& group : vs | group_by(0xFF))
				groups.push_back(group | std::ranges::to<std::vector<u64>>());

			CHECK(groups.size() == 3);
			CHECK(groups[0].size() == 4);
			CHECK(sum<i64>(groups[0]) == 1 + 2 + 3 + 4);

			CHECK(groups[1].size() == 5);
			CHECK(sum<i64>(groups[1]) == 6 + 7 + 8 + 9 + 10);

			CHECK(groups[2].size() == 3);
			CHECK(sum<i64>(groups[2]) == 12 + 13 + 14);
		}

		// group by predicate
		{
			std::vector<std::string> vs{"100", "200", "5", "400", "y", "500", "5", "700", "300"};

			std::vector<std::vector<std::string>> groups;

			for (const auto& group : vs | group_by([](const std::string& s) { return s == "y"; }))
			{
				groups.push_back(group | std::ranges::to<std::vector<std::string>>());
			}

			CHECK(groups.size() == 2);
			CHECK(groups[0].size() == 4);
			CHECK(sum<i64>(groups[0]) == 705);

			CHECK(groups[1].size() == 4);
			CHECK(sum<i64>(groups[1]) == 1505);
		}

		// group by empty string
		{
			std::vector<std::string> vs{"100", "200", "", "400", "", "500", "", "700", "300"};

			std::vector<u64> expected{300, 400, 500, 1000};
			auto             groups = vs | group_by_empty | std::ranges::to<std::vector>();

			CHECK(groups.size() == expected.size());
			for (size_t i = 0; i < groups.size(); ++i)
			{
				CHECK(sum<u64>(groups[i]) == expected[i]);
			}
		}

		// group by empty optional
		{
			std::vector<std::optional<u64>> vs{100, 200, std::nullopt, 400, std::nullopt, 500, std::nullopt, 700, 300};
			std::vector<u64>                expected{300, 400, 500, 1000};
			auto                            groups = vs | group_by_empty | std::ranges::to<std::vector>();
			CHECK(groups.size() == expected.size());
			for (size_t i = 0; i < groups.size(); ++i)
			{
				CHECK(sum<u64>(groups[i]) == expected[i]);
			}
		}
	}

	SECTION("group_by_trailing")
	{
		std::vector<std::string>              vs{"100", "200", "x", "400", "500", "x", "5", "15", "x"};
		std::vector<std::vector<std::string>> groups;

		for (const auto& group : vs | group_by_trailing([](const std::string& s) { return s == "x"; }))
			groups.push_back(group | std::ranges::to<std::vector<std::string>>());

		CHECK(groups.size() == 3);

		CHECK(groups[0].size() == 3);
		CHECK(groups[0][0] == "100");
		CHECK(groups[0][1] == "200");
		CHECK(groups[0][2] == "x");
		CHECK(sum<i64>(groups[0]) == 300);

		CHECK(groups[1].size() == 3);
		CHECK(sum<i64>(groups[1]) == 900);
		CHECK(product<i64>(groups[1]) == 200'000);


		CHECK(groups[2].size() == 3);
		CHECK(sum<i64>(groups[2]) == 20);
	}

	SECTION("group_by_leading")
	{
		std::vector<std::string>              vs{"x", "100", "200", "x", "400", "500", "x", "5", "15"};
		std::vector<std::vector<std::string>> groups;

		for (const auto& group : vs | group_by_leading([](const std::string& s) { return s == "x"; }))
			groups.push_back(group | std::ranges::to<std::vector<std::string>>());

		CHECK(groups.size() == 3);
		CHECK(groups[0].size() == 3);
		CHECK(groups[0][0] == "x");
		CHECK(groups[0][1] == "100");
		CHECK(groups[0][2] == "200");
		CHECK(sum<i64>(groups[0]) == 300);

		CHECK(groups[1].size() == 3);
		CHECK(groups[1][0] == "x");
		CHECK(groups[1][1] == "400");
		CHECK(groups[1][2] == "500");
		CHECK(sum<i64>(groups[1]) == 900);
		CHECK(product<i64>(groups[1]) == 200'000);

		CHECK(groups[2].size() == 3);
		CHECK(sum<i64>(groups[2]) == 20);
	}
	SECTION("load_as/load_as_be")
	{
		const std::array<u8, 8> buf{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};

		// u8
		CHECK(load_as<u8>(buf, 0) == 0x01_u8);
		CHECK(load_as<u8>(buf, 7) == 0x08_u8);

		// u16
		CHECK(load_as<u16>(buf, 0) == 0x0201_u16);
		CHECK(load_as<u16>(buf, 2) == 0x0403_u16);

		// u32
		CHECK(load_as<u32>(buf, 0) == 0x0403'0201_u32);
		CHECK(load_as<u32>(buf, 4) == 0x0807'0605_u32);

		// u64
		CHECK(load_as<u64>(buf, 0) == 0x0807'0605'0403'0201_u64);

		// out of bounds
		CHECK(not load_as<u16>(buf, 7).has_value());
		CHECK(not load_as<u32>(buf, 6).has_value());
		CHECK(not load_as<u64>(buf, 1).has_value());

		// load_as_be: reads LE then byteswaps to get BE interpretation
		CHECK(load_as_be<u16>(buf, 0) == 0x0102_u16);
		CHECK(load_as_be<u32>(buf, 0) == 0x0102'0304_u32);
		CHECK(load_as_be<u64>(buf, 0) == 0x0102'0304'0506'0708_u64);

		// load_as_be out of bounds
		CHECK(not load_as_be<u32>(buf, 6).has_value());
	}

	SECTION("load_as(From)")
	{
		const std::array<u8, 8> buf{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};

		// from std::array (container branch)
		CHECK(load_as<u8>(buf) == 0x01_u8);
		CHECK(load_as<u16>(buf) == 0x0201_u16);
		CHECK(load_as<u32>(buf) == 0x0403'0201_u32);
		CHECK(load_as<u64>(buf) == 0x0807'0605'0403'0201_u64);

		// from std::span (container branch)
		std::span<const u8> sp{buf};
		CHECK(load_as<u16>(sp) == 0x0201_u16);
		CHECK(load_as<u32>(sp) == 0x0403'0201_u32);
		CHECK(load_as<u64>(sp) == 0x0807'0605'0403'0201_u64);

		// from raw pointer (pointer branch)
		CHECK(load_as<u16>(buf.data()) == 0x0201_u16);
		CHECK(load_as<u32>(buf.data()) == 0x0403'0201_u32);
		CHECK(load_as<u64>(buf.data()) == 0x0807'0605'0403'0201_u64);
	}


	SECTION("concat/integer")
	{
		CHECK(1080 == concat(10, 80));

		CHECK(1234 == concat(1, 2, 3, 4));

		auto pairs = concat<2>(ints<4>("w: 1, x: 2, y: 3 z: 4"));
		CHECK(pairs == std::array<i64, 2>{12, 34});
		CHECK(concat<2>(pairs) == 1234);

		CHECK(123'456 == concat<6>(ints<6>("1,2,3,4,5,6")));
	}

	SECTION("nth_digit")
	{
		CHECK(5 == nth_digit(12345, 1));
		CHECK(4 == nth_digit(12345, 2));
		CHECK(3 == nth_digit(12345, 3));
		CHECK(2 == nth_digit(12345, 4));
		CHECK(1 == nth_digit(12345, 5));
	}

	SECTION("count digits")
	{
		CHECK(1 == count_digits(0));

		CHECK(2 == count_digits(10));
		CHECK(20 == count_digits(0xFFFF'FFFF'FFFF'FFFF));

		CHECK(4 == count_digits(-2024));
	}

	SECTION("even/odd")
	{
		CHECK(is_even(0) != is_odd(0));

		CHECK(is_odd(1) == true);
		CHECK(is_odd(2) == false);

		CHECK(is_even(1) == false);
		CHECK(is_even(2) == true);


		CHECK(is_odd(-2) == false);
		CHECK(is_even(-2) == true);

		CHECK(true == (5 | is_odd));
		CHECK(true == (4 | is_even));
	}

	SECTION("split digit")
	{
		CHECK(split_digit(1080) == std::make_pair(10, 80));
		CHECK(split_digit(-1080) == std::make_pair(-10, 80));

		CHECK(split_digit(12) == std::make_pair(1, 2));
		CHECK(split_digit(-12) == std::make_pair(-1, 2));


		CHECK(split_digit(2048) == std::pair<u64, u64>{20, 48});

		CHECK(split_digit(123'456_u64) == std::make_pair(123, 456));
		CHECK(split_digit(123'456_i64) == std::make_pair(123, 456));

		CHECK(split_digit(9'876'543) == std::make_pair(9876, 543));
	}

	SECTION("concat/vector")
	{
		auto v1 = make_vector(1, 2);
		auto v2 = make_vector(3, 4);
		auto v3 = make_vector(5, 6);
		auto v4 = concat(v1, v2, v3);

		CHECK(v4.size() == 6);
		CHECK(v4 == make_vector(1, 2, 3, 4, 5, 6));
	}

	SECTION("concat/array")
	{
		auto v1 = make_array(1, 2);
		auto v2 = make_array(3, 4);
		auto v3 = make_array(5, 6);
		auto v4 = concat(v1, v2, v3);

		CHECK(v4.size() == 6);
		CHECK(v4 == make_array(1, 2, 3, 4, 5, 6));
	}


	SECTION("permutations/dynamic")
	{
		{
			const auto dyna = permutations_collect("ABC"sv, 2);

			CHECK(dyna.size() == 6);
			CHECK(dyna[0] == "AB"s);
			CHECK(dyna[1] == "AC"s);
			CHECK(dyna[2] == "BA"s);
			CHECK(dyna[3] == "BC"s);
			CHECK(dyna[4] == "CA"s);
			CHECK(dyna[5] == "CB"s);

			std::vector<std::string> generated;
			for (const auto& permutation : permutations("ABC"sv, 2))
				generated.push_back(permutation);
			CHECK(generated == dyna);
		}
		{
			const auto dyna = permutations_collect("ABCD"sv, 3);
			CHECK(dyna.size() == 24);
		}

		{
			const auto dyna = permutations_collect("ABCDA"sv, 3);
			CHECK(dyna.size() == 60);
		}

		{
			const std::array<std::string, 3> names{"Alice", "Bob", "Eve"};
			const auto                       dyna = permutations_collect(names, 2);
			CHECK(dyna.size() == 6);
			CHECK(dyna[0] == make_vector("Alice"s, "Bob"s));
			CHECK(dyna[1] == make_vector("Alice"s, "Eve"s));
			CHECK(dyna[2] == make_vector("Bob"s, "Alice"s));
			CHECK(dyna[3] == make_vector("Bob"s, "Eve"s));
			CHECK(dyna[4] == make_vector("Eve"s, "Alice"s));
			CHECK(dyna[5] == make_vector("Eve"s, "Bob"s));

			std::vector<std::vector<std::string>> generated;
			for (const auto& permutation : permutations(names, 2))
				generated.push_back(permutation);
			CHECK(generated == dyna);

			generated.clear();
			for (const auto& permutation : permutations(std::span<const std::string>{names}, 2))
				generated.push_back(permutation);
			CHECK(generated == dyna);
		}
	}


	SECTION("unique_permutations/dynamic")
	{
		{
			const auto dyna = unique_permutations("AAB"sv, 3);

			CHECK(dyna.size() == 3);
			CHECK(dyna[0] == "AAB"s);
			CHECK(dyna[1] == "ABA"s);
			CHECK(dyna[2] == "BAA"s);
		}

		{
			const auto dyna = unique_permutations("ABCDA"sv, 3);
			CHECK(dyna.size() == 33);
		}

		{
			const std::array<std::string, 3> names{"A", "A", "B"};
			const auto                       dyna = unique_permutations(names, 3);
			CHECK(dyna.size() == 3);
			CHECK(dyna[0] == make_vector("A"s, "A"s, "B"s));
			CHECK(dyna[1] == make_vector("A"s, "B"s, "A"s));
			CHECK(dyna[2] == make_vector("B"s, "A"s, "A"s));
		}

		{
			const std::array<std::string, 3> names{"Alice", "Bob", "Eve"};
			const auto                       dyna = unique_permutations(names, 3);
			CHECK(dyna.size() == 6);
			CHECK(dyna[0] == make_vector("Alice"s, "Bob"s, "Eve"s));
			CHECK(dyna[1] == make_vector("Alice"s, "Eve"s, "Bob"s));
			CHECK(dyna[2] == make_vector("Bob"s, "Alice"s, "Eve"s));
			CHECK(dyna[3] == make_vector("Bob"s, "Eve"s, "Alice"s));
			CHECK(dyna[4] == make_vector("Eve"s, "Alice"s, "Bob"s));
			CHECK(dyna[5] == make_vector("Eve"s, "Bob"s, "Alice"s));
		}
	}

	SECTION("combinations_collect/dynamic")
	{
		{
			const auto dyna = combinations_collect("ABCD"sv, 2);
			CHECK(dyna.size() == 6);
		}
		{
			const std::array<std::string, 3> names{"Alice", "Bob", "Eve"};
			const auto                       dyna = combinations_collect(names, 3);
			CHECK(dyna.size() == 1);
		}

		{
			const std::array<std::string, 4> names{"Alice", "Bob", "Eve", "David"};
			const auto                       dyna = combinations_collect(names, 3);

			CHECK(dyna.size() == 4);
			CHECK(dyna[0] == make_vector("Alice"s, "Bob"s, "David"s));
			CHECK(dyna[1] == make_vector("Alice"s, "Bob"s, "Eve"s));
			CHECK(dyna[2] == make_vector("Alice"s, "David"s, "Eve"s));
			CHECK(dyna[3] == make_vector("Bob"s, "David"s, "Eve"s));
		}
	}

	SECTION("combinations/generator")
	{
		std::vector<std::string> results;
		for (const auto& combination : combinations("DCBA"sv, 2))
			results.push_back(combination);

		CHECK(results.size() == 6);
		CHECK(results[0] == "AB");
		CHECK(results[1] == "AC");
		CHECK(results[2] == "AD");
		CHECK(results[3] == "BC");
		CHECK(results[4] == "BD");
		CHECK(results[5] == "CD");

		const std::array<int, 3> numbers{3, 1, 2};
		std::vector<std::vector<int>> number_results;
		for (const auto& combination : combinations(numbers, 2))
			number_results.push_back(combination);

		CHECK(number_results.size() == 3);
		CHECK((number_results[0] == std::vector{1, 2}));
		CHECK((number_results[1] == std::vector{1, 3}));
		CHECK((number_results[2] == std::vector{2, 3}));
	}

	SECTION("cartesian_product/generator")
	{
		const std::array<int, 3> values{1, 2, 3};
		const std::span<const int> input{values};
		const std::vector<std::array<int, 1>> expected_single{{1}, {2}, {3}};
		std::vector<std::array<int, 1>> generated_single;
		for (const auto& product : cartesian_product<1>(input))
			generated_single.push_back(product);
		CHECK(generated_single == expected_single);
		CHECK(cartesian_product_collect<1>(input) == expected_single);

		const std::vector<std::array<int, 2>> expected_pairs{
			{1, 1}, {1, 2}, {1, 3}, {2, 1}, {2, 2}, {2, 3}, {3, 1}, {3, 2}, {3, 3}};
		std::vector<std::array<int, 2>> generated_pairs;
		for (const auto& product : cartesian_product<2>(input))
			generated_pairs.push_back(product);
		CHECK(generated_pairs == expected_pairs);
		CHECK(cartesian_product_collect<2>(input) == expected_pairs);

		const std::vector<std::array<int, 3>> expected{
			{1, 1, 1}, {1, 1, 2}, {1, 1, 3}, {1, 2, 1}, {1, 2, 2}, {1, 2, 3}, {1, 3, 1}, {1, 3, 2}, {1, 3, 3},
			{2, 1, 1}, {2, 1, 2}, {2, 1, 3}, {2, 2, 1}, {2, 2, 2}, {2, 2, 3}, {2, 3, 1}, {2, 3, 2}, {2, 3, 3},
			{3, 1, 1}, {3, 1, 2}, {3, 1, 3}, {3, 2, 1}, {3, 2, 2}, {3, 2, 3}, {3, 3, 1}, {3, 3, 2}, {3, 3, 3}};

		std::vector<std::array<int, 3>> generated;
		for (const auto& product : cartesian_product<3>(input))
			generated.push_back(product);

		CHECK(generated == expected);
		CHECK(cartesian_product_collect<3>(input) == expected);

		const std::vector<std::array<int, 0>> expected_zero{std::array<int, 0>{}};
		CHECK(cartesian_product_collect<0>(input) == expected_zero);

		const std::span<const int> empty_input;
		CHECK(cartesian_product_collect<2>(empty_input).empty());
		CHECK(cartesian_product_collect<0>(empty_input) == expected_zero);

		std::vector<std::vector<int>> dynamic_pairs;
		for (const auto& product : cartesian_product(input, 2))
			dynamic_pairs.push_back(product);
		const std::vector<std::vector<int>> expected_dynamic_pairs{
			{1, 1}, {1, 2}, {1, 3}, {2, 1}, {2, 2}, {2, 3}, {3, 1}, {3, 2}, {3, 3}};
		CHECK(dynamic_pairs == expected_dynamic_pairs);
		CHECK(cartesian_product_collect(input, 2) == dynamic_pairs);
		const std::vector<std::vector<int>> expected_empty_product{{}};
		CHECK(cartesian_product_collect(input, 0) == expected_empty_product);
	}

	SECTION("5 elements on combinations/permutations/unique_permutations")
	{
		const std::array<std::string, 5> names{"Alice", "Bob", "Eve", "David", "Carl"};

		u32 count = 1;
		CHECK(permutations_collect(names, count).size() == 5);
		CHECK(unique_permutations(names, count).size() == 5);
		CHECK(combinations_collect(names, count).size() == 5);

		count = 2;
		CHECK(permutations_collect(names, count).size() == 20);
		CHECK(unique_permutations(names, count).size() == 20);
		CHECK(combinations_collect(names, count).size() == 10);

		count = 3;
		CHECK(permutations_collect(names, count).size() == 60);
		CHECK(unique_permutations(names, count).size() == 60);
		CHECK(combinations_collect(names, count).size() == 10);

		count = 4;
		CHECK(permutations_collect(names, count).size() == 120);
		CHECK(unique_permutations(names, count).size() == 120);
		CHECK(combinations_collect(names, count).size() == 5);

		count = 5;
		CHECK(permutations_collect(names, count).size() == 120);
		CHECK(unique_permutations(names, count).size() == 120);
		CHECK(combinations_collect(names, count).size() == 1);
	}


	SECTION("4 elements on combinations/permutations/unique_permutations")
	{
		const std::array<std::string, 4> names{"Alice", "Bob", "Alice", "Eve"};

		u32 count = 1;
		CHECK(permutations_collect(names, count).size() == 4);
		CHECK(unique_permutations(names, count).size() == 3);
		CHECK(combinations_collect(names, count).size() == 4);

		count = 2;
		CHECK(permutations_collect(names, count).size() == 12);
		CHECK(unique_permutations(names, count).size() == 7);
		CHECK(combinations_collect(names, count).size() == 6);

		count = 3;
		CHECK(permutations_collect(names, count).size() == 24);
		CHECK(unique_permutations(names, count).size() == 12);
		CHECK(combinations_collect(names, count).size() == 4);

		count = 4;
		CHECK(permutations_collect(names, count).size() == 24);
		CHECK(unique_permutations(names, count).size() == 12);
		CHECK(combinations_collect(names, count).size() == 1);

		count = 5;
		CHECK(permutations_collect(names, count).size() == 0);
		CHECK(unique_permutations(names, count).size() == 0);
		CHECK(combinations_collect(names, count).size() == 0);
	}


	SECTION("try_to_number")
	{
		std::string input("123456");

		auto a = try_to_number(input);

		CHECK(a.has_value() == true);
		CHECK(*a == 123'456);

		input  = "123.456";
		auto b = try_to_number<f32>(input);
		CHECK(b.has_value() == true);
		CHECK(*b == 123.456f);

		input  = "-123.456";
		auto c = try_to_number<f32>(input);
		CHECK(c.has_value() == true);
		CHECK(*c == -123.456f);

		input   = "456.654";
		auto c2 = try_to_number<f64>(input);
		CHECK(c2.has_value() == true);
		CHECK(*c2 == 456.654);

		input  = "+128";
		auto d = try_to_number<u8>(input);
		CHECK(d.has_value() == true);
		CHECK(*d == 128);

		input  = "#29A";
		auto e = try_to_number<i16>(input);
		CHECK(e.has_value() == true);
		CHECK(*e == 666);


		input  = "hello";
		auto f = try_to_number<i16>(input);
		CHECK(f.has_value() == false);
	}

	SECTION("to_number")
	{
		CHECK(123 == to_number("123"));
		CHECK(false == try_to_number("xyz").has_value());
	}

	SECTION("variadic math helpers")
	{
		i32 a = 0, b = -5, c = 10, d = 2;

		CHECK(-5 == vmin(a, b, c, d));
		CHECK(10 == vmax(a, b, c, d));
		CHECK(7 == sum(a, b, c, d));
		CHECK(-17 == subtract(b, c, d));
		CHECK(-100 == product(b, c, d));
	}

	SECTION("as")
	{
		//
		CHECK("ffff"sv == as<std::string>(0xFFFF, 16));
		CHECK(0xFFFF == as<u32>("0xFFFF", 16));
	}

	SECTION("prettytime")
	{

		CHECK("2min 8s 678ms"sv == pretty_time(std::chrono::duration<f64>(std::chrono::seconds{123} + 5678ms)));

		CHECK("1d 23min 16s 213ms 741us"sv
			  == pretty_time(std::chrono::duration(std::chrono::days{1} + 23min + 16s + 213ms + 741us)));
	}

	SECTION("human_readable_bytes")
	{
		CHECK("0 bytes"sv == human_readable_bytes(0));
		CHECK("1 MiB"sv == human_readable_bytes(1_MiB));
		CHECK("1.02 MiB"sv == human_readable_bytes(1_MiB + 20_KiB));
		CHECK("3.14 GiB"sv == human_readable_bytes(3_GiB + 140_MiB + 100_KiB));
	}

	SECTION("pretty_bytes")
	{
		CHECK("128 bytes"sv == pretty_bytes(128));
		CHECK("1 KiB, 1 byte"sv == pretty_bytes(1024 + 1));


		CHECK("1 MiB, 256 KiB, 128 bytes"sv == pretty_bytes(1_MiB + 256_KiB + 128));
	}

	SECTION("delta encode/decode")
	{
		std::vector<u8> data{0x01, 0x02, 0x02, 0x02, 0x03, 0x00, 0x01, 0x01};

		delta_encode(data);

		CHECK(data[0] == 0x01);
		CHECK(data[1] == 0x01);
		CHECK(data[2] == 0x00);
		CHECK(data[3] == 0x00);
		CHECK(data[4] == 0x01);
		CHECK(data[5] == 0xFD);
		CHECK(data[6] == 0x01);
		CHECK(data[7] == 0x00);

		delta_decode(data);

		CHECK(data[0] == 0x01);
		CHECK(data[1] == 0x02);
		CHECK(data[2] == 0x02);
		CHECK(data[3] == 0x02);
		CHECK(data[4] == 0x03);
		CHECK(data[5] == 0x00);
		CHECK(data[6] == 0x01);
		CHECK(data[7] == 0x01);
	}

	SECTION("unique")
	{
		{
			std::array<u32, 9> data{1, 2, 2, 3, 3, 3, 4, 5, 5};
			auto               res = unique(data);
			CHECK(res.size() == 5);
			CHECK(res[0] == 1);
			CHECK(res[1] == 2);
			CHECK(res[2] == 3);
			CHECK(res[3] == 4);
			CHECK(res[4] == 5);
		}

		{
			std::array<u32, 9> data{5, 5, 4, 3, 3, 3, 2, 2, 1};
			auto               res = unique(data);
			CHECK(res.size() == 5);
			CHECK(res[0] == 5);
			CHECK(res[1] == 4);
			CHECK(res[2] == 3);
			CHECK(res[3] == 2);
			CHECK(res[4] == 1);
		}

		{
			std::vector<u32> data{1, 2, 2, 3, 3, 3, 4, 5, 5};
			auto             res = unique(data);
			CHECK(res.size() == 5);
			CHECK(res[0] == 1);
			CHECK(res[1] == 2);
			CHECK(res[2] == 3);
			CHECK(res[3] == 4);
			CHECK(res[4] == 5);
		}


		{
			std::vector<std::string> data{"hello", "world", "hello", "dog", "cat", "dog"};
			auto                     res = unique(data);
			CHECK(res.size() == 4);
			CHECK(res[0] == "hello");
			CHECK(res[1] == "world");
			CHECK(res[2] == "dog");
			CHECK(res[3] == "cat");
		}

		{
			std::string input("122333455");
			auto        res = unique(input);
			CHECK(res == "12345"s);
		}

		{
			std::string input("554333221");
			auto        res = unique(input);
			CHECK(res == "54321"s);
		}
		{
			std::string input("554333221");
			auto        res = unique<i32>(input);
			CHECK(res == 5);
		}
	}

	SECTION("match")
	{
		std::string input("turn left and rotate 180");
		std::string expr("tur? left and rot?te *");

		CHECK(match(expr, input) == true);
	}

	SECTION("simple-pattern-match")
	{


		{
			std::string input("R128");
			auto        s = split_exact(input, 1);

			int x = 0;
		}


		{

			std::string input("abaa 123");
			std::string expr("aba* ?");

			auto result = string::simple_pattern_match(expr, input);
			CHECK(result.size() == 1);
			CHECK(result[0] == "123");
		}

		{
			std::string input("turn off 123,456 through 789,012 XXX");
			std::string expr("turn off ?,? through ?,?");

			auto result = string::simple_pattern_match(expr, input);

			CHECK(result.size() == 4);
			CHECK(result[0] == "123");
			CHECK(result[1] == "456");
			CHECK(result[2] == "789");
			CHECK(result[3] == "012");
		}
		{
			std::string input("turn off 123,456 through 789,012 XXX");
			std::string expr("turn on ?,? through ?,?");

			auto result = string::simple_pattern_match(expr, input);

			CHECK(result.empty());
		}

		{
			std::string input("turn off 123,456 through 789,012 XXX");
			std::string expr("turn * ?,? through ?,?");

			auto result = string::simple_pattern_match(expr, input);

			CHECK(result.size() == 4);
			CHECK(result[0] == "123");
			CHECK(result[1] == "456");
			CHECK(result[2] == "789");
			CHECK(result[3] == "012");

			auto [x1, y1, x2, y2] = string::simple_pattern_match<i32, i32, i32, i32>(expr, input);
			CHECK(x1 == 123);
			CHECK(y1 == 456);
			CHECK(x2 == 789);
			CHECK(y2 == 12);
		}

		{
			const auto result = string::simple_pattern_match("*aba ?", "aaba 42");
			REQUIRE(result.size() == 1);
			CHECK(result[0] == "42");
		}

		{
			std::string input("turn off 123,456 through 789,012");
			std::string expr("turn off ?,? through ?,?");

			auto result = string::simple_pattern_match(expr, input);

			CHECK(result.size() == 4);
			CHECK(result[0] == "123");
			CHECK(result[1] == "456");
			CHECK(result[2] == "789");
			CHECK(result[3] == "012");
		}

		{
			std::string input("turn off 123 with String XXX");
			std::string expr("turn off ? with ?");

			auto [what, with] = string::simple_pattern_match<i32, std::string>(expr, input);

			CHECK(what == 123);
			CHECK(with == "String"s);
		}

		{
			std::string input("turn off 123 with String");
			std::string expr("turn off ? with ?");

			auto [what, with] = string::simple_pattern_match<i32, std::string>(expr, input);

			CHECK(what == 123);
			CHECK(with == "String"s);
		}
	}

	SECTION("rounding")
	{
		CHECK(round_up(123, 10) == 130);
		CHECK(round_down(123, 10) == 120);
		CHECK(round_to_nearest<1'000'000>(1'234'567u) == 1'000'000);
		CHECK(round_to_nearest<1'000'000>(1'500'000u) == 2'000'000);

		CHECK(round_to_nearest<10>(14) == 10);
		CHECK(round_to_nearest<10>(15) == 20);
		CHECK(round_to_nearest<10>(-14) == -10);
		CHECK(round_to_nearest<10>(-15) == -20);
	}

	SECTION("is_any_of")
	{
		CHECK(is_any_of(10, 10, 20, 30) == true);
		CHECK(is_any_of(10, 20, 30) == false);

		CHECK(is_any_of(10.0f, 10.0f, 20.0f, 30.0f) == true);

		CHECK(is_any_of("hello"sv, "hello"sv, "world"sv) == true);
		CHECK(is_any_of("world"sv, "hello"sv, "world"sv) == true);
		CHECK(is_any_of("wrong"sv, "hello"sv, "world"sv) == false);
	}

	SECTION("is_none_of")
	{
		CHECK(is_none_of(10, 20, 30) == true);
		CHECK(is_none_of(10, 10, 20, 30) == false);
		CHECK(is_none_of(10.0f, 20.0f, 30.0f) == true);
		CHECK(is_none_of(10.0f, 10.0f, 20.0f, 30.0f) == false);
		CHECK(is_none_of("wrong"sv, "hello"sv, "world"sv) == true);
		CHECK(is_none_of("hello"sv, "hello"sv, "world"sv) == false);
		CHECK(is_none_of("world"sv, "hello"sv, "world"sv) == false);
	}


	SECTION("as_byte_span")
	{
		struct Packet
		{
			u32  id;
			f32  value;
			u16  flags;
			bool alive;

			bool operator==(const Packet& p) const
			{
				return id == p.id and value == p.value and flags == p.flags and alive == p.alive;
			}
		};

		CHECK(std::is_trivially_copyable_v<Packet>);
		CHECK(sizeof(Packet) == 12);


		auto p  = Packet{.id = 1, .value = 2.0f, .flags = 3, .alive = true};
		auto p2 = Packet{.id = 2, .value = 2.0f, .flags = 3, .alive = true};

		CHECK(p != p2);

		auto view = as_byte_span(p);

		auto newp = from_byte_array<Packet>(view);

		CHECK(p == newp);
	}

	SECTION("as_byte_span_be")
	{
		struct Packet
		{
			u32  id;
			f32  value;
			u16  flags;
			bool alive;

			bool operator==(const Packet& p) const
			{
				return id == p.id and value == p.value and flags == p.flags and alive == p.alive;
			}
		};

		CHECK(std::is_trivially_copyable_v<Packet>);
		CHECK(sizeof(Packet) == 12);


		auto p  = Packet{.id = 1, .value = 2.0f, .flags = 3, .alive = true};
		auto p2 = Packet{.id = 2, .value = 2.0f, .flags = 3, .alive = true};

		CHECK(p != p2);

		auto view = as_byte_span_be(p);

		auto newp = from_be_byte_array<Packet>(view);

		CHECK(p == newp);
	}

	SECTION("to and from byte array")
	{
		// to_byte_array and from_byte_array should be inverses of each other
		const u32 original_u32 = 0xDEAD'BEEFu;
		auto      bytes_u32    = to_byte_array(original_u32);
		CHECK(bytes_u32.size() == sizeof(u32));
		CHECK(bytes_u32[0] == (std::byte)0xEF);
		CHECK(bytes_u32[1] == (std::byte)0xBE);
		CHECK(bytes_u32[2] == (std::byte)0xAD);
		CHECK(bytes_u32[3] == (std::byte)0xDE);
		CHECK(from_byte_array<u32>(bytes_u32) == original_u32);
		u32 reconstructed_u32 = from_byte_array<u32>(bytes_u32);
		CHECK(reconstructed_u32 == original_u32);

		const u64 original_u64 = 0x0102'0304'0506'0708ull;
		auto      bytes_u64    = to_byte_array(original_u64);
		CHECK(from_byte_array<u64>(bytes_u64) == original_u64);

		const float original_f = 3.14159f;
		auto        bytes_f    = to_byte_array(original_f);
		CHECK(from_byte_array<float>(bytes_f) == original_f);
	}
}
