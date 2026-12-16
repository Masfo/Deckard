module;
#include <Windows.h>
#include <Psapi.h>
#include <Shlobj.h>
#include <VersionHelpers.h>
#include <dwmapi.h>
#include <cstdio>

export module deckard.platform;

import std;
import deckard.assert;
import deckard.types;
import deckard.as;
import deckard.helpers;
import deckard.sha;

namespace deckard::platform
{
	namespace fs = std::filesystem;

	// ########################################################################
	// ########################################################################
	// ########################################################################
	export u32 get_error();

	// ########################################################################
	// ########################################################################
	// ########################################################################


	export template<typename T>
	requires std::is_pointer_v<T>
	T get_dynamic_address(std::string_view dll, std::string_view apiname,
						  const std::source_location& loc = std::source_location::current())
	{
		auto library = LoadLibraryA(dll.data());
		assert::check(library != nullptr, std::format("library '{}' not found.", dll), loc);
		if (not library)
			return nullptr;

		T function = reinterpret_cast<T>(static_cast<void*>(GetProcAddress(library, apiname.data())));
		assert::check(function != nullptr, std::format("function '{}' in library '{}' not found.", apiname, dll), loc);
		if (not function)
			return nullptr;

		return function;
	}
	// ########################################################################
	// ########################################################################
	// ########################################################################


	export enum class exit_code_enum : u8 {
		ok = 0,
		createpipe_fail,
		createprocess_fail,
		wait_fail,
		timeout,
		readfile_fail,

		unknown = limits::max<u8>
	};

	struct execute_process_result
	{
		std::string               output;
		std::string               error;
		std::chrono::milliseconds elapsed_time{0};

		using enum exit_code_enum;
		exit_code_enum exit_code{ok};
	};

	using namespace std::chrono_literals;

	export auto execute_process(
	  std::filesystem::path executable, std::string_view commandline = "", std::chrono::milliseconds timeout = 10s,
	  std::filesystem::path working_directory = std::filesystem::current_path()) -> execute_process_result
	{
		execute_process_result result{};
		u32                    timeout_ms = timeout.count() == 0 ? INFINITE : as<u32>(timeout.count());

		constexpr u32 TEMP_BUFFER_SIZE = 1024 * 4;

		HANDLE readpipe{nullptr}, writepipe{nullptr};

		SECURITY_ATTRIBUTES sa{.nLength = sizeof(sa)};
		sa.bInheritHandle       = TRUE;
		sa.lpSecurityDescriptor = nullptr;


		if (not CreatePipe(&readpipe, &writepipe, &sa, TEMP_BUFFER_SIZE))
		{
			result.error     = std::format("CreatePipe failed: {}", platform::get_error());
			result.exit_code = exit_code_enum::createpipe_fail;
			return result;
		}

		SetHandleInformation(readpipe, HANDLE_FLAG_INHERIT, 0);

		PROCESS_INFORMATION pi{};
		STARTUPINFOA        si{.cb = sizeof(si)};

		si.hStdError  = writepipe;
		si.hStdOutput = writepipe;
		si.hStdInput  = GetStdHandle(STD_INPUT_HANDLE);
		si.dwFlags |= STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
		si.wShowWindow = SW_HIDE;

		DWORD flags = CREATE_DEFAULT_ERROR_MODE | CREATE_NEW_CONSOLE | CREATE_UNICODE_ENVIRONMENT;

		std::string command = std::format("{} {}", executable.string(), commandline);

		if (not CreateProcessA(
			  nullptr,
			  (LPSTR)command.data(),
			  nullptr,
			  nullptr,
			  TRUE,
			  flags,
			  nullptr,
			  const_cast<char*>(working_directory.string().c_str()),
			  &si,
			  &pi))
		{
			// try again with cmd
			command.insert(0, "cmd /c ");

			if (not CreateProcessA(
				  nullptr,
				  (LPSTR)command.data(),
				  nullptr,
				  nullptr,
				  TRUE,
				  flags,
				  nullptr,
				  const_cast<char*>(working_directory.string().c_str()),
				  &si,
				  &pi))
			{
				result.error     = std::format("CreateProcess('{}') failed: {}", command, platform::get_error());
				result.exit_code = exit_code_enum::createprocess_fail;
				CloseHandle(readpipe);
				CloseHandle(writepipe);
				return result;
			}
		}

		auto timer_start = std::chrono::system_clock::now();
		CloseHandle(writepipe);

		std::array<char, TEMP_BUFFER_SIZE> temp_buffer{};
		std::vector<char>                  output_buffer;
		output_buffer.reserve(TEMP_BUFFER_SIZE);

		std::chrono::milliseconds elapsed =
		  std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - timer_start);

