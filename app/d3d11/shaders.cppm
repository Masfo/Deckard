module;
#include <windows.h>

#include <d3dcompiler.h>
#include <wrl/client.h>

export module deckard.d3d11:shaders;

import std;
import deckard.log;
import deckard.types;
import deckard.file;
import deckard.platform;

namespace fs = std::filesystem;

namespace deckard::d3d11
{
	void clear_old_shader_caches(const fs::path& cache_dir, std::chrono::seconds max_age)
	{
		std::error_code ec;
		if (not fs::exists(cache_dir, ec))
			return;

		const auto now = fs::file_time_type::clock::now();

		u32 delete_count = 0;
		for (const auto& entry : fs::directory_iterator(cache_dir, ec))
		{
			if (entry.path().extension() != ".cso")
				continue;

			const auto age = now - fs::last_write_time(entry.path(), ec);
			if (age > max_age)
			{
				log::println("Removing old shader cache: {} (age: {}s)",
							 entry.path().string(),
							 std::chrono::duration_cast<std::chrono::seconds>(age).count());

				fs::remove(entry.path(), ec);
				delete_count += 1;
			}
		}

		if (delete_count != 0)
			log::println("Removed {} old shader cache files", delete_count);
	}

	// Compiles one HLSL entry point to DXBC. The bytecode is cached in the local app data directory, keyed
	// by the source file contents, entry point, target and compile settings.
	export std::expected<std::vector<u8>, std::string> compile_hlsl(
	  fs::path source_file, const std::string& entry, const std::string& target)
	{
		if (not fs::exists(source_file))
			return std::unexpected(std::format("Shader '{}' not found", source_file.string()));

		source_file = fs::absolute(source_file);

		static const auto cache_dir = platform::get_local_appdata_path(fs::path("deckard\\shader_cache"));

		std::error_code ec;
		fs::create_directories(cache_dir, ec);

		// delete week old caches, once per run
		static const bool cleaned = (clear_old_shader_caches(cache_dir, std::chrono::days{7}), true);
		(void)cleaned;

		// full optimization, no debug info in any configuration
		u32 flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
#ifdef _DEBUG
		flags |= D3DCOMPILE_WARNINGS_ARE_ERRORS;
#endif
		constexpr std::string_view settings = "o3"; // part of the cache key, bump when flags change

		const fs::path cache_file
		  = cache_dir
			/ fs::path(std::format(
			  "{}_{}_{}_{}_{}.cso",
			  source_file.filename().string(),
			  entry.c_str(),
			  target.c_str(),
			  settings,
			  file::hash_file_contents(source_file)));

		if (fs::exists(cache_file, ec))
		{
			auto cached = file::read(cache_file);
			if (not cached.empty())
			{
				log::println("Using cached shader: {}", cache_file.string());
				return cached;
			}
		}

		Microsoft::WRL::ComPtr<ID3DBlob> code;
		Microsoft::WRL::ComPtr<ID3DBlob> errors;

		// D3DCompileFromFile() produces same output as fxc.exe
		const HRESULT hr = D3DCompileFromFile(
		  source_file.c_str(),
		  nullptr,
		  D3D_COMPILE_STANDARD_FILE_INCLUDE,
		  entry.data(),
		  target.data(),
		  flags,
		  0,
		  code.GetAddressOf(),
		  errors.GetAddressOf());

		if (FAILED(hr))
		{
			std::string message = std::format(
			  "Failed to compile '{}' {} ({}): HRESULT 0x{:08X}", source_file.string(), entry, target, static_cast<u32>(hr));
			if (errors)
				message += std::format(
				  "\n{}", std::string_view{static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()});
			return std::unexpected(std::move(message));
		}

		// The input signature (needed by CreateInputLayout) stays; debug, reflection and private data go.
		Microsoft::WRL::ComPtr<ID3DBlob> stripped;
		if (SUCCEEDED(D3DStripShader(
			  code->GetBufferPointer(),
			  code->GetBufferSize(),
			  D3DCOMPILER_STRIP_REFLECTION_DATA | D3DCOMPILER_STRIP_DEBUG_INFO | D3DCOMPILER_STRIP_TEST_BLOBS
				| D3DCOMPILER_STRIP_PRIVATE_DATA,
			  stripped.GetAddressOf())))
			code = std::move(stripped);

		const auto*     data = static_cast<const u8*>(code->GetBufferPointer());
		std::vector<u8> bytes(data, data + code->GetBufferSize());

		std::ofstream out(cache_file, std::ios::binary | std::ios::trunc);
		if (out)
			out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

		if (not out)
			log::println("Failed to write shader cache '{}'", cache_file.string());
		else
			log::println("Compiled shader '{}' to '{}'", source_file.string(), cache_file.string());

		return bytes;
	}

} // namespace deckard::d3d11
