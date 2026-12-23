export module deckard.random;


#ifndef _DEBUG
import deckard_build;
#endif

import std;
import deckard.timers;
import deckard.types;
import deckard.debug;
import deckard.as;
import deckard.assert;
import deckard.utils.hash;

namespace fs = std::filesystem;

namespace deckard::random
{

	constexpr u64 default_random_seed = utils::constant_seed; // hash.ixx


	export std::random_device random_device;

	export template<std::integral T = u32>
	T seed()
	{
		if constexpr (sizeof(T) <= 4)
			return static_cast<T>(random_device());
		else if constexpr (sizeof(T) == 8)
			return (static_cast<T>(random_device()) << 32) | random_device();
	}

	// pcg
	struct pcg32_random_t
	{
		u64 state;
		u64 inc;
	};

	u32 pcg32_random_r(pcg32_random_t& rng)
	{
		u64 oldstate   = rng.state;
		rng.state      = oldstate * 6'364'136'223'846'793'005ull + (rng.inc | 1);
		u32 xorshifted = static_cast<u32>(((oldstate >> 18u) ^ oldstate) >> 27u);
		u32 rot        = static_cast<u32>(oldstate >> 59u);
		return (xorshifted >> rot) | (xorshifted << ((32 - rot) & 31));
	}

#ifdef _DEBUG
	pcg32_random_t pcg_state = {0x853C'49E6'748F'EA9Bull, 0xDA3E'39CB'94B9'5BDBull};

#else

	pcg32_random_t pcg_state = {deckard_build::build::random_seed, deckard_build::build::version};
#endif

	namespace pcg
	{
		export f64 rand01() { return pcg32_random_r(pcg_state) / f64(1ull << 32); }

		export f32 rand01f() { return pcg32_random_r(pcg_state) / f32(1ull << 32); }

		export u32 rand32() { return pcg32_random_r(pcg_state); }

		export u64 rand64()
		{
			u64 high = as<u64>(pcg32_random_r(pcg_state));
			u64 low  = as<u64>(pcg32_random_r(pcg_state));
			return (high << 32) | low;
		}

	} // namespace pcg

	export [[nodiscard]] constexpr u64 splitmix(u64 x) noexcept
	{
		x += 0x9E37'79B9'7F4A'7C15ull;
		x = (x ^ (x >> 30)) * 0xBF58'476D'1CE4'E5B9ull;
		x = (x ^ (x >> 27)) * 0x94D0'49BB'1331'11EBull;
		return x ^ (x >> 31);
	}

	export class splitmix64
	{
	private:
#ifdef _DEBUG
		u64 state{0xDEAD'BEEF'1234'5678ull};
#else
		u64 state{deckard_build::build::random_seed};
#endif

		constexpr void seed_from(u64 seed)
		{
			state = seed;

			if (seed == 0)
			{
				state = std::chrono::high_resolution_clock::now().time_since_epoch().count();
				state ^= std::hash<std::thread::id>{}(std::this_thread::get_id());
			}

			for (int i = 0; i < 503; ++i)
				next();
		}

	public:
		constexpr splitmix64() { seed_from(0); }

		constexpr splitmix64(u64 seed) { seed_from(seed); }

		constexpr u64 next()
		{
			return splitmix(state);
		}

		using result_type = u64;

		static constexpr result_type min() { return std::numeric_limits<u64>::min(); }

		static constexpr result_type max() { return std::numeric_limits<u64>::max(); }

		result_type operator()() { return next(); }
	};

	export class xoroshiro256
	{
		// xoshiro256++ (Modified version)
		// Created by Andante (https://twitter.com/andanteyk)
		// https://prng.di.unimi.it/xoshiro256plusplus.c

	private:
		using statetype = std::array<u64, 4>;
		statetype state;

		void from_seed(u64 seed = 0)
		{
			splitmix64 sm64(seed);
			std::generate(state.begin(), state.end(), [&sm64] { return sm64.next(); });
		}

	public:
		xoroshiro256() { from_seed(random::seed<u64>()); }

		xoroshiro256(u64 seed) { from_seed(seed); }

