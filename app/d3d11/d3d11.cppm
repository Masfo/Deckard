module;
#include <windows.h>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

export module deckard.d3d11;

export import :shaders;

import std;
import deckard.log;
import deckard.types;
import deckard.colors;
import deckard.image;
import deckard.matrix;
import deckard.mesh;
import deckard.vec;
import deckard.vulkan.common;
import deckard.vulkan.light;

namespace fs = std::filesystem;

namespace deckard::d3d11
{
	using Microsoft::WRL::ComPtr;

	using vulkan::light;
	using vulkan::max_batch_vertices;
	using vulkan::mesh;
	using vulkan::mesh_draw;
	using vulkan::mesh_id;
	using vulkan::mesh_vertex;
	using vulkan::texture_id;
	using vulkan::vertex2d;

	static_assert(std::is_standard_layout_v<vertex2d>);
	static_assert(std::is_standard_layout_v<mesh_vertex>);

	constexpr u32 max_texture_count = 4096;
	constexpr u32 max_mesh_count    = 4096;

	struct scene_constants
	{
		matrix::mat4 view_projection;
		vec::vec4    light_position_intensity;
		vec::vec4    light_color_radius;
	};

	struct object_constants
	{
		matrix::mat4             model;
		std::array<vec::vec4, 3> normal; // columns of the inverse-transpose of the model matrix
		vec::vec4                color;  // RGB tint, W emissive strength
	};

	struct batch_constants
	{
		vec::vec2 scale;
		vec::vec2 padding;
	};

	static_assert(sizeof(matrix::mat4) == 64);
	static_assert(sizeof(scene_constants) == 96);
	static_assert(sizeof(object_constants) == 128);
	static_assert(sizeof(batch_constants) == 16);

	struct texture_batch
	{
		u32 id{};
		u32 first_vertex{};
		u32 vertex_count{};
	};

	struct mesh_resource
	{
		ComPtr<ID3D11Buffer> vertex;
		ComPtr<ID3D11Buffer> index;
		u32                  index_count{0};
	};

	[[nodiscard]] std::string hresult_message(std::string_view what, HRESULT hr)
	{
		return std::format("{}: HRESULT 0x{:08X}", what, static_cast<u32>(hr));
	}

	export class context
	{
	private:
		ComPtr<ID3D11Device>           m_device;
		ComPtr<ID3D11DeviceContext>    m_immediate;
		ComPtr<IDXGISwapChain1>        m_swapchain;
		ComPtr<ID3D11RenderTargetView> m_render_target;
		ComPtr<ID3D11Texture2D>        m_depth_texture;
		ComPtr<ID3D11DepthStencilView> m_depth_view;

		ComPtr<ID3D11VertexShader> m_vs_2d;
		ComPtr<ID3D11PixelShader>  m_ps_2d;
		ComPtr<ID3D11InputLayout>  m_layout_2d;
		ComPtr<ID3D11Buffer>       m_batch_vertices;
		ComPtr<ID3D11Buffer>       m_batch_constants;

		ComPtr<ID3D11VertexShader> m_vs_mesh;
		ComPtr<ID3D11PixelShader>  m_ps_mesh;
		ComPtr<ID3D11InputLayout>  m_layout_mesh;
		ComPtr<ID3D11Buffer>       m_scene_constants;
		ComPtr<ID3D11Buffer>       m_object_constants;

		ComPtr<ID3D11BlendState>        m_blend_alpha;
		ComPtr<ID3D11BlendState>        m_blend_opaque;
		ComPtr<ID3D11RasterizerState>   m_rasterizer;
		ComPtr<ID3D11DepthStencilState> m_depth_on;
		ComPtr<ID3D11DepthStencilState> m_depth_off;
		ComPtr<ID3D11SamplerState>      m_sampler;

		std::vector<ComPtr<ID3D11ShaderResourceView>> m_textures;
		std::vector<mesh_resource>                    m_meshes;
		std::vector<texture_batch>                    m_texture_batches;
		texture_id                                    m_white_texture{};