		DWORD bytes_read{0};
		while (true)
		{
			elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - timer_start);

			if (timeout != 0ms)
			{
				if (elapsed > timeout)
				{
					result.output    = std::string(output_buffer.begin(), output_buffer.end());
					result.error     = "Process output reading timed out";
					result.exit_code = exit_code_enum::timeout;

					result.output       = std::string(output_buffer.begin(), output_buffer.end());
					result.elapsed_time = elapsed;

					TerminateThread(pi.hThread, 0);
					TerminateProcess(pi.hProcess, 0);

					CloseHandle(readpipe);
					CloseHandle(pi.hProcess);
					CloseHandle(pi.hThread);
					return result;
				}
			}

			auto peek_result = PeekNamedPipe(readpipe, nullptr, 0, nullptr, &bytes_read, nullptr);
			if (not peek_result)
			{
				break;
			}

			if (bytes_read > 0)
			{
				peek_result =
				  ReadFile(readpipe, temp_buffer.data(), static_cast<DWORD>(temp_buffer.size()), &bytes_read, nullptr);

				if (not peek_result or bytes_read == 0)
				{
					result.error     = std::format("ReadFile failed or no data available: {}", platform::get_error());
					result.exit_code = exit_code_enum::readfile_fail;

					result.output = std::string(output_buffer.begin(), output_buffer.end());

					elapsed =
					  std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - timer_start);
					result.elapsed_time = elapsed;


					CloseHandle(readpipe);

					TerminateThread(pi.hThread, 0);
					TerminateProcess(pi.hProcess, 0);

					CloseHandle(pi.hProcess);
					CloseHandle(pi.hThread);

					return result;
				}
				output_buffer.insert(output_buffer.end(), temp_buffer.data(), temp_buffer.data() + bytes_read);
				temp_buffer.fill(0);
			}
		}

		CloseHandle(readpipe);

		elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now() - timer_start);

		result.elapsed_time = elapsed;
		result.output       = std::string(output_buffer.begin(), output_buffer.end());


		auto wait_timer = std::chrono::system_clock::now();

		auto waitresult = WaitForSingleObject(pi.hProcess, timeout_ms);
		if (waitresult == WAIT_TIMEOUT)
		{
			result.error     = "WaitForSingleObject timed out";
			result.exit_code = exit_code_enum::timeout;
		}
		else if (waitresult == WAIT_FAILED)
		{
			result.error     = std::format("WaitForSingleObject failed: {}", get_error());
			result.exit_code = exit_code_enum::wait_fail;
		}
		else
		{
			GetExitCodeProcess(pi.hProcess, reinterpret_cast<LPDWORD>(&result.exit_code));
		}

		TerminateThread(pi.hThread, 0);
		TerminateProcess(pi.hProcess, 0);
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);

		return result;
	}

	// ########################################################################
	// ########################################################################
	// ########################################################################


	export template<typename SizeType = gibi>
	u64 get_ram()
	{
		MEMORYSTATUSEX status{.dwLength = sizeof(status)};
		GlobalMemoryStatusEx(&status);

		return as<u64>(status.ullTotalPhys) / SizeType::num;
	}

	export std::string get_ram_string() { return human_readable_bytes(get_ram<bytes>()); }

	// ########################################################################
	// ########################################################################
	// ########################################################################

	export std::optional<fs::path> find_file(fs::path filename)
	{
		char path_buffer[MAX_PATH]{0};

		DWORD result = SearchPathA(nullptr, filename.string().c_str(), nullptr, MAX_PATH, path_buffer, nullptr);

		if (result > 0 and result < MAX_PATH)
			return fs::path(path_buffer);

		return {};
	}

	// ########################################################################
	// ########################################################################
	// ########################################################################


	fs::path GetKnownFolderPath(const KNOWNFOLDERID& id)
	{
		wchar_t* buffer{0};

		if (S_OK == SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, 0, &buffer))
			return fs::path(buffer);

		return {};
	}

	// known folder paths
	export fs::path get_local_appdata_path(fs::path fold = "") { return GetKnownFolderPath(FOLDERID_LocalAppData) / fold; }

	export fs::path get_roaming_appdata_path(fs::path fold = "")
	{
		return GetKnownFolderPath(FOLDERID_RoamingAppData) / fold;
	}

	export fs::path get_profile_path(fs::path fold = "") { return GetKnownFolderPath(FOLDERID_Profile) / fold; }

	export fs::path get_savegame_path(fs::path fold = "") { return GetKnownFolderPath(FOLDERID_SavedGames) / fold; }

	export fs::path current_path() { return fs::current_path(); }

	// ########################################################################
	// ########################################################################
	// ########################################################################


	export std::wstring string_to_wide(std::string_view in)
	{
		if (in.empty())
			return {};
		std::wstring wret;
		auto         size = MultiByteToWideChar(CP_UTF8, 0, in.data(), (int)in.size(), nullptr, 0);
		if (size > 0)
		{
			wret.resize(static_cast<size_t>(size));
			MultiByteToWideChar(CP_UTF8, 0, in.data(), (int)in.size(), wret.data(), size);
		}
		return wret;
	}

	export std::string string_from_wide(std::wstring_view wstr)
	{
		if (wstr.empty())
			return {};
		int num_chars = WideCharToMultiByte(CP_UTF8, 0u, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
		std::string str;
		if (num_chars > 0)
		{
			str.resize(static_cast<size_t>(num_chars));
			WideCharToMultiByte(CP_UTF8, 0u, wstr.data(), (int)wstr.size(), str.data(), num_chars, nullptr, nullptr);
		}
		return str;
	}

	#ifdef _DEBUG
	void set_thread_name_legacy(const char* name)
	{
		using THREADNAME_INFO = struct tagTHREADNAME_INFO
		{
			DWORD       dwType{0x1000};
			const char* szName{nullptr};
			DWORD       dwThreadID{0xFFFF'FFFF};
			DWORD       dwFlags{0};
		};

		THREADNAME_INFO info{};
		info.szName = name;

		constexpr DWORD MS_VC_EXCEPTION = 0x406D'1388;
		__try
		{
			RaiseException(MS_VC_EXCEPTION, 0, sizeof(info) / sizeof(DWORD), reinterpret_cast<ULONG_PTR*>(&info));
		}
		__except (EXCEPTION_CONTINUE_EXECUTION)
		{
		}
	}
	#endif

	export void set_thread_name([[maybe_unused]]std::string_view name)
	{
		#ifdef _DEBUG
		if (IsWindows10OrGreater())
		{
			const auto wide_name = string_to_wide(name);
			SetThreadDescription(GetCurrentThread(), wide_name.c_str());
		}
		else
		{
			const std::string terminated_name{name};
			set_thread_name_legacy(terminated_name.c_str());
		}
		#endif
	}

	// ########################################################################
	// ########################################################################
	// ########################################################################

	export u32 get_error() { return GetLastError(); }

	export std::string get_error_string(u32 error = get_error())
	{
		std::string ret;
		ret.resize(256);

		if (FormatMessageA(
			  FORMAT_MESSAGE_FROM_SYSTEM,
			  NULL,
			  error,
			  MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
			  ret.data(),
			  as<u32>(ret.size()),
			  NULL) == 0)
			return std::format("Failed to get error from code {:X}", error);

		return ret;
	}

	namespace
	{
		struct relocation_range
		{
			DWORD rva;
			DWORD size;
		};

		std::expected<deckard::sha256::digest, std::string> hash_executable_sections(
		  std::span<const deckard::u8> image, bool image_layout)
		{
			if (image.size() < sizeof(IMAGE_DOS_HEADER))
				return std::unexpected("hash_executable_sections: file is too small for a DOS header");

			auto dos_header = reinterpret_cast<const IMAGE_DOS_HEADER*>(image.data());
			if (dos_header->e_magic != IMAGE_DOS_SIGNATURE or dos_header->e_lfanew <= 0)
				return std::unexpected("hash_executable_sections: invalid DOS header");

			const auto nt_offset = static_cast<size_t>(dos_header->e_lfanew);
			if (nt_offset > image.size() or sizeof(IMAGE_NT_HEADERS) > image.size() - nt_offset)
				return std::unexpected("hash_executable_sections: PE header is outside the image");

			auto nt_header = reinterpret_cast<const IMAGE_NT_HEADERS*>(image.data() + nt_offset);
			if (nt_header->Signature != IMAGE_NT_SIGNATURE
			  or nt_header->FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER)
			  or nt_header->OptionalHeader.SizeOfImage == 0)
				return std::unexpected("hash_executable_sections: invalid PE header");

			const auto image_size = nt_header->OptionalHeader.SizeOfImage;
			if (image_layout and image.size() < image_size)
				return std::unexpected("hash_executable_sections: mapped image is truncated");

			auto sections = IMAGE_FIRST_SECTION(nt_header);
			const auto sections_offset = static_cast<size_t>(reinterpret_cast<const deckard::u8*>(sections) - image.data());
			const auto sections_size  = static_cast<size_t>(nt_header->FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
			if (sections_offset > image.size() or sections_size > image.size() - sections_offset)
				return std::unexpected("hash_executable_sections: section table is outside the image");

			auto rva_to_offset = [&](DWORD rva, size_t size) -> std::optional<size_t> {
				if (image_layout)
				{
					if (rva > image.size() or size > image.size() - rva)
						return {};
					return static_cast<size_t>(rva);
				}

				const auto headers_size = nt_header->OptionalHeader.SizeOfHeaders;
				if (rva < headers_size and size <= headers_size - rva and rva <= image.size()
				  and size <= image.size() - rva)
					return static_cast<size_t>(rva);

				for (WORD i = 0; i < nt_header->FileHeader.NumberOfSections; ++i)
				{
					const auto& section = sections[i];
					if (rva < section.VirtualAddress)
						continue;

					const auto section_offset = static_cast<size_t>(rva - section.VirtualAddress);
					if (section_offset > section.SizeOfRawData or size > section.SizeOfRawData - section_offset)
						continue;

					const auto file_offset
					  = static_cast<deckard::u64>(section.PointerToRawData) + section_offset;
					if (file_offset > image.size() or size > image.size() - file_offset)
						return {};
					return static_cast<size_t>(file_offset);
				}
				return {};
			};

			std::vector<relocation_range> relocations;
			const auto& optional_header = nt_header->OptionalHeader;
			if (optional_header.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_BASERELOC)
			{
				const auto& directory = optional_header.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
				if (directory.VirtualAddress != 0 and directory.Size != 0)
				{
					auto directory_offset = rva_to_offset(directory.VirtualAddress, directory.Size);
					if (not directory_offset)
						return std::unexpected("hash_executable_sections: invalid base relocation directory");

					size_t offset = *directory_offset;
					size_t remaining = directory.Size;
					while (remaining != 0)
					{
						if (remaining < sizeof(IMAGE_BASE_RELOCATION))
							return std::unexpected("hash_executable_sections: truncated relocation block");

						auto block = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(image.data() + offset);
						if (block->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION) or block->SizeOfBlock > remaining
						  or (block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) % sizeof(WORD) != 0)
							return std::unexpected("hash_executable_sections: invalid relocation block");

						const auto entry_count
						  = (block->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
						auto entries = reinterpret_cast<const WORD*>(block + 1);
						for (DWORD i = 0; i < entry_count; ++i)
						{
							const auto entry = entries[i];
							const auto type = entry >> 12;
							DWORD relocation_size{};
							switch (type)
							{
								case IMAGE_REL_BASED_ABSOLUTE: continue;
								case IMAGE_REL_BASED_HIGH:
								case IMAGE_REL_BASED_LOW: relocation_size = 2; break;
								case IMAGE_REL_BASED_HIGHLOW: relocation_size = 4; break;
								case IMAGE_REL_BASED_DIR64: relocation_size = 8; break;
								case IMAGE_REL_BASED_HIGHADJ:
									relocation_size = 2;
									if (++i >= entry_count)
										return std::unexpected("hash_executable_sections: truncated HIGHADJ relocation");
									break;
								default:
									return std::unexpected("hash_executable_sections: unsupported relocation type");
							}

							const auto relocation_rva
							  = static_cast<deckard::u64>(block->VirtualAddress) + (entry & 0x0FFF);
							if (relocation_rva > std::numeric_limits<DWORD>::max())
								return std::unexpected("hash_executable_sections: relocation RVA overflows");
							if (relocation_rva >= image_size or relocation_size > image_size - relocation_rva)
								return std::unexpected("hash_executable_sections: relocation is outside the image");
							relocations.push_back({static_cast<DWORD>(relocation_rva), relocation_size});
						}

						offset += block->SizeOfBlock;
						remaining -= block->SizeOfBlock;
					}
				}
			}

			deckard::sha256::hasher hasher;
			bool found_executable_section = false;
			for (WORD i = 0; i < nt_header->FileHeader.NumberOfSections; ++i)
			{
				const auto& section = sections[i];
				if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0)
					continue;

				const auto section_size = section.Misc.VirtualSize != 0 ? section.Misc.VirtualSize : section.SizeOfRawData;
				if (section.VirtualAddress >= image_size or section_size > image_size - section.VirtualAddress)
					return std::unexpected("hash_executable_sections: executable section is outside the image");

				std::vector<deckard::u8> section_data(section_size);
				if (image_layout)
					std::ranges::copy_n(image.data() + section.VirtualAddress, section_size, section_data.begin());
				else
				{
					const auto copy_size = std::min<size_t>(section_size, section.SizeOfRawData);
					const auto raw_offset = static_cast<size_t>(section.PointerToRawData);
					if (raw_offset > image.size() or copy_size > image.size() - raw_offset)
						return std::unexpected("hash_executable_sections: executable section data is outside the file");
					std::ranges::copy_n(image.data() + raw_offset, copy_size, section_data.begin());
				}

				for (const auto& relocation : relocations)
				{
					const auto section_end = static_cast<deckard::u64>(section.VirtualAddress) + section_size;
					const auto relocation_end = static_cast<deckard::u64>(relocation.rva) + relocation.size;
					const auto begin = std::max<deckard::u64>(section.VirtualAddress, relocation.rva);
					const auto end   = std::min(section_end, relocation_end);
					if (begin < end)
						std::fill_n(
						  section_data.begin() + static_cast<size_t>(begin - section.VirtualAddress),
						  static_cast<size_t>(end - begin), 0);
				}

				const std::array<deckard::u32, 2> section_info{section.VirtualAddress, section_size};
				hasher.update(std::span<const deckard::u8>{
				  reinterpret_cast<const deckard::u8*>(section_info.data()), sizeof(section_info)});
				hasher.update(std::span<const deckard::u8>{section_data});
				found_executable_section = true;
			}

			if (not found_executable_section)
				return std::unexpected("hash_executable_sections: executable image has no executable sections");

			return hasher.finalize();
		}
	}

	export std::expected<deckard::sha256::digest, std::string> create_checksum_for_executable(fs::path path)
	{
		std::error_code ec;
		const auto size = fs::file_size(path, ec);
		if (ec)
			return std::unexpected(std::format("create_checksum_for_executable: could not determine file size: {}", ec.message()));

		if (size > std::numeric_limits<size_t>::max() or size > std::numeric_limits<std::streamsize>::max())
			return std::unexpected("create_checksum_for_executable: file is too large");
		if (size == 0)
			return std::unexpected("create_checksum_for_executable: file is empty");

		std::vector<deckard::u8> contents(static_cast<size_t>(size));
		std::ifstream input(path, std::ios::binary);
		if (not input or not input.read(reinterpret_cast<char*>(contents.data()), static_cast<std::streamsize>(contents.size())))
			return std::unexpected("create_checksum_for_executable: could not read executable file");

		auto result = hash_executable_sections(contents, false);
		if (not result)
			return std::unexpected(std::format("create_checksum_for_executable: {}", result.error()));
		return result;
	}

	export std::expected<deckard::sha256::digest, std::string> self_integrity_check()
	{
		auto module = reinterpret_cast<const deckard::u8*>(GetModuleHandleW(nullptr));
		if (module == nullptr)
			return std::unexpected("self_integrity_check: failed to get the executable image");

		auto dos_header = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
		if (dos_header->e_magic != IMAGE_DOS_SIGNATURE or dos_header->e_lfanew <= 0)
			return std::unexpected("self_integrity_check: invalid DOS header");

		auto nt_header = reinterpret_cast<const IMAGE_NT_HEADERS*>(module + dos_header->e_lfanew);
		if (nt_header->Signature != IMAGE_NT_SIGNATURE or nt_header->OptionalHeader.SizeOfImage == 0)
			return std::unexpected("self_integrity_check: invalid PE header");

		return hash_executable_sections(
		  std::span<const deckard::u8>{module, nt_header->OptionalHeader.SizeOfImage}, true);
	}

	export std::expected<fs::path, std::string> get_executable_path()
	{
		std::array<wchar_t, MAX_PATH> path{};
		const auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
		if (size == 0 or size >= path.size())
			return std::unexpected("failed to get executable path");
		return fs::path(path.data());
	}

	export void enable_safe_dll_search()
	{
		SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);
		SetDllDirectoryW(L"");
	}

	export void redirect_console(bool show)
	{
		if (show)
		{
			if (GetConsoleWindow() == nullptr)
			{
				if (AttachConsole(ATTACH_PARENT_PROCESS) == 0 and AllocConsole() == 0)
					return;
			}

			SetConsoleOutputCP(CP_UTF8);
			SetConsoleCP(CP_UTF8);

			constexpr DWORD output_mode
			  = ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
			SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), output_mode);
			SetConsoleMode(GetStdHandle(STD_ERROR_HANDLE), output_mode);

			FILE* dummy = nullptr;
			freopen_s(&dummy, "CONOUT$", "w", stdout);
			freopen_s(&dummy, "CONOUT$", "w", stderr);
			freopen_s(&dummy, "CONIN$", "r", stdin);

			std::ios::sync_with_stdio(true);

			std::cout.clear();
			std::cerr.clear();
			std::cin.clear();
			std::wcout.clear();
			std::wcerr.clear();
			std::wcin.clear();
		}
		else if (GetConsoleWindow() != nullptr)
		{
			FreeConsole();
		}
	}

}; // namespace deckard::platform
