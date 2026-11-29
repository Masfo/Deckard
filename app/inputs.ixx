module;
#include <Windows.h>

export module deckard.app:inputs;
import deckard.log;

import std;
import deckard.types;
import deckard.debug;
import deckard.utf8;

namespace deckard::app
{

	/*
	 *  ████     ████    █    █   ██████   ██████   █    █   █████    █    █   ██████
	 * █        █    █   ██  ██   █          ██     ██   █   █    █   █    █     ██
	 * █  ███   ██████   █ ██ █   ████       ██     █ █  █   █████    █    █     ██
	 * █    █   █    █   █    █   █          ██     █  █ █   █        █    █     ██
	 *  ████    █    █   █    █   ██████   ██████   █   ██   █         ████      ██
	 */
	export struct GameInputVersion
	{
		u16 major{0};
		u16 minor{0};
		u16 patch{0};
		u16 build{0};
	};

	export std::expected<GameInputVersion, std::string> gameinput_version()
	{
		auto module = GetModuleHandleW(L"GameInputRedist.dll");
		if (module == nullptr)
			module = GetModuleHandleW(L"GameInput.dll");
		if (module == nullptr)
		{
			return std::unexpected("no GameInput runtime DLL is loaded");
		}

		std::array<wchar_t, MAX_PATH> path{};
		const auto                    path_size = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
		if (path_size == 0 or path_size >= static_cast<DWORD>(path.size()))
		{
			return std::unexpected("failed to get runtime DLL path");
		}

		DWORD      ignored{};
		const auto version_size = GetFileVersionInfoSizeW(path.data(), &ignored);
		if (version_size == 0)
		{
			return std::unexpected("version resource not found");
		}

		std::vector<std::byte> version_data(version_size);
		if (not GetFileVersionInfoW(path.data(), 0, version_size, version_data.data()))
		{
			return std::unexpected("failed to read version resource");
		}

		void* version_info{};
		UINT  version_info_size{};
		if (not VerQueryValueW(version_data.data(), L"\\", &version_info, &version_info_size)
			or version_info_size < sizeof(VS_FIXEDFILEINFO))
		{
			return std::unexpected("invalid version resource");
		}

		const auto* file_version = static_cast<const VS_FIXEDFILEINFO*>(version_info);
		if (file_version->dwSignature != 0xFEEF'04BD)
		{
			return std::unexpected("invalid version signature");
		}


		return GameInputVersion{
		  HIWORD(file_version->dwFileVersionMS),
		  LOWORD(file_version->dwFileVersionMS),
		  HIWORD(file_version->dwFileVersionLS),
		  LOWORD(file_version->dwFileVersionLS)};
	}


	/*
	 * ██████   █    █   █████    █    █   ██████    ████
	 *   ██     ██   █   █    █   █    █     ██     █
	 *   ██     █ █  █   █████    █    █     ██      ████
	 *   ██     █  █ █   █        █    █     ██          █
	 * ██████   █   ██   █         ████      ██      ████
	 */
	enum class key_state : u8
	{
		up            = 0,
		just_pressed  = 1,
		held          = 2,
		just_released = 3,
	};

	constexpr u32 MAX_KEY_COUNT           = 128;
	constexpr u32 DEFAULT_TEXTBUFFER_SIZE = 64;

	export class inputs
	{
	private:
		f32                                  m_poll_timer{0.0f};
		std::array<key_state, MAX_KEY_COUNT> m_key_states{};
		utf8::string                         textbuffer;

		void poll_keyboard()
		{
			std::array<bool, MAX_KEY_COUNT> down_now{};
			for (usize vk = 0; vk < down_now.size(); ++vk)
				down_now[vk] = (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;

			for (usize vk = 0; vk < m_key_states.size(); ++vk)
			{
				const bool was_down = (m_key_states[vk] == key_state::just_pressed or m_key_states[vk] == key_state::held);
				const bool is_down  = down_now[vk];

				if (is_down and not was_down)
					m_key_states[vk] = key_state::just_pressed;
				else if (is_down and was_down)
					m_key_states[vk] = key_state::held;
				else if (not is_down and was_down)
					m_key_states[vk] = key_state::just_released;
				else
					m_key_states[vk] = key_state::up;
			}
		}

	public:
		auto initialize() -> std::expected<void, std::string>
		{
			m_poll_timer = 0.0f;
			textbuffer.reserve(DEFAULT_TEXTBUFFER_SIZE);
			return {};
		}

		void deinitialize()
		{
			m_key_states.fill(key_state::up);
			log::println("inputs: deinitialized");
		}

		void poll(f32 delta)
		{
			m_poll_timer += delta;
			if (m_poll_timer >= 0.008f)
			{
				poll_keyboard();
				m_poll_timer = 0.0f;
			}
		}

		void character_input(char32 c)
		{
			textbuffer.append(c);
			log::println("Character input: U+{:04X} -> '{}' | Buffer: '{}'", static_cast<u32>(c), utf8::view{c}, textbuffer);
		}

		auto take_character_buffer() { return std::exchange(textbuffer, utf8::string(DEFAULT_TEXTBUFFER_SIZE, 0)); }

		[[nodiscard]] bool is_key_down(u32 vk) const
		{
			if (vk >= m_key_states.size())
				return false;

			return m_key_states[vk] == key_state::just_pressed or m_key_states[vk] == key_state::held;
		}

		[[nodiscard]] bool is_key_up(u32 vk) const
		{
			if (vk >= m_key_states.size())
				return false;

			return m_key_states[vk] == key_state::just_released or m_key_states[vk] == key_state::up;
		}

		[[nodiscard]] bool is_key_just_pressed(u32 vk) const
		{
			if (vk >= m_key_states.size())
				return false;

			return m_key_states[vk] == key_state::just_pressed;
		}

		[[nodiscard]] bool is_key_just_released(u32 vk) const
		{
			if (vk >= m_key_states.size())
				return false;

			return m_key_states[vk] == key_state::just_released;
		}
	};

} // namespace deckard::app