		light m_scene_light{
		  .position = {-2.0f, 4.0f, 3.0f}, .color = {1.0f, 0.95f, 0.85f}, .intensity = 2.5f, .radius = 10.0f};

		D3D_FEATURE_LEVEL m_feature_level{};
		HWND              m_hwnd{nullptr};
		u32               m_width{0};
		u32               m_height{0};
		bool              m_vsync{true};

		std::expected<void, std::string> initialize_device()
		{
			constexpr std::array levels{D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};

			auto create = [&](UINT flags)
			{
				return D3D11CreateDevice(
				  nullptr,
				  D3D_DRIVER_TYPE_HARDWARE,
				  nullptr,
				  flags,
				  levels.data(),
				  static_cast<UINT>(levels.size()),
				  D3D11_SDK_VERSION,
				  m_device.ReleaseAndGetAddressOf(),
				  &m_feature_level,
				  m_immediate.ReleaseAndGetAddressOf());
			};

			UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
			flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

			HRESULT hr = create(flags);

			// The debug layer is an optional Windows feature; retry without it.
			if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING)
				hr = create(flags & ~static_cast<UINT>(D3D11_CREATE_DEVICE_DEBUG));

			if (FAILED(hr))
				return std::unexpected(hresult_message("D3D11CreateDevice failed", hr));

			log::println("D3D11 feature level: {}.{}",
						 (static_cast<u32>(m_feature_level) >> 12) & 0xF,
						 (static_cast<u32>(m_feature_level) >> 8) & 0xF);

			return {};
		}

