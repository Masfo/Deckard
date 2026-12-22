module;
#include <monocypher.h>
#include <optional/monocypher-ed25519.h>

export module deckard.monocypher;
import std;
import deckard.types;
import deckard.random;
import deckard.helpers;
import deckard.assert;

namespace deckard::monocypher
{
	// TODO: easy to use helpers

	export template<std::integral T>
	constexpr bool crypto_verify(std::span<const T> a, const T value) noexcept
	{
		using Acc = std::make_unsigned_t<std::conditional_t<(sizeof(T) < 4), u32, T>>;
		Acc diff  = 0;

		for (size_t i = 0; i < a.size(); ++i)
			diff |= static_cast<Acc>(a[i] ^ value);

		return diff == 0;
	}

	export template<std::integral T, size_t N>
	constexpr int crypto_verify(std::span<const T, N> a, std::span<const T, N> b) noexcept
	{
		using Acc = std::make_unsigned_t<std::conditional_t<(sizeof(T) < 4), u32, T>>;
		Acc diff  = 0;

		for (size_t i = 0; i < N; ++i)
			diff |= static_cast<Acc>(a[i] ^ b[i]);

		return static_cast<int>(diff != 0);
	}

	export template<size_t N>
	constexpr int crypto_verify(std::span<const u8, N> a, std::span<const u8, N> b) noexcept
	{
		return crypto_verify<u8, N>(a, b);
	}

	export template<typename T = u8>
	constexpr int crypto_verify(std::span<const T> a, std::span<const T> b) noexcept
	{
		assert::equal(a.size(), b.size(), "crypto_verify: input spans must have the same size");
		using Acc = std::make_unsigned_t<std::conditional_t<(sizeof(T) < 4), u32, T>>;

		Acc diff = 0;
		for (size_t i = 0; i < a.size(); ++i)
			diff |= static_cast<Acc>(a[i] ^ b[i]);

		return static_cast<int>(diff != 0);
	}

	export struct [[nodiscard]] key
	{
		std::array<u8, 32> data{};

		key() { random::cryptographic_random_bytes(data); }

		key(std::initializer_list<u8> init)
		{
			data.fill(0);
			std::copy(init.begin(), init.end(), data.begin());
		}

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		auto size() const { return data.size(); }

		bool operator==(const key& rhs) const { return crypto_verify<32>(data, rhs.data) == 0; }
	};

	export struct [[nodiscard]] nonce
	{
		std::array<u8, 24> data{};

		nonce() { random::cryptographic_random_bytes(data); }

		nonce(std::initializer_list<u8> init)
		{
			data.fill(0);
			std::copy(init.begin(), init.end(), data.begin());
		}

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		auto size() const { return data.size(); }

		bool operator==(const nonce& rhs) const { return crypto_verify<24>(data, rhs.data) == 0; }
	};

	export struct [[nodiscard("Use the MAC")]] mac
	{
		std::array<u8, 16> data{};
		mac() = default;

		mac(std::initializer_list<u8> init) { std::copy(init.begin(), init.end(), data.begin()); }

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		auto size() const { return data.size(); }

		bool operator==(const mac& rhs) const { return crypto_verify<16>(data, rhs.data) == 0; }
	};

	export void wipe(key& k) { crypto_wipe(k.data.data(), k.data.size()); }

	export void wipe(nonce& n) { crypto_wipe(n.data.data(), n.data.size()); }

	export void wipe(mac& m) { crypto_wipe(m.data.data(), m.data.size()); }

	// ##########################


	export struct [[nodiscard]] publickey
	{
		std::array<u8, 32> data{};

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		bool operator==(const publickey& rhs) const { return crypto_verify32(data.data(), rhs.data.data()) == 0; }
	};

	export struct [[nodiscard]] privatekey
	{
		std::array<u8, 32> data{};

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		bool operator==(const privatekey& rhs) const { return crypto_verify32(data.data(), rhs.data.data()) == 0; }
	};