		explicit xoroshiro256(std::seed_seq& s) { seed(s); }

		explicit xoroshiro256(const statetype& seed)
			: state(seed)
		{
		}

		void seed(u64 seed) { from_seed(seed); }

		void seed(std::seed_seq& s)
		{
			std::array<u32, 8> seeds{};
			s.generate(seeds.begin(), seeds.end());
			for (size_t i = 0; i < 4; ++i)
				state[i] = (static_cast<u64>(seeds[i * 2 + 1]) << 32) | seeds[i * 2];
		}

		void discard(u64 count)
		{
			while (count--)
				next();
		}

		u64 operator()() { return next(); }

		explicit operator u64() { return next(); }

		using result_type = u64;

		static constexpr result_type min() { return std::numeric_limits<u64>::min(); }

		static constexpr result_type max() { return std::numeric_limits<u64>::max(); }

		u64 next()
		{
			const u64 result = std::rotl(state[0] + state[3], 23) + state[0];

			const u64 t = state[1] << 3;

			state[3] ^= state[0];
			state[0] ^= state[1];
			state[1] ^= state[2];
			state[2] ^= state[3];

			state[2] ^= t;
			state[3] = std::rotl(state[2], 45);

			return result;
		}

		void jump()
		{
			static constexpr statetype JUMP = {
			  0x180E'C6D3'3CFD'0ABAull, 0xD5A6'1266'F0C9'392Cull, 0xA958'2618'E03F'C9AAull, 0x39AB'DC45'29B1'661Cull};

			u64 s0 = 0, s1 = 0, s2 = 0, s3 = 0;

			for (const auto jump_val : JUMP)
			{
				for (auto b = 0; b < 64; b++)
				{
					if (jump_val & 1ull << b)
					{
						s0 ^= state[0];
						s1 ^= state[1];
						s2 ^= state[2];
						s3 ^= state[3];
					}
					next();
				}
			}

			state[0] = s0;
			state[1] = s1;
			state[2] = s2;
			state[3] = s3;
		}
	};

	// std::mt19937       engine;
	namespace detail
	{
		xoroshiro256 engine;
	};

	export class dualmix128 // https://github.com/the-othernet/DualMix128
	{
	private:
		// Golden ratio fractional part * 2^64
		static constexpr u64 GR = 0x9E37'79B9'7F4A'7C15ull;

	public:
		dualmix128()
		{
			splitmix64 sm64;
			state0 = sm64.next();
			state1 = sm64.next();
		}

		// Initialized to non-zero with SplitMix64 (or equivalent)
		u64 state0, state1;

		// --- DualMix128 ---
		u64 next()
		{
			u64 mix = state0 + state1;
			state0  = mix + std::rotl(state0, 16);
			state1  = mix + std::rotl(state1, 2);

			return GR * mix;
		}

		u64 operator()() { return next(); }

		operator u64() { return next(); }

		using result_type = u64;

		static constexpr result_type min() { return std::numeric_limits<u64>::min(); }

		static constexpr result_type max() { return std::numeric_limits<u64>::max(); }
	};