		std::expected<void, std::string> initialize_swapchain()
		{
			ComPtr<IDXGIDevice> dxgi_device;
			if (auto hr = m_device.As(&dxgi_device); FAILED(hr))
				return std::unexpected(hresult_message("Failed to get IDXGIDevice", hr));

			ComPtr<IDXGIAdapter> adapter;
			if (auto hr = dxgi_device->GetAdapter(adapter.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to get IDXGIAdapter", hr));

			ComPtr<IDXGIFactory2> factory;
			if (auto hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())); FAILED(hr))
				return std::unexpected(hresult_message("Failed to get IDXGIFactory2", hr));

			DXGI_SWAP_CHAIN_DESC1 desc{};
			desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
			desc.SampleDesc.Count = 1;
			desc.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			desc.BufferCount      = 2;
			desc.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			desc.AlphaMode        = DXGI_ALPHA_MODE_IGNORE;

			// width and height 0: taken from the window's client area
			if (auto hr = factory->CreateSwapChainForHwnd(
				  m_device.Get(), m_hwnd, &desc, nullptr, nullptr, m_swapchain.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("CreateSwapChainForHwnd failed", hr));

			// the application handles fullscreen itself
			factory->MakeWindowAssociation(m_hwnd, DXGI_MWA_NO_ALT_ENTER);

			return {};
		}

		std::expected<void, std::string> initialize_targets()
		{
			ComPtr<ID3D11Texture2D> backbuffer;
			if (auto hr = m_swapchain->GetBuffer(0, IID_PPV_ARGS(backbuffer.GetAddressOf())); FAILED(hr))
				return std::unexpected(hresult_message("Failed to get swapchain buffer", hr));

			if (auto hr = m_device->CreateRenderTargetView(backbuffer.Get(), nullptr, m_render_target.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("CreateRenderTargetView failed", hr));

			D3D11_TEXTURE2D_DESC desc{};
			backbuffer->GetDesc(&desc);
			m_width  = desc.Width;
			m_height = desc.Height;

			desc.Format         = DXGI_FORMAT_D32_FLOAT;
			desc.BindFlags      = D3D11_BIND_DEPTH_STENCIL;
			desc.MipLevels      = 1;
			desc.ArraySize      = 1;
			desc.SampleDesc     = {1, 0};
			desc.Usage          = D3D11_USAGE_DEFAULT;
			desc.CPUAccessFlags = 0;
			desc.MiscFlags      = 0;

			if (auto hr = m_device->CreateTexture2D(&desc, nullptr, m_depth_texture.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create depth texture", hr));

			if (auto hr = m_device->CreateDepthStencilView(m_depth_texture.Get(), nullptr, m_depth_view.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("CreateDepthStencilView failed", hr));

			return {};
		}

		void deinitialize_targets()
		{
			if (m_immediate)
				m_immediate->OMSetRenderTargets(0, nullptr, nullptr);

			m_depth_view.Reset();
			m_depth_texture.Reset();
			m_render_target.Reset();
		}

		std::expected<void, std::string> initialize_states()
		{
			D3D11_BLEND_DESC blend{};
			blend.RenderTarget[0].BlendEnable           = TRUE;
			blend.RenderTarget[0].SrcBlend              = D3D11_BLEND_SRC_ALPHA;
			blend.RenderTarget[0].DestBlend             = D3D11_BLEND_INV_SRC_ALPHA;
			blend.RenderTarget[0].BlendOp               = D3D11_BLEND_OP_ADD;
			blend.RenderTarget[0].SrcBlendAlpha         = D3D11_BLEND_ONE;
			blend.RenderTarget[0].DestBlendAlpha        = D3D11_BLEND_INV_SRC_ALPHA;
			blend.RenderTarget[0].BlendOpAlpha          = D3D11_BLEND_OP_ADD;
			blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			if (auto hr = m_device->CreateBlendState(&blend, m_blend_alpha.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create alpha blend state", hr));

			blend.RenderTarget[0].BlendEnable = FALSE;
			if (auto hr = m_device->CreateBlendState(&blend, m_blend_opaque.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create opaque blend state", hr));

			D3D11_RASTERIZER_DESC rasterizer{};
			rasterizer.FillMode        = D3D11_FILL_SOLID;
			rasterizer.CullMode        = D3D11_CULL_NONE;
			rasterizer.DepthClipEnable = TRUE;
			if (auto hr = m_device->CreateRasterizerState(&rasterizer, m_rasterizer.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create rasterizer state", hr));

			D3D11_DEPTH_STENCIL_DESC depth{};
			depth.DepthEnable    = TRUE;
			depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			depth.DepthFunc      = D3D11_COMPARISON_LESS;
			if (auto hr = m_device->CreateDepthStencilState(&depth, m_depth_on.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create depth state", hr));

			depth.DepthEnable    = FALSE;
			depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
			if (auto hr = m_device->CreateDepthStencilState(&depth, m_depth_off.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create overlay depth state", hr));

			D3D11_SAMPLER_DESC sampler{};
			sampler.Filter         = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
			sampler.AddressU       = D3D11_TEXTURE_ADDRESS_CLAMP;
			sampler.AddressV       = D3D11_TEXTURE_ADDRESS_CLAMP;
			sampler.AddressW       = D3D11_TEXTURE_ADDRESS_CLAMP;
			sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
			sampler.MaxLOD         = D3D11_FLOAT32_MAX;
			if (auto hr = m_device->CreateSamplerState(&sampler, m_sampler.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create sampler state", hr));

			return {};
		}

		std::expected<ComPtr<ID3D11Buffer>, std::string> create_buffer(
		  u32 size, D3D11_BIND_FLAG bind, D3D11_USAGE usage, u32 cpu_access, const void* data, std::string_view what)
		{
			D3D11_BUFFER_DESC desc{};
			desc.ByteWidth      = size;
			desc.Usage          = usage;
			desc.BindFlags      = bind;
			desc.CPUAccessFlags = cpu_access;

			const D3D11_SUBRESOURCE_DATA initial{data, 0, 0};

			ComPtr<ID3D11Buffer> buffer;
			if (auto hr = m_device->CreateBuffer(&desc, data != nullptr ? &initial : nullptr, buffer.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message(std::format("Failed to create {} buffer", what), hr));

			return buffer;
		}

		std::expected<void, std::string> initialize_renderer2d()
		{
			const auto shader_dir = fs::current_path() / "shaders" / "d3d11";

			auto vertex = compile_hlsl(shader_dir / "batch2d.hlsl", "vs_main", "vs_5_0");
			if (not vertex)
				return std::unexpected(std::move(vertex.error()));

			auto pixel = compile_hlsl(shader_dir / "batch2d.hlsl", "ps_main", "ps_5_0");
			if (not pixel)
				return std::unexpected(std::move(pixel.error()));

			if (auto hr = m_device->CreateVertexShader(vertex->data(), vertex->size(), nullptr, m_vs_2d.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create 2D vertex shader", hr));

			if (auto hr = m_device->CreatePixelShader(pixel->data(), pixel->size(), nullptr, m_ps_2d.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create 2D pixel shader", hr));

			const std::array<D3D11_INPUT_ELEMENT_DESC, 3> layout{{
			  {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(vertex2d, v), D3D11_INPUT_PER_VERTEX_DATA, 0},
			  {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(vertex2d, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
			  {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(vertex2d, rgba), D3D11_INPUT_PER_VERTEX_DATA, 0},
			}};
			if (auto hr = m_device->CreateInputLayout(
				  layout.data(),
				  static_cast<UINT>(layout.size()),
				  vertex->data(),
				  vertex->size(),
				  m_layout_2d.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create 2D input layout", hr));

			auto vertices = create_buffer(
			  static_cast<u32>(max_batch_vertices * sizeof(vertex2d)),
			  D3D11_BIND_VERTEX_BUFFER,
			  D3D11_USAGE_DYNAMIC,
			  D3D11_CPU_ACCESS_WRITE,
			  nullptr,
			  "2D batch");
			if (not vertices)
				return std::unexpected(std::move(vertices.error()));
			m_batch_vertices = std::move(*vertices);

			auto constants = create_buffer(
			  sizeof(batch_constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DEFAULT, 0, nullptr, "2D constant");
			if (not constants)
				return std::unexpected(std::move(constants.error()));
			m_batch_constants = std::move(*constants);

			return {};
		}

		std::expected<void, std::string> initialize_renderer3d()
		{
			const auto shader_dir = fs::current_path() / "shaders" / "d3d11";

			auto vertex = compile_hlsl(shader_dir / "mesh.hlsl", "vs_main", "vs_5_0");
			if (not vertex)
				return std::unexpected(std::move(vertex.error()));

			auto pixel = compile_hlsl(shader_dir / "mesh.hlsl", "ps_main", "ps_5_0");
			if (not pixel)
				return std::unexpected(std::move(pixel.error()));

			if (auto hr = m_device->CreateVertexShader(vertex->data(), vertex->size(), nullptr, m_vs_mesh.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create mesh vertex shader", hr));

			if (auto hr = m_device->CreatePixelShader(pixel->data(), pixel->size(), nullptr, m_ps_mesh.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create mesh pixel shader", hr));

			const std::array<D3D11_INPUT_ELEMENT_DESC, 3> layout{{
			  {"POSITION",
			   0,
			   DXGI_FORMAT_R32G32B32_FLOAT,
			   0,
			   offsetof(mesh_vertex, position),
			   D3D11_INPUT_PER_VERTEX_DATA,
			   0},
			  {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(mesh_vertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
			  {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(mesh_vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
			}};
			if (auto hr = m_device->CreateInputLayout(
				  layout.data(),
				  static_cast<UINT>(layout.size()),
				  vertex->data(),
				  vertex->size(),
				  m_layout_mesh.GetAddressOf());
				FAILED(hr))
				return std::unexpected(hresult_message("Failed to create mesh input layout", hr));

			auto scene = create_buffer(
			  sizeof(scene_constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DEFAULT, 0, nullptr, "scene constant");
			if (not scene)
				return std::unexpected(std::move(scene.error()));
			m_scene_constants = std::move(*scene);

			auto object = create_buffer(
			  sizeof(object_constants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DEFAULT, 0, nullptr, "object constant");
			if (not object)
				return std::unexpected(std::move(object.error()));
			m_object_constants = std::move(*object);

			return {};
		}

		std::expected<void, std::string> initialize_white_texture()
		{
			image_rgba white{1, 1};
			white.at(0, 0) = rgba<u8>{255, 255, 255, 255};

			auto texture = upload_image(white);
			if (not texture)
				return std::unexpected(std::move(texture.error()));

			m_white_texture = *texture;
			return {};
		}

		[[nodiscard]] ID3D11ShaderResourceView* find_texture(texture_id id) const noexcept
		{
			return id.value < m_textures.size() ? m_textures[id.value].Get() : nullptr;
		}

		[[nodiscard]] const mesh_resource* find_mesh(mesh_id id) const noexcept
		{
			return id.value < m_meshes.size() ? &m_meshes[id.value] : nullptr;
		}

		void draw_meshes(std::span<const mesh_draw> meshes, const matrix::mat4& view_projection)
		{
			if (meshes.empty())
				return;

			const scene_constants scene{
			  view_projection,
			  {m_scene_light.position, m_scene_light.intensity},
			  {m_scene_light.color, m_scene_light.radius},
			};
			m_immediate->UpdateSubresource(m_scene_constants.Get(), 0, nullptr, &scene, 0, 0);

			const std::array<ID3D11Buffer*, 2> constants{m_scene_constants.Get(), m_object_constants.Get()};

			m_immediate->IASetInputLayout(m_layout_mesh.Get());
			m_immediate->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			m_immediate->VSSetShader(m_vs_mesh.Get(), nullptr, 0);
			m_immediate->PSSetShader(m_ps_mesh.Get(), nullptr, 0);
			m_immediate->VSSetConstantBuffers(0, static_cast<UINT>(constants.size()), constants.data());
			m_immediate->PSSetConstantBuffers(0, static_cast<UINT>(constants.size()), constants.data());
			m_immediate->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
			m_immediate->OMSetBlendState(m_blend_opaque.Get(), nullptr, 0xFFFF'FFFF);

			for (const auto& item : meshes)
			{
				const auto* resource = find_mesh(item.id);
				if (resource == nullptr or resource->index_count == 0)
					continue;

				auto* texture = find_texture(item.texture ? item.texture : m_white_texture);
				if (texture == nullptr)
					continue;

				// Emissive markers skip depth testing so they stay visible behind geometry.
				m_immediate->OMSetDepthStencilState(item.emissive > 0.0f ? m_depth_off.Get() : m_depth_on.Get(), 0);

				const object_constants object{
				  item.model, item.normal, {item.color.r, item.color.g, item.color.b, item.emissive}};
				m_immediate->UpdateSubresource(m_object_constants.Get(), 0, nullptr, &object, 0, 0);

				const u32 stride = sizeof(mesh_vertex);
				const u32 offset = 0;
				m_immediate->IASetVertexBuffers(0, 1, resource->vertex.GetAddressOf(), &stride, &offset);
				m_immediate->IASetIndexBuffer(resource->index.Get(), DXGI_FORMAT_R32_UINT, 0);
				m_immediate->PSSetShaderResources(0, 1, &texture);
				m_immediate->DrawIndexed(resource->index_count, 0, 0);
			}
		}

		void draw_batch(std::span<const vertex2d> batch)
		{
			u32 count = static_cast<u32>(std::min<std::size_t>(batch.size(), max_batch_vertices));
			count -= count % 3;
			if (count == 0)
				return;

			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (FAILED(m_immediate->Map(m_batch_vertices.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
				return;
			std::memcpy(mapped.pData, batch.data(), count * sizeof(vertex2d));
			m_immediate->Unmap(m_batch_vertices.Get(), 0);

			// consecutive triangles sharing a texture are drawn together
			m_texture_batches.clear();
			for (u32 first = 0; first < count;)
			{
				const u32 id  = batch[first].texture_id;
				u32       end = first + 3;
				while (end < count and batch[end].texture_id == id)
					end += 3;
				m_texture_batches.push_back({id, first, end - first});
				first = end;
			}

			const batch_constants constants{
			  {2.0f / static_cast<f32>(m_width), 2.0f / static_cast<f32>(m_height)}, {0.0f, 0.0f}};
			m_immediate->UpdateSubresource(m_batch_constants.Get(), 0, nullptr, &constants, 0, 0);

			const UINT stride = sizeof(vertex2d);
			const UINT offset = 0;
			m_immediate->IASetInputLayout(m_layout_2d.Get());
			m_immediate->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			m_immediate->IASetVertexBuffers(0, 1, m_batch_vertices.GetAddressOf(), &stride, &offset);
			m_immediate->VSSetShader(m_vs_2d.Get(), nullptr, 0);
			m_immediate->PSSetShader(m_ps_2d.Get(), nullptr, 0);
			m_immediate->VSSetConstantBuffers(0, 1, m_batch_constants.GetAddressOf());
			m_immediate->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
			m_immediate->OMSetBlendState(m_blend_alpha.Get(), nullptr, 0xFFFF'FFFF);
			m_immediate->OMSetDepthStencilState(m_depth_off.Get(), 0);

			for (const auto& texture_batch : m_texture_batches)
			{
				auto* texture = find_texture(texture_id{texture_batch.id});
				if (texture == nullptr)
					continue;

				m_immediate->PSSetShaderResources(0, 1, &texture);
				m_immediate->Draw(texture_batch.vertex_count, texture_batch.first_vertex);
			}
		}

		[[nodiscard]] bool render_scene(std::span<const vertex2d> batch, std::span<const mesh_draw> meshes,
										rgb<f32> clear_rgb, const matrix::mat4& view_projection)
		{
			if (not m_render_target or m_width == 0 or m_height == 0)
				return false;

			const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<f32>(m_width), static_cast<f32>(m_height), 0.0f, 1.0f};
			const vec::vec4      clear{clear_rgb.r, clear_rgb.g, clear_rgb.b, 1.0f};

			m_immediate->OMSetRenderTargets(1, m_render_target.GetAddressOf(), m_depth_view.Get());
			m_immediate->RSSetViewports(1, &viewport);
			m_immediate->RSSetState(m_rasterizer.Get());
			m_immediate->ClearRenderTargetView(m_render_target.Get(), &clear.x);
			m_immediate->ClearDepthStencilView(m_depth_view.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

			draw_meshes(meshes, view_projection);
			draw_batch(batch);
			return true;
		}

		[[nodiscard]] bool present()
		{
			const auto hr = m_swapchain->Present(m_vsync ? 1 : 0, 0);
			if (hr == DXGI_ERROR_DEVICE_REMOVED)
			{
				log::println("D3D11: {}", hresult_message("device removed", m_device->GetDeviceRemovedReason()));
				return false;
			}

			if (FAILED(hr))
			{
				log::println("D3D11: {}", hresult_message("Present failed", hr));
				return false;
			}

			return true;
		}

	public:
		void set_vsync(bool enabled) noexcept { m_vsync = enabled; }

		void set_light(const light& source) noexcept { m_scene_light = source; }

		[[nodiscard]] const light& get_light() const noexcept { return m_scene_light; }

		[[nodiscard]] texture_id default_texture() const noexcept { return m_white_texture; }

		[[nodiscard]] ID3D11Device* device() const noexcept { return m_device.Get(); }

		[[nodiscard]] ID3D11DeviceContext* immediate_context() const noexcept { return m_immediate.Get(); }

		std::expected<void, std::string> initialize(HWND hwnd)
		{
			m_hwnd = hwnd;

			auto result
			  = initialize_device()
				  .and_then([this] { return initialize_swapchain(); })
				  .and_then([this] { return initialize_targets(); })
				  .and_then([this] { return initialize_states(); })
				  .and_then([this] { return initialize_renderer2d(); })
				  .and_then([this] { return initialize_renderer3d(); })
				  .and_then([this] { return initialize_white_texture(); });

			if (not result)
				deinitialize();

			return result;
		}

		void deinitialize()
		{
			if (m_immediate)
			{
				m_immediate->ClearState();
				m_immediate->Flush();
			}

			m_meshes.clear();
			m_textures.clear();
			m_texture_batches.clear();
			m_white_texture = {};

			m_sampler.Reset();
			m_depth_off.Reset();
			m_depth_on.Reset();
			m_rasterizer.Reset();
			m_blend_opaque.Reset();
			m_blend_alpha.Reset();

			m_object_constants.Reset();
			m_scene_constants.Reset();
			m_layout_mesh.Reset();
			m_ps_mesh.Reset();
			m_vs_mesh.Reset();

			m_batch_constants.Reset();
			m_batch_vertices.Reset();
			m_layout_2d.Reset();
			m_ps_2d.Reset();
			m_vs_2d.Reset();

			deinitialize_targets();
			m_swapchain.Reset();
			m_immediate.Reset();
			m_device.Reset();
			m_hwnd   = nullptr;
			m_width  = 0;
			m_height = 0;
		}

		std::expected<void, std::string> resize()
		{
			if (not m_swapchain)
				return std::unexpected("D3D11 context is not initialized");

			// all references to the back buffer must be gone before ResizeBuffers
			deinitialize_targets();

			if (auto hr = m_swapchain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0); FAILED(hr))
				return std::unexpected(hresult_message("ResizeBuffers failed", hr));

			return initialize_targets();
		}

		[[nodiscard]] bool draw(std::span<const vertex2d> batch, std::span<const mesh_draw> meshes, rgb<f32> clear_rgb,
								const matrix::mat4& view_projection)
		{
			if (not render_scene(batch, meshes, clear_rgb, view_projection))
				return false;

			return present();
		}

		[[nodiscard]] std::expected<image_rgb, std::string> screenshot(
		  std::span<const vertex2d> batch, std::span<const mesh_draw> meshes, rgb<f32> clear_rgb,
		  const matrix::mat4& view_projection)
		{
			if (not m_swapchain)
				return std::unexpected("D3D11 swapchain must be initialized before taking a screenshot");

			if (m_width == 0 or m_height == 0 or m_width > image_rgb::MAX_WIDTH or m_height > image_rgb::MAX_HEIGHT)
				return std::unexpected("Swapchain extent is not supported for an RGB screenshot");

			if (not render_scene(batch, meshes, clear_rgb, view_projection))
				return std::unexpected("Failed to render frame for D3D11 screenshot");

			// the back buffer is undefined after Present, so read it back first
			ComPtr<ID3D11Texture2D> backbuffer;
			if (auto hr = m_swapchain->GetBuffer(0, IID_PPV_ARGS(backbuffer.GetAddressOf())); FAILED(hr))
				return std::unexpected(hresult_message("Failed to get swapchain buffer", hr));

			D3D11_TEXTURE2D_DESC desc{};
			backbuffer->GetDesc(&desc);
			desc.Usage          = D3D11_USAGE_STAGING;
			desc.BindFlags      = 0;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			desc.MiscFlags      = 0;

			ComPtr<ID3D11Texture2D> staging;
			if (auto hr = m_device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create screenshot staging texture", hr));

			m_immediate->CopyResource(staging.Get(), backbuffer.Get());

			D3D11_MAPPED_SUBRESOURCE mapped{};
			if (auto hr = m_immediate->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped); FAILED(hr))
				return std::unexpected(hresult_message("Failed to map screenshot staging texture", hr));

			image_rgb image{m_width, m_height};
			auto      output = image.data();
			for (u32 y = 0; y < m_height; ++y)
			{
				const auto* row = static_cast<const u8*>(mapped.pData) + std::size_t{y} * mapped.RowPitch;
				for (u32 x = 0; x < m_width; ++x)
				{
					auto& pixel = output[std::size_t{y} * m_width + x];
					pixel.r     = row[x * 4 + 2]; // B8G8R8A8
					pixel.g     = row[x * 4 + 1];
					pixel.b     = row[x * 4 + 0];
				}
			}
			m_immediate->Unmap(staging.Get(), 0);

			_ = present();
			return image;
		}

		[[nodiscard]] std::expected<texture_id, std::string> upload_image(const image_rgba& image)
		{
			if (not m_device)
				return std::unexpected("D3D11 device must be initialized before uploading textures");

			const auto pixels = image.raw_data();
			if (pixels.empty())
				return std::unexpected("Image data must not be empty");

			const u32 width  = image.width();
			const u32 height = image.height();
			if (width == 0 or height == 0)
				return std::unexpected("Image dimensions must not be zero");

			if (pixels.size_bytes() != std::size_t{width} * height * 4)
				return std::unexpected("Image data size does not match width * height * 4");

			if (m_textures.size() >= max_texture_count)
				return std::unexpected("Texture table is full");

			D3D11_TEXTURE2D_DESC desc{};
			desc.Width      = width;
			desc.Height     = height;
			desc.MipLevels  = 1;
			desc.ArraySize  = 1;
			desc.Format     = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.SampleDesc = {1, 0};
			desc.Usage      = D3D11_USAGE_IMMUTABLE;
			desc.BindFlags  = D3D11_BIND_SHADER_RESOURCE;

			const D3D11_SUBRESOURCE_DATA initial{pixels.data(), width * 4, 0};

			ComPtr<ID3D11Texture2D> texture;
			if (auto hr = m_device->CreateTexture2D(&desc, &initial, texture.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create texture", hr));

			ComPtr<ID3D11ShaderResourceView> view;
			if (auto hr = m_device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf()); FAILED(hr))
				return std::unexpected(hresult_message("Failed to create texture view", hr));

			m_textures.push_back(std::move(view));
			return texture_id{static_cast<u32>(m_textures.size() - 1)};
		}

		[[nodiscard]] std::expected<texture_id, std::string> load_texture(const fs::path& path)
		{
			auto image = deckard::image::load_png(path);
			if (not image)
				return std::unexpected(image.error());
			return upload_image(*image);
		}

		[[nodiscard]] std::expected<mesh_id, std::string> upload_mesh(const mesh& source)
		{
			if (not m_device)
				return std::unexpected("D3D11 device must be initialized before uploading meshes");
			if (source.empty())
				return std::unexpected("Mesh must contain both vertices and indices");
			if (source.vertices.size() * sizeof(mesh_vertex) > std::numeric_limits<u32>::max()
				or source.indices.size() * sizeof(u32) > std::numeric_limits<u32>::max())
				return std::unexpected("Mesh has too many vertices or indices");
			if (std::ranges::any_of(source.indices, [&](u32 index) { return index >= source.vertices.size(); }))
				return std::unexpected("Mesh index references a vertex outside the vertex array");
			if (m_meshes.size() >= max_mesh_count)
				return std::unexpected("Mesh table is full");

			mesh_resource resource{};

			auto vertex = create_buffer(
			  static_cast<u32>(source.vertices.size() * sizeof(mesh_vertex)),
			  D3D11_BIND_VERTEX_BUFFER,
			  D3D11_USAGE_IMMUTABLE,
			  0,
			  source.vertices.data(),
			  "mesh vertex");
			if (not vertex)
				return std::unexpected(std::move(vertex.error()));
			resource.vertex = std::move(*vertex);

			auto index = create_buffer(
			  static_cast<u32>(source.indices.size() * sizeof(u32)),
			  D3D11_BIND_INDEX_BUFFER,
			  D3D11_USAGE_IMMUTABLE,
			  0,
			  source.indices.data(),
			  "mesh index");
			if (not index)
				return std::unexpected(std::move(index.error()));
			resource.index       = std::move(*index);
			resource.index_count = static_cast<u32>(source.indices.size());

			m_meshes.push_back(std::move(resource));
			return mesh_id{static_cast<u32>(m_meshes.size() - 1)};
		}
	};

} // namespace deckard::d3d11