	export struct [[nodiscard("")]] sharedkey
	{
		std::array<u8, 32> data{};

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		bool operator==(const sharedkey& rhs) const { return crypto_verify32(data.data(), rhs.data.data()) == 0; }
	};

	export struct [[nodiscard]] sessionkey
	{
		std::array<u8, 32> data{};

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		bool operator==(const sessionkey& rhs) const { return crypto_verify32(data.data(), rhs.data.data()) == 0; }
	};

	export template<typename T>
	concept SymmetricKey = std::is_same_v<std::remove_cvref_t<T>, key> or std::is_same_v<std::remove_cvref_t<T>, sharedkey>
						   or std::is_same_v<std::remove_cvref_t<T>, sessionkey>;

	export template<typename T>
	concept KeyType = SymmetricKey<T> or std::is_same_v<std::remove_cvref_t<T>, privatekey>;

	// ###############################################################################################

	export template<KeyType T>
	void wipe(T& key)
	{
		crypto_wipe(key.data.data(), key.data.size());
	}

	void initialize_privatekey(privatekey& privkey) { random::cryptographic_random_bytes(privkey.data); }

	export void wipe(std::span<u8> data) { crypto_wipe(static_cast<u8*>(data.data()), data.size_bytes()); }

	export void create_private_and_public_keys(publickey& pubkey, privatekey& privkey)
	{
		initialize_privatekey(privkey);

		crypto_x25519_public_key(pubkey.data.data(), privkey.data.data());
	}

	export void create_shared_key(sharedkey& skey, privatekey& your_private_key, const publickey& their_public_key)
	{
		crypto_x25519(skey.data.data(), your_private_key.data.data(), their_public_key.data.data());

		wipe(your_private_key);
	}

	export [[nodiscard]] sessionkey create_session_key(
	  const sharedkey& shared_key, const publickey& your_public_key, const publickey& their_public_key, u32 counter)
	{
		std::array<u8, 32> out;
		std::array<u8, 4>  ctr{};
		write_le(std::span<u8>{ctr}, 0, counter);

		// Sort public keys to ensure both parties derive the same key for the same counter
		const publickey* p1 = &your_public_key;
		const publickey* p2 = &their_public_key;
		if (crypto_verify<32>(p1->data, p2->data) > 0 and std::memcmp(p1->data.data(), p2->data.data(), p1->data.size()) > 0)
		{
			std::swap(p1, p2);
		}

		crypto_blake2b_ctx ctx;
		crypto_blake2b_init(&ctx, out.size());
		crypto_blake2b_update(&ctx, shared_key.data.data(), shared_key.data.size());
		crypto_blake2b_update(&ctx, p1->data.data(), p1->data.size());
		crypto_blake2b_update(&ctx, p2->data.data(), p2->data.size());
		crypto_blake2b_update(&ctx, ctr.data(), ctr.size());
		crypto_blake2b_final(&ctx, out.data());

		sessionkey key;
		std::copy(out.begin(), out.end(), key.data.begin());

		crypto_wipe(out.data(), out.size());
		crypto_wipe(ctr.data(), ctr.size());

		return key;
	}

	export void wipe(publickey& k) { crypto_wipe(k.data.data(), k.data.size()); }

	export void wipe(privatekey& k) { crypto_wipe(k.data.data(), k.data.size()); }

	export void wipe(sharedkey& k) { crypto_wipe(k.data.data(), k.data.size()); }

	export void wipe(sessionkey& k) { crypto_wipe(k.data.data(), k.data.size()); }

	export key random_key() { return {}; }

	export nonce random_nonce() { return {}; }

	// ###############################################################################################
	// encrypt #######################################################################################