	static constexpr std::string_view dict_alphanum_special{
	  R"(abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !@#$%^&*()_+-={}[]|\:;"'<>,.?/~)"};
	static constexpr std::string_view dict_alphabet{dict_alphanum_special.substr(0, 52)};
	static constexpr std::string_view dict_alphanumeric{dict_alphanum_special.substr(0, 62)};
	static constexpr std::string_view dict_digits{dict_alphanum_special.substr(52, 10)};
	static constexpr std::string_view dict_id{R"(123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz)"};
	static constexpr std::string_view human_readable_password_dict{R"(ACDEFHJKLMNPQRTUVWXYabcdefghjkmnprtuvwxy3467)"};

	export template<integral_or_bool T = i32>
	T rnd(T minimum = limits::min<T>, T maximum = limits::max<T>)
	{
		assert::check(minimum <= maximum, "minimum >= maximum");

		if constexpr (std::is_same_v<T, unsigned char> or std::is_same_v<T, char>)
		{
			std::uniform_int_distribution<i16> cdist(minimum, maximum);
			return static_cast<T>(cdist(detail::engine));
		}
		else if constexpr (std::is_same_v<T, bool>)
		{
			std::uniform_int_distribution<i16> bdist(0, 1);
			return bdist(detail::engine) ? true : false;
		}
		else if constexpr (std::is_same_v<T, i8> or std::is_same_v<T, u8>)
		{
			std::uniform_int_distribution<i16> i16_dist(minimum, maximum);
			return static_cast<T>(i16_dist(detail::engine));
		}
		else
		{
			std::uniform_int_distribution<T> dist(minimum, maximum);
			return static_cast<T>(dist(detail::engine));
		}
	}

	export template<std::floating_point T = f32>
	T rnd(T minimum = T{0}, T maximum = T{1})
	{
		std::uniform_real_distribution<T> dist(minimum, maximum);

		return dist(detail::engine);
	}

	export template<integral_or_bool T = i32, std::uniform_random_bit_generator Engine>
	T rnd(Engine& engine, T minimum, T maximum)
	{

		if constexpr (std::is_same_v<T, unsigned char> or std::is_same_v<T, char>)
		{
			std::uniform_int_distribution<i16> cdist(minimum, maximum);
			return static_cast<T>(cdist(engine));
		}
		else if constexpr (std::is_same_v<T, bool>)
		{
			std::uniform_int_distribution<i16> bdist(0, 1);
			return bdist(engine) ? true : false;
		}
		else if constexpr (std::is_same_v<T, i8> or std::is_same_v<T, u8>)
		{
			std::uniform_int_distribution<i16> i16_dist(minimum, maximum);
			return static_cast<T>(i16_dist(engine));
		}
		else
		{
			std::uniform_int_distribution<T> dist(minimum, maximum);
			return static_cast<T>(dist(engine));
		}
	}

	export template<std::floating_point T = f32, std::uniform_random_bit_generator Engine>
	T rnd(Engine& engine, T minimum, T maximum)
	{
		assert::check(minimum <= maximum, "minimum >= maximum");

		std::uniform_real_distribution<T> dist(minimum, maximum);
		return dist(engine);
	}

	export bool randbool() { return rnd<bool>(); }

	// signed
	export i8 randi8(i8 min = limits::min<i8>, i8 max = limits::max<i8>) { return rnd<i8>(min, max); }

	export i16 randi16(i16 min = limits::min<i16>, i16 max = limits::max<i16>) { return rnd<i16>(min, max); }

	export i32 randi32(i32 min = limits::min<i32>, i32 max = limits::max<i32>) { return rnd<i32>(min, max); }

	export i64 randi64(i64 min = limits::min<i64>, i64 max = limits::max<i64>) { return rnd<i64>(min, max); }

	// unsigned
	export u8 randu8(u8 min = limits::min<u8>, u8 max = limits::max<u8>) { return rnd<u8>(min, max); }

	export u16 randu16(u16 min = limits::min<u16>, u16 max = limits::max<u16>) { return rnd<u16>(min, max); }

	export u32 randu32(u32 min = limits::min<u32>, u32 max = limits::max<u32>) { return rnd<u32>(min, max); }

	export u64 randu64(u64 min = limits::min<u64>, u64 max = limits::max<u64>) { return rnd<u64>(min, max); }

	// the default
	export auto rand() { return randu32(); }

	// float
	export f32 float01() { return rnd<f32>(0.0f, 1.0f); }

	export f32 float11() { return rnd<f32>(-1.0f, 1.0f); }

	export void cryptographic_random_bytes(std::span<u8> buffer)
	{
		constexpr usize blocksize      = 64;
		constexpr usize u64s_per_block = blocksize / sizeof(u64);

		usize i = 0;
		for (; i + blocksize <= buffer.size(); i += blocksize)
		{
			std::span<u64, u64s_per_block> block(std::bit_cast<u64*>(buffer.data() + i), u64s_per_block);

			block[0] = random_device();
			block[1] = random_device();
			block[2] = random_device();
			block[3] = random_device();
			block[4] = random_device();
			block[5] = random_device();
			block[6] = random_device();
			block[7] = random_device();
		}

		for (; i < buffer.size(); ++i)
			buffer[i] = static_cast<u8>(random_device() & 0xFF);
	}

	export void bytes_seeded(std::span<u8> buffer, u64 seed)
	{
		std::mt19937_64 engine(seed);

		constexpr usize blocksize      = 64;
		constexpr usize u64s_per_block = blocksize / sizeof(u64);

		usize i = 0;
		for (; i + blocksize <= buffer.size(); i += blocksize)
		{
			std::span<u64, u64s_per_block> block(std::bit_cast<u64*>(buffer.data() + i), u64s_per_block);

			block[0] = engine();
			block[1] = engine();
			block[2] = engine();
			block[3] = engine();
			block[4] = engine();
			block[5] = engine();
			block[6] = engine();
			block[7] = engine();
		}

		for (; i < buffer.size(); ++i)
			buffer[i] = static_cast<u8>(engine() & 0xFF);
	}

	export void bytes(std::span<u8> buffer)
	{
		/*
			Chi-square: 263.10741
			Mean: 127.49488
			Std Dev: 73.89927
			Monobit Z-score: -0.46917
			Serial Correlation: 0.00003
			Longest Run of Bits (normalized): 0.93939
			Looks Uniform: Yes
		*/
		cryptographic_random_bytes(buffer);
	}

	//
	export void bytes_quick(std::span<u8> buffer) noexcept
	{
		/*
			Chi-square: 227.48471
			Mean: 127.49967
			Std Dev: 73.89977
			Monobit Z-score: -0.12041
			Serial Correlation: 0.00006
			Longest Run of Bits (normalized): 1.00000
			Looks Uniform: Yes
		*/

		constexpr usize blocksize      = 64;
		constexpr usize u64s_per_block = blocksize / sizeof(u64);

		usize i = 0;

		for (; i + blocksize <= buffer.size(); i += blocksize)
		{
			std::span<u64, u64s_per_block> block(std::bit_cast<u64*>(buffer.data() + i), u64s_per_block);

			block[0] = pcg::rand64();
			block[1] = pcg::rand64();
			block[2] = pcg::rand64();
			block[3] = pcg::rand64();

			block[4] = pcg::rand64();
			block[5] = pcg::rand64();
			block[6] = pcg::rand64();
			block[7] = pcg::rand64();
		}

		for (; i < buffer.size(); ++i)
			buffer[i] = static_cast<u8>(pcg::rand32() & 0xFF);
	}

	export std::vector<u8> bytes(size_t len)
	{
		std::vector<u8> ret(len);
		random::bytes(ret);
		return ret;
	}

	export template<std::integral T>
	T cryptographic_random_integer(T min = limits::min<T>, T max = limits::max<T>)
	{
		T                                ret{};
		std::uniform_int_distribution<T> dist(min, max);

		return dist(random_device);
	}

	std::string generate_with_dictionary(u32 len, const std::string_view dictionary)
	{
		std::string ret;
		ret.resize(len);
		std::ranges::generate(ret, [&dictionary] { return dictionary[rnd<u64>(0u, dictionary.length() - 1)]; });

		return ret;
	}

	template<typename T>
	void generate_with_dictionary(std::span<T> buffer, u32 len, const std::string_view dictionary)
	{
		assert::check(len <= buffer.size(), "buffer too small");

		len = std::min(len, as<u32>(buffer.size()));
		std::ranges::generate_n(
		  buffer.begin(), len, [&dictionary] { return dictionary[rnd<u64>(0u, dictionary.length() - 1)]; });
	}

	// id ########################################################################################################

	export [[nodiscard]] std::string id(u32 len = 12) { return generate_with_dictionary(len, dict_id); }

	export void id(std::span<u8> buffer, u32 len) { generate_with_dictionary<u8>(buffer, len, dict_id); }

	export void id(std::span<char> buffer, u32 len) { generate_with_dictionary<char>(buffer, len, dict_id); }

	//
	// alpha ########################################################################################################

	export std::string alpha(u32 len = 12) { return generate_with_dictionary(len, dict_alphabet); }

	export void alpha(std::span<u8> buffer, u32 len) { generate_with_dictionary<u8>(buffer, len, dict_alphabet); }

	export void alpha(std::span<char> buffer, u32 len) { generate_with_dictionary<char>(buffer, len, dict_alphabet); }

	export void alpha(std::string& buffer, u32 len)
	{
		if (buffer.size() < len)
			buffer.resize(len);

		generate_with_dictionary<char>(std::span<char>(as<char*>(buffer.data()), buffer.size()), len, dict_alphabet);
	}

	// alphanum ########################################################################################################

	export std::string alphanum(u32 len = 12) { return generate_with_dictionary(len, dict_alphanumeric); }

	export void alphanum(std::span<u8> buffer, u32 len) { generate_with_dictionary<u8>(buffer, len, dict_alphanumeric); }

	export void alphanum(std::span<char> buffer, u32 len) { generate_with_dictionary<char>(buffer, len, dict_alphanumeric); }

	export void alphanum(std::string& buffer, u32 len)
	{
		if (buffer.size() < len)
			buffer.resize(len);

		generate_with_dictionary<char>(std::span<char>(as<char*>(buffer.data()), buffer.size()), len, dict_alphanumeric);
	}

	// password ########################################################################################################

	export std::string password(u32 len = 12) { return generate_with_dictionary(len, dict_alphanum_special); }

	export void password(std::span<u8> buffer, u32 len) { generate_with_dictionary<u8>(buffer, len, dict_alphanum_special); }

	export void password(std::span<char> buffer, u32 len)
	{
		generate_with_dictionary<char>(buffer, len, dict_alphanum_special);
	}

	export void password(std::string& buffer, u32 len)
	{
		if (buffer.size() < len)
			buffer.resize(len);

		generate_with_dictionary<char>(std::span<char>(as<char*>(buffer.data()), buffer.size()), len, dict_alphanum_special);
	}

	// human readable password #########################################################################################

	export std::string human_password(u32 len = 12) { return generate_with_dictionary(len, human_readable_password_dict); }

	export void human_password(std::span<u8> buffer, u32 len)
	{
		generate_with_dictionary<u8>(buffer, len, human_readable_password_dict);
	}

	export void human_password(std::span<char> buffer, u32 len)
	{
		generate_with_dictionary<char>(buffer, len, human_readable_password_dict);
	}

	export void human_password(std::string& buffer, u32 len)
	{
		if (buffer.size() < len)
			buffer.resize(len);

		generate_with_dictionary<char>(
		  std::span<char>(as<char*>(buffer.data()), buffer.size()), len, human_readable_password_dict);
	}

	// filename ########################################################################################################

	export fs::path filename(u32 len = 12, std::string_view extension = "", std::string_view prefix = "")
	{
		std::string name(prefix);
		name += alphanum(len);
		return fs::path(name).replace_extension(extension);
	}

	// digit ########################################################################################################

	export std::string digit(u32 len = 12) { return generate_with_dictionary(len, dict_digits); }

	export void digit(std::span<u8> buffer, u32 len) { generate_with_dictionary<u8>(buffer, len, dict_digits); }

	export void digit(std::span<char> buffer, u32 len) { generate_with_dictionary<char>(buffer, len, dict_digits); }

	export void digit(std::string& buffer, u32 len)
	{
		if (buffer.size() < len)
			buffer.resize(len);

		generate_with_dictionary<char>(std::span<char>(as<char*>(buffer.data()), buffer.size()), len, dict_digits);
	}

	// ########################################################################################################

	export void initialize()
	{
		std::random_device::result_type random_data[(64 - 1) / sizeof(random_device()) + 1];
		std::generate(std::begin(random_data), std::end(random_data), std::ref(random_device));
		std::seed_seq seeds(std::begin(random_data), std::end(random_data));

		detail::engine.seed(seeds);

		detail::engine.discard(700'000);
	}


} // namespace deckard::random