	export [[nodiscard("Encrypt returns a MAC. You need it to decrypt the message.")]] mac encrypt(
	  const key& key, const nonce& nonce, std::optional<std::span<const u8>> ad, const std::span<const u8> input,
	  std::span<u8> output)
	{
		assert::equal(input.size(), output.size(), "input and output must be the same size");

		mac mac{};
		crypto_aead_lock(
		  output.data(),
		  mac.data.data(),
		  key.data.data(),
		  nonce.data.data(),
		  ad ? ad->data() : nullptr,
		  ad ? ad->size() : 0,
		  input.data(),
		  input.size());

		return mac;
	}

	// ###############################################################################################
	// decrypt #######################################################################################

	export [[nodiscard("Check if decrypt failed")]] std::expected<void, std::string> decrypt(
	  const key& key, const nonce& nonce, std::optional<std::span<const u8>> ad, const mac& mac,
	  const std::span<const u8> input, std::span<u8> output)
	{
		assert::equal(input.size(), output.size(), "input and output must be the same size");

		int result = crypto_aead_unlock(
		  output.data(),
		  mac.data.data(),
		  key.data.data(),
		  nonce.data.data(),
		  ad ? ad->data() : nullptr,
		  ad ? ad->size() : 0,
		  input.data(),
		  input.size());
		if (result != 0)
			return std::unexpected("Decryption failed: authentication failed");

		return {};
	}

	// ###############################################################################################
	// licence keys ##################################################################################
	export struct [[nodiscard("Use the license")]] licensekey
	{
		std::array<u8, 32> data{};
		licensekey() = default;

		licensekey(std::initializer_list<u8> init) { std::copy(init.begin(), init.end(), data.begin()); }

		bool empty() const { return crypto_verify<u8>(data, 0); }

		void clear() { crypto_wipe(data.data(), data.size()); }

		bool operator==(const licensekey& rhs) const { return crypto_verify<32>(data, rhs.data) == 0; }
	};

	// ###############################################################################################
	// stream encrypt / decrypt #############################################################################
	enum class stream_direction
	{
		encrypt,
		decrypt
	};

	template<stream_direction direction>
	class stream_cryptor_state
	{
	private:
		std::array<u8, 32> m_key{};
		nonce              m_nonce{};
		crypto_blake2b_ctx m_mac_ctx{};
		std::array<u8, 64> m_keystream{};
		size_t             m_keystream_offset{m_keystream.size()};
		u64                m_counter{};
		u64                m_total{};
		bool               m_finalized{false};

	public:
		explicit stream_cryptor_state(const SymmetricKey auto& key, const nonce& n)
		{ reset(key, n);
		}

		~stream_cryptor_state() { clear(); }


		void reset(const SymmetricKey auto& key, const nonce& n)
		{
			clear();
			std::ranges::copy(key.data, m_key.begin());
			std::ranges::copy(n.data, m_nonce.data.begin());
			std::array<u8, 64> zeros{}, block0{};
			m_counter = crypto_chacha20_x(block0.data(), zeros.data(), zeros.size(), m_key.data(), m_nonce.data.data(), 0);
			crypto_blake2b_keyed_init(&m_mac_ctx, 16, block0.data(), 32);
			crypto_wipe(block0.data(), block0.size());
			m_finalized = false;
		}

		void clear()
		{
			crypto_wipe(m_key.data(), m_key.size());
			m_nonce.clear();
			crypto_wipe(m_keystream.data(), m_keystream.size());
			crypto_wipe(&m_mac_ctx, sizeof(m_mac_ctx));
			m_counter          = 0;
			m_total            = 0;
			m_keystream_offset = m_keystream.size();
			m_finalized        = true;
		}

		stream_cryptor_state(const stream_cryptor_state&)            = delete;
		stream_cryptor_state& operator=(const stream_cryptor_state&) = delete;

		void update(std::span<const u8> input, std::span<u8> output)
		{
			assert::equal(input.size(), output.size(), "input and output must be the same size");
			assert::check(not m_finalized, "stream_cryptor_state: update() after finalize()");

			if constexpr (direction == stream_direction::decrypt)
				crypto_blake2b_update(&m_mac_ctx, input.data(), input.size());

			for (size_t offset = 0; offset < input.size();)
			{

				const auto remaining = input.size() - offset;

				// fast path
				if (m_keystream_offset == m_keystream.size() and remaining >= m_keystream.size())
				{
					const auto n = remaining & ~(m_keystream.size() - 1);

					m_counter = crypto_chacha20_x(
					  output.data() + offset, input.data() + offset, n, m_key.data(), m_nonce.data.data(), m_counter);

					offset += n;
					continue;
				}

				// slow path
				if (m_keystream_offset == m_keystream.size())
				{
					m_counter = crypto_chacha20_x(
					  m_keystream.data(), nullptr, m_keystream.size(), m_key.data(), m_nonce.data.data(), m_counter);
					m_keystream_offset = 0;
				}

				const auto chunk_size = std::min(remaining, m_keystream.size() - m_keystream_offset);
				for (size_t i = 0; i < chunk_size; ++i)
					output[offset + i] = input[offset + i] ^ m_keystream[m_keystream_offset + i];

				offset += chunk_size;
				m_keystream_offset += chunk_size;
			}

			if constexpr (direction == stream_direction::encrypt)
				crypto_blake2b_update(&m_mac_ctx, output.data(), output.size());

			m_total += input.size();
		}

		[[nodiscard]] auto finalize() -> mac
		{
			assert::check(not m_finalized, "stream_cryptor_state: finalize() called twice");

			std::array<u8, 8> len{};
			for (u32 i = 0; i < 8; ++i)
				len[i] = static_cast<u8>(m_total >> (8 * i));
			crypto_blake2b_update(&m_mac_ctx, len.data(), len.size());

			mac ret{};
			crypto_blake2b_final(&m_mac_ctx, ret.data.data());
			m_finalized = true;
			return ret;
		}
	};

	export class stream_encryptor
	{
	private:
		stream_cryptor_state<stream_direction::encrypt> m_state;

	public:
		explicit stream_encryptor(const SymmetricKey auto& key, const nonce& n)
			: m_state(key, n)
		{
		}

		void reset(const SymmetricKey auto& key, const nonce& n) { m_state.reset(key, n); }

		void update(std::span<const u8> plain, std::span<u8> cipher) { m_state.update(plain, cipher); }

		[[nodiscard]] auto finalize() -> mac { return m_state.finalize(); }
	};

	export class stream_decryptor
	{
	private:
		stream_cryptor_state<stream_direction::decrypt> m_state;

	public:
		explicit stream_decryptor(const SymmetricKey auto& key, const nonce& n)
			: m_state(key, n)
		{
		}

		// Output is unauthenticated until finalize succeeds.
		void update(std::span<const u8> cipher, std::span<u8> plain) { m_state.update(cipher, plain); }

		[[nodiscard]] auto finalize(const mac& expected_mac) -> std::expected<void, std::string>
		{
			if (m_state.finalize() != expected_mac)
				return std::unexpected("Decryption failed: authentication failed");

			return {};
		}
	};

	// ###############################################################################################

	export mac encrypt(const SymmetricKey auto& key, const nonce& n, const std::span<const u8> input, std::span<u8> output)
	{
		stream_encryptor se(key, n);
		se.update(input, output);
		return se.finalize();
	}

	export std::expected<void, std::string> decrypt(
	  const SymmetricKey auto& key, const nonce& n, const mac& expected_mac, const std::span<const u8> input,
	  std::span<u8> output)
	{
		stream_decryptor sd(key, n);
		sd.update(input, output);
		auto ret = sd.finalize(expected_mac);
		if (not ret)
			crypto_wipe(output.data(), output.size());

		return ret;
	}


} // namespace deckard::monocypher
