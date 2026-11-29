#include <windows.h>
#include <Commctrl.h>
#include <intrin.h>
#include <time.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <winver.h>
#include <wrl/client.h>
#include "GameInput.h"

#include <cstddef>
#include <version>

import std;
import deckard;
import deckard.app;
import deckard.types;
import deckard.helpers;
import deckard.views;
import deckard.math;
import deckard.math.utils;
import deckard.timers;
import deckard.vec;
import deckard.vulkan;
import deckard.geometry;
import deckard.cpuid;

#ifndef _DEBUG
import window;
#endif

using namespace deckard;
using namespace deckard::literals;

// using namespace std::string_literals;
namespace fs = std::filesystem;
using namespace std::string_view_literals;
using namespace std::string_literals;
using namespace std::chrono_literals;

using namespace deckard::vec;

void destroy() noexcept { log::println("destroy() called"); }



/*
class Entity {
public:
	void update_physics(float fixed_dt) noexcept {
		// 1. Save state before modifying
		prev_position_ = curr_position_;

		// 2. Advance state for the new tick
		curr_position_.x += velocity_.x * fixed_dt;
		curr_position_.y += velocity_.y * fixed_dt;
	}

	// Called during the variable rendering phase
	[[nodiscard]] Vec2 get_render_position(float alpha) const noexcept {
		return prev_position_.lerp(curr_position_, alpha);
	}

	void set_velocity(Vec2 v) noexcept { velocity_ = v; }

private:
	Vec2 prev_position_{};
	Vec2 curr_position_{};
	Vec2 velocity_{50.0f, 0.0f}; // 50 units/sec
};
*/

struct grid_cell
{
	u32            x{};
	u32            y{};
	constexpr bool operator==(const grid_cell&) const noexcept = default;
};

struct grid_layout
{
	f32         origin_x{50.0f};
	f32         origin_y{50.0f};
	f32         margin{5.0f};
	u16         block_size{50};
	extent<u16> grid{8, 8};

	std::vector<u8> blocked{};

	[[nodiscard]] constexpr usize index(grid_cell c) const noexcept { return static_cast<usize>(c.y) * grid.width + c.x; }

	[[nodiscard]] bool is_blocked(grid_cell c) const noexcept { return not blocked.empty() and blocked[index(c)] != 0; }

	void generate_obstacles(usize count, std::span<const grid_cell> reserved, std::mt19937& rng)
	{
		blocked.assign(static_cast<usize>(grid.width) * grid.height, 0);

		std::vector<grid_cell> candidates;
		for (u32 y = 0; y < grid.height; ++y)
			for (u32 x = 0; x < grid.width; ++x)
				if (const grid_cell c{x, y}; std::ranges::find(reserved, c) == reserved.end())
					candidates.push_back(c);

		std::ranges::shuffle(candidates, rng);

		for (const grid_cell c : candidates | std::views::take(count))
			blocked[index(c)] = 1;
	}

	[[nodiscard]] constexpr f32 stride() const noexcept { return static_cast<f32>(block_size) + margin; }

	[[nodiscard]] constexpr vec2 cell_pos(grid_cell c) const noexcept
	{
		return {origin_x + static_cast<f32>(c.x) * stride(), origin_y + static_cast<f32>(c.y) * stride()};
	}

	[[nodiscard]] constexpr std::optional<grid_cell> nearest_cell(f32 px, f32 py) const noexcept
	{
		const f32 half = margin * 0.5f;
		const f32 lx   = px - origin_x + half;
		const f32 ly   = py - origin_y + half;

		if (lx < 0.0f or ly < 0.0f)
			return std::nullopt;

		const f32 s  = stride();
		const u32 cx = static_cast<u32>(lx / s);
		const u32 cy = static_cast<u32>(ly / s);

		if (cx >= grid.width or cy >= grid.height)
			return std::nullopt;

		return grid_cell{cx, cy};
	}
};

enum class direction : u8
{
	north,
	east,
	south,
	west
};

constexpr u32 min_route_len = 3; // manhattan distance, in cells
constexpr u32 max_route_len = 6;

struct entity
{
	enum class phase : u8
	{
		pausing,
		moving
	};

	vec2 position{0.0f, 0.0f};           // simulation position, no longer used for rendering
	vec2 size{50.0f, 50.0f};

	grid_cell              cell{};       // current cell
	grid_cell              start{};      // where the current/last route began
	std::vector<grid_cell> route{};      // kept after arrival so rendering can still sample it
	f32                    s{0.0f};      // eased distance along route, in tiles [0, route.size()]
	f32                    prev_s{0.0f}; // s at the previous logic tick
	direction              dir{direction::north};
	phase                  state{phase::pausing};
	f32                    timer{0.0f};
	f32                    pause_time{0.5f};
	f32                    speed{1.0f};
	rgb<u8>                color{0, 255, 255};
};

constexpr f32 move_duration = 1.0f;
constexpr f32 min_turn_time = 0.5f;
constexpr f32 max_turn_time = 2.0f;

// Turn to a random direction (90 degree steps) and pick a random pause length
inline void begin_pause(entity& e, std::mt19937& rng) noexcept
{
	e.dir        = static_cast<direction>(std::uniform_int_distribution<int>{0, 3}(rng));
	e.pause_time = std::uniform_real_distribution<f32>{min_turn_time, max_turn_time}(rng);
	e.state      = entity::phase::pausing;
}

[[nodiscard]] std::vector<grid_cell> make_route(grid_cell from, const grid_layout& layout, std::mt19937& rng)
{
	constexpr u32 unvisited = std::numeric_limits<u32>::max();

	const usize w = layout.grid.width;
	const usize h = layout.grid.height;

	std::vector<u32>      dist(w * h, unvisited);
	std::vector<usize>    parent(w * h, 0);
	std::queue<grid_cell> frontier;

	dist[layout.index(from)] = 0;
	frontier.push(from);

	struct offset
	{
		i32 dx;
		i32 dy;
	};

	constexpr std::array<offset, 4> dirs{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

	std::vector<grid_cell> reachable; // everything found within max_route_len steps

	while (not frontier.empty())
	{
		const grid_cell cur = frontier.front();
		frontier.pop();

		const u32 d = dist[layout.index(cur)];
		if (d >= max_route_len)
			continue;

		for (const auto [dx, dy] : dirs)
		{
			const i32 nx = static_cast<i32>(cur.x) + dx;
			const i32 ny = static_cast<i32>(cur.y) + dy;

			if (nx < 0 or ny < 0 or nx >= layout.grid.width or ny >= layout.grid.height)
				continue;

			const grid_cell n{static_cast<u32>(nx), static_cast<u32>(ny)};

			if (layout.is_blocked(n) or dist[layout.index(n)] != unvisited)
				continue;

			dist[layout.index(n)]   = d + 1;
			parent[layout.index(n)] = layout.index(cur);
			reachable.push_back(n);
			frontier.push(n);
		}
	}

	// prefer destinations at least min_route_len away, otherwise take anything reachable
	std::vector<grid_cell> farthest;
	std::ranges::copy_if(
	  reachable, std::back_inserter(farthest), [&](grid_cell c) { return dist[layout.index(c)] >= min_route_len; });

	const auto& pool = farthest.empty() ? reachable : farthest;
	if (pool.empty())
		return {}; // completely boxed in

	const grid_cell dest = pool[std::uniform_int_distribution<usize>{0, pool.size() - 1}(rng)];

	// walk the parent chain back to the start, then reverse
	std::vector<grid_cell> route;
	for (usize i = layout.index(dest); i != layout.index(from); i = parent[i])
		route.push_back({static_cast<u32>(i % w), static_cast<u32>(i / w)});

	std::ranges::reverse(route);
	return route;
}

[[nodiscard]] constexpr direction direction_between(grid_cell a, grid_cell b) noexcept
{
	if (b.x > a.x)
		return direction::east;
	if (b.x < a.x)
		return direction::west;
	if (b.y > a.y)
		return direction::south;
	return direction::north;
}

constexpr f32 tile_hue       = 60.0f; // yellow, matches the tile colour {255, 255, 0}
constexpr f32 tile_hue_guard = 30.0f; // excluded +/- degrees around it

// random hue in [0, 360) that stays clear of the tile hue
[[nodiscard]] f32 random_entity_hue(std::mt19937& rng)
{
	constexpr f32 lo    = tile_hue - tile_hue_guard;
	constexpr f32 width = tile_hue_guard * 2.0f;

	// sample from the allowed length, then skip over the excluded band
	f32 h = std::uniform_real_distribution<f32>{0.0f, 360.0f - width}(rng);
	if (h >= lo)
		h += width;

	return h;
}

constexpr usize entity_count = 4;

// one hue per entity, all clear of the tile hue and at least ~0.5 * (allowed span / N) apart
template<usize N>
[[nodiscard]] std::array<f32, N> distinct_hues(std::mt19937& rng)
{
	constexpr f32 width  = tile_hue_guard * 2.0f;
	constexpr f32 lo     = tile_hue - tile_hue_guard;
	constexpr f32 span   = 360.0f - width; // hues left after removing the guard band
	constexpr f32 slice  = span / static_cast<f32>(N);
	constexpr f32 jitter = slice * 0.25f;  // keeps neighbours >= slice / 2 apart

	// random rotation so the palette differs between runs
	const f32 rotation = std::uniform_real_distribution<f32>{0.0f, span}(rng);

	std::array<f32, N> hues{};
	for (usize i = 0; i < N; ++i)
	{
		const f32 centre = (static_cast<f32>(i) + 0.5f) * slice + rotation;
		const f32 j      = std::uniform_real_distribution<f32>{-jitter, jitter}(rng);

		// work in the compressed space (guard band removed), wrapping around
		f32 h = std::fmod(centre + j + span, span);

		// then skip over the excluded band
		if (h >= lo)
			h += width;

		hues[i] = h;
	}

	std::ranges::shuffle(hues, rng); // so speed doesn't correlate with hue order
	return hues;
}

[[nodiscard]] inline entity make_entity(const grid_layout& layout, grid_cell cell, f32 speed, f32 hue, std::mt19937& rng)
{
	const vec2 p = layout.cell_pos(cell);
	entity     e{.position = p, .cell = cell, .start = cell};
	e.speed = speed;
	e.color = to_rgb(hue, 1.0f, 1.0f);
	begin_pause(e, rng);
	return e;
}

struct route_sample
{
	vec2      pos;
	direction dir;
};

// position on the route after travelling `s` tiles; always axis-aligned within a leg
[[nodiscard]] route_sample sample_route(const entity& e, f32 s, const grid_layout& layout) noexcept
{
	if (e.route.empty())
		return {layout.cell_pos(e.cell), e.dir};

	const usize i    = std::min(static_cast<usize>(std::max(s, 0.0f)), e.route.size() - 1);
	const f32   frac = std::clamp(s - static_cast<f32>(i), 0.0f, 1.0f);

	const grid_cell a = (i == 0) ? e.start : e.route[i - 1];
	const grid_cell b = e.route[i];

	const vec2 from = layout.cell_pos(a);
	const vec2 to   = layout.cell_pos(b);

	return {{math::lerp(from.x, to.x, frac), math::lerp(from.y, to.y, frac)}, direction_between(a, b)};
}

void update_entity(entity& e, f32 delta, const grid_layout& layout, std::mt19937& rng)
{
	e.timer += delta;
	e.prev_s = e.s;

	if (e.state == entity::phase::pausing and e.timer >= e.pause_time)
	{
		e.timer -= e.pause_time;
		e.route = make_route(e.cell, layout, rng);

		if (e.route.empty())
		{
			begin_pause(e, rng);
		}
		else
		{
			e.start  = e.cell;
			e.s      = 0.0f;
			e.prev_s = 0.0f; // don't interpolate from the previous route's progress
			e.state  = entity::phase::moving;
		}
	}

	if (e.state == entity::phase::moving)
	{
		const f32 n         = static_cast<f32>(e.route.size());
		const f32 move_time = n / e.speed;
		const f32 t         = std::min(e.timer / move_time, 1.0f);

		e.s   = math::smootherstep(t) * n;
		e.dir = sample_route(e, e.s, layout).dir;

		if (e.timer >= move_time)
		{
			e.timer -= move_time;
			e.cell = e.route.back();
			e.s    = n; // route stays in place, rendering keeps sampling its end
			begin_pause(e, rng);
		}
	}

	e.position = sample_route(e, e.s, layout).pos;
}

void render_grid(deckard::app::render* r, const grid_layout& l, f32 mx, f32 my) noexcept
{
	const f32  stride  = l.stride();
	const f32  bs      = static_cast<f32>(l.block_size);
	const auto hovered = l.nearest_cell(mx, my);

	const f32 total_w = static_cast<f32>(l.grid.width) * stride + l.margin;
	const f32 total_h = static_cast<f32>(l.grid.height) * stride + l.margin;

	r->draw_sprite(l.origin_x - l.margin, l.origin_y - l.margin, {total_w, total_h}, {0, 0, 0});

	for (u32 y = 0; y < l.grid.height; ++y)
	{
		for (u32 x = 0; x < l.grid.width; ++x)
		{
			const grid_cell c{x, y};
			const auto [px, py] = l.cell_pos(c);
			const bool blocked  = l.is_blocked(c);

			if (hovered == c)
			{
				constexpr f32 pad       = 4.0f;
				const rgb<u8> highlight = blocked ? rgb<u8>{255, 64, 64} : rgb<u8>{255, 0, 255};
				r->draw_sprite(px - pad, py - pad, {bs + pad * 2.0f, bs + pad * 2.0f}, highlight);
			}

			r->draw_sprite(px, py, {bs, bs}, blocked ? rgb<u8>{60, 60, 60} : rgb<u8>{255, 255, 0});
		}
	}
}

void render_entity(deckard::app::render* render, const entity& e, const grid_layout& layout, f32 alpha) noexcept
{
	const vec2 pos = sample_route(e, std::lerp(e.prev_s, e.s, alpha), layout).pos;

	// 1px border: a larger sprite behind the body
	constexpr f32     border = 1.0f;
	constexpr rgb<u8> border_color{0, 0, 0};

	render->draw_sprite(pos.x - border, pos.y - border, {e.size.x + border * 2.0f, e.size.y + border * 2.0f}, border_color);

	render->draw_sprite(pos.x, pos.y, {e.size.x, e.size.y}, {e.color.r, e.color.g, e.color.b});

	// direction marker unchanged
	constexpr f32 m  = 12.0f;
	f32           mx = pos.x + (e.size.x - m) * 0.5f;
	f32           my = pos.y + (e.size.y - m) * 0.5f;

	switch (e.dir)
	{
		case direction::north: my = pos.y; break;
		case direction::south: my = pos.y + e.size.y - m; break;
		case direction::west: mx = pos.x; break;
		case direction::east: mx = pos.x + e.size.x - m; break;
	}

	render->draw_sprite(mx, my, {m, m}, {255, 255, 255});
}

void render_entities(
  deckard::app::render* render, std::span<const entity> entities, const grid_layout& layout, f32 alpha) noexcept
{
	for (const auto& e : entities)
		render_entity(render, e, layout, alpha);
}

vulkan::texture_id uv_test_texture{};
vulkan::texture_id mouse_texture{};
vulkan::mesh_id    demo_cube{};
vulkan::light      demo_light{};
constexpr f32      demo_cube_x{2.0f};
constexpr f32      light_orbit_radius{2.5f};
constexpr f32      light_orbit_height{1.5f};

struct world
{
	grid_layout           layout{};
	std::mt19937          rng{std::random_device{}()};
	std::array<entity, 4> entities{};
	f32                   alpha{0.0f};
};

[[nodiscard]] world make_world()
{
	constexpr std::array starts{grid_cell{0, 0}, grid_cell{4, 4}, grid_cell{7, 2}, grid_cell{2, 6}};
	static_assert(starts.size() == entity_count);

	world w;
	w.layout.generate_obstacles(12, starts, w.rng);

	const auto hues = distinct_hues<entity_count>(w.rng);

	w.entities = {
	  make_entity(w.layout, starts[0], 0.5f, hues[0], w.rng),
	  make_entity(w.layout, starts[1], 1.0f, hues[1], w.rng),
	  make_entity(w.layout, starts[2], 3.0f, hues[2], w.rng),
	  make_entity(w.layout, starts[3], 5.0f, hues[3], w.rng),
	};

	return w;
}

world g_world = make_world();

// simulation only, no renderer, no input polling
void update(world& w, f32 delta) noexcept
{
	for (auto& e : w.entities)
	{
		update_entity(e, delta, w.layout, w.rng);
	}
}

void render_world(deckard::app::render* r, const world& w, f32 mx, f32 my) noexcept
{
	render_grid(r, w.layout, mx, my);
	render_entities(r, w.entities, w.layout, w.alpha);
}

grid_layout  layout{};
std::mt19937 rng{std::random_device{}()};
Microsoft::WRL::ComPtr<GameInput::v4::IGameInput> game_input;

using gameinput_initialize_fn = HRESULT(WINAPI*)(REFIID, LPVOID*);

gameinput_initialize_fn gameinput_initialize = nullptr;

bool load_gameinput()
{
	constexpr std::array dlls = {L"GameInputRedist.dll", L"GameInput.dll"};

	for (const auto* dll : dlls)
	{
		// Keep the runtime loaded for the process lifetime: game_input releases its
		// COM vtable during static destruction, after deckard_main has returned.
		const auto module = LoadLibraryW(dll);
		if (module == nullptr)
			continue;

		const auto initialize = reinterpret_cast<gameinput_initialize_fn>(
		  static_cast<void*>(GetProcAddress(module, "GameInputInitialize")));
		if (initialize == nullptr)
		{
			FreeLibrary(module);
			continue;
		}

		gameinput_initialize = initialize;
		return true;
	}

	return false;
}


f32 rotation_angle    = 0.0f;
f32 cube_rotation     = 0.0f;
f32 light_orbit_angle = 0.0f;

void render(deckard::app::render* render, f32 delta) noexcept
{
	POINT p{};
	GetCursorPos(&p);
	ScreenToClient(app::window_handle(), &p);

	const auto size = render->get_size();
	const f32  mx   = static_cast<f32>(p.x);
	const f32  my   = static_cast<f32>(p.y);

	// advance(g_world, delta);
	//  background

	// render->draw_text(mx + 20, my, std::format("Mouse: ({:.2f}, {:.2f})", mx, my), {255, 255, 255}, 40);

	// lines
	render->draw_line(0.0f, 0.0f, mx, my, {255, 0, 0}, 5.0f);
	render->draw_line(size.width, 0.0f, mx, my, {0, 255, 0}, 5.0f);
	render->draw_line(0.0f, size.height, mx, my, {0, 0, 255}, 5.0f);
	render->draw_line(size.width, size.height, mx, my, {255, 0, 255}, 5.0f);
	if (uv_test_texture)
		render->draw_triangle(uv_test_texture);
	if (mouse_texture)
		render->draw_sprite(mouse_texture, mx + 50.0f, my + 50.0f, {100.0f, 100.0f});

	geometry::rect btn1{vec2{400.0f, 575.0f}, vec2{200.0f, 50.0f}};
	geometry::rect btn2{vec2{400.0f, 630.0f}, vec2{200.0f, 50.0f}};

	rotation_angle += delta * math::to_radians(90.0f);
	btn1.rotate(rotation_angle);

	const bool highlight = intersect(btn1, vec2{mx, my});
	render->button(btn1, highlight);
	render->button(btn2, true);


	// for (auto& e : entities)
	//	update_entity(e, delta, layout, rng);


	// render_grid(render, delta, mx, my, {8, 8}, 5.0f, 50);
	//	 render_grid(, layout, mx, my);
	render_world(render, g_world, mx, my);
	// render_entities(render, g_world.entities, g_world.alpha);

	if (demo_cube)
	{
		cube_rotation += delta * math::to_radians(45.0f);
		light_orbit_angle += delta * math::to_radians(60.0f);
		demo_light.position = {
		  demo_cube_x + std::cos(light_orbit_angle) * light_orbit_radius,
		  light_orbit_height,
		  std::sin(light_orbit_angle) * light_orbit_radius};
		render->set_light(demo_light);
		const vec3 light_position = render->get_light().position;

		render->draw_mesh(
		  demo_cube,
		  vec3{demo_cube_x, 0.0f, 0.0f},
		  vec3{cube_rotation * 0.35f, cube_rotation, cube_rotation * 0.2f},
		  vec3{1.25f, 1.25f, 1.25f},
		  {255, 255, 255},
		  uv_test_texture);
		render->draw_mesh(demo_cube, light_position, vec3::zero(), vec3{0.14f, 0.14f, 0.14f}, {255, 235, 130}, {}, 2.0f);
	}
}

template<typename T>
class sparseset
{
private:
	std::vector<T>   dense;
	std::vector<u32> dense_keys;
	std::vector<u32> sparse;

public:
};

bool initialize() noexcept
{
	log::println("initialize() called");
	return true;
}

bool initialize_textures() noexcept
{
	auto uv_test = app::load_texture(fs::current_path() / "data" / "uv-test.png");
	if (not uv_test)
	{
		log::println("Failed to load uv-test.png: {}", uv_test.error());
		return false;
	}
	uv_test_texture = *uv_test;
	auto mouse      = app::load_texture(fs::current_path() / "data" / "mouse.png");
	if (not mouse)
	{
		log::println("Failed to load mouse.png: {}", mouse.error());
		return false;
	}
	mouse_texture = *mouse;
	return true;
}

bool initialize_mesh_demo() noexcept
{
	auto& renderer = app::get_renderer();
	renderer.set_camera(vec3{0.0f, 1.5f, 7.0f}, vec3{0.0f, 0.0f, 0.0f}, vec3{0.0f, 1.0f, 0.0f}, 50.0f);
	light_orbit_angle = 0.0f;
	demo_light        = vulkan::light{
	  .position  = {demo_cube_x + light_orbit_radius, light_orbit_height, 0.0f},
	  .color     = {1.0f, 0.92f, 0.78f},
	  .intensity = 3.5f,
	  .radius    = 24.0f};
	renderer.set_light(demo_light);

	auto cube = renderer.create_mesh(vulkan::create_cube(1.0f));
	if (not cube)
	{
		log::println("Failed to create demo cube: {}", cube.error());
		return false;
	}

	demo_cube = *cube;
	return true;
}

constexpr std::array<u32, 64> k_md5 = []
{
	std::array<u32, 64> table{};

	for (u32 i = 0; i < table.size(); ++i)
		table[i] = static_cast<u32>(0x1'0000'0000 * std::fabs(std::sin(i + 1.0)));

	return table;
}();

template<typename T>
concept AllocatorInterface = requires(T& s, usize alignment, usize count, usize checkpoint) {
	{ s.template alloc<u8>(alignment) } -> std::same_as<u8*>;
	{ s.template alloc_array<u8>(count, alignment) } -> std::same_as<std::span<u8>>;
	{ s.mark() } -> std::same_as<usize>;
	{ s.restore(checkpoint) } -> std::same_as<void>;
	{ s.reset() } -> std::same_as<void>;
};

class arena
{
public:
	static constexpr usize default_alignment = alignof(std::max_align_t);
	static constexpr usize buffer_alignment  = 64;

private:
	u8*   m_buffer{nullptr};
	usize m_capacity{0};
	usize m_offset{0};
	bool  m_owns_buffer{false};

	void release() noexcept
	{
		if (m_owns_buffer)
			::operator delete(m_buffer, std::align_val_t{buffer_alignment});
	}

	// uninitialized memory, no constructor calls, returns nullptr if not enough space
	[[nodiscard]] void* alloc_raw(usize size, usize alignment = default_alignment) noexcept
	{
		assert::check(std::has_single_bit(alignment), "alignment must be a power of two");
		assert::check(m_offset <= m_capacity, "arena offset exceeds capacity");

		const auto  addr    = reinterpret_cast<std::uintptr_t>(m_buffer) + m_offset;
		const usize padding = (alignment - (addr & (alignment - 1))) & (alignment - 1);

		if (padding > remaining() || size > remaining() - padding)
			return nullptr;

		void* p = m_buffer + m_offset + padding;
		m_offset += padding + size;
		return p;
	}

	// uninitialized memory, no constructor calls, returns an empty span if not enough space
	template<typename T>
	requires std::is_trivially_destructible_v<T>
	[[nodiscard]] std::span<T> alloc_array_raw(usize count, usize alignment = alignof(T)) noexcept
	{
		if (count > std::numeric_limits<usize>::max() / sizeof(T))
			return {};
		auto* array = static_cast<T*>(alloc_raw(sizeof(T) * count, std::max<usize>(alignof(T), alignment)));
		return array ? std::span<T>{array, count} : std::span<T>{};
	}

	[[nodiscard]] void* alloc(usize size, usize alignment = default_alignment) noexcept
	{
		return alloc_raw(size, alignment);
	}

public:
	explicit arena(std::span<u8> storage) noexcept
		: m_buffer{storage.data()}
		, m_capacity{storage.size()}
	{
	}

	explicit arena(usize capacity)
		: m_buffer{static_cast<u8*>(::operator new(capacity, std::align_val_t{buffer_alignment}))}
		, m_capacity{capacity}
		, m_owns_buffer{true}
	{
	}

	arena(const arena&)            = delete;
	arena& operator=(const arena&) = delete;

	arena(arena&& o) noexcept
		: m_buffer{std::exchange(o.m_buffer, nullptr)}
		, m_capacity{std::exchange(o.m_capacity, 0)}
		, m_offset{std::exchange(o.m_offset, 0)}
		, m_owns_buffer{std::exchange(o.m_owns_buffer, false)}
	{
	}

	arena& operator=(arena&& o) noexcept
	{
		if (this != &o)
		{
			release();
			m_buffer      = std::exchange(o.m_buffer, nullptr);
			m_capacity    = std::exchange(o.m_capacity, 0);
			m_offset      = std::exchange(o.m_offset, 0);
			m_owns_buffer = std::exchange(o.m_owns_buffer, false);
		}
		return *this;
	}

	~arena() { release(); }

	template<typename T = u8, typename Self>
	requires std::is_trivially_copyable_v<T> and std::is_trivially_default_constructible_v<T>
	[[nodiscard]] auto data(this Self&& self) noexcept
	{
		using elem = std::conditional_t<std::is_const_v<std::remove_reference_t<Self>>, const T, T>;
		assert::check(reinterpret_cast<std::uintptr_t>(self.m_buffer) % alignof(T) == 0, "buffer is not properly aligned");
		return std::span<elem>{reinterpret_cast<elem*>(self.m_buffer), self.m_capacity / sizeof(T)};
	}

	template<typename T>
	[[nodiscard]] T* alloc(usize alignment = alignof(T)) noexcept
	{
		return static_cast<T*>(alloc_raw(sizeof(T), std::max<usize>(alignof(T), alignment)));
	}

	template<typename T>
	[[nodiscard]] std::span<T> alloc_array(usize count, usize alignment = alignof(T)) noexcept
	{
		return alloc_array_raw<T>(count, alignment);
	}

	// constructs an object of type T in the arena, returns nullptr if not enough space
	template<typename T, typename... Args>
	requires std::is_trivially_destructible_v<T> and std::is_constructible_v<T, Args...>
	[[nodiscard]] T* create(Args&&... args) noexcept
	{
		void* p = alloc_raw(sizeof(T), alignof(T));
		return p ? std::construct_at(static_cast<T*>(p), std::forward<Args>(args)...) : nullptr;
	}

	// constructs an array of objects of type T in the arena, returns an empty span if not enough space
	template<typename T, typename... Args>
	requires std::is_trivially_destructible_v<T> and std::is_constructible_v<T, const Args&...>
	[[nodiscard]] std::span<T> create_array(usize count, const Args&... args) noexcept(
	  std::is_nothrow_constructible_v<T, const Args&...>)
	{
		auto storage = alloc_array_raw<T>(count);
		for (T& slot : storage)
			std::construct_at(std::addressof(slot), args...);
		return storage;
	}

	[[nodiscard]] usize used() const noexcept { return m_offset; }

	[[nodiscard]] usize capacity() const noexcept { return m_capacity; }

	[[nodiscard]] usize remaining() const noexcept { return m_capacity - m_offset; }

	[[nodiscard]] usize mark() const noexcept { return m_offset; }

	void restore(usize mark) noexcept
	{
		assert::check(mark <= m_offset, "cannot restore to a mark ahead of the current offset");
		m_offset = mark;
	}

	void reset() noexcept { m_offset = 0; }
};

static_assert(AllocatorInterface<arena>);

class arenascope
{
private:
	arena* m_arena{nullptr};
	usize  m_mark{0};

	[[nodiscard]] arena& get() const noexcept
	{
		assert::check(m_arena != nullptr, "scope was released or moved-from");
		assert::check(m_arena->used() >= m_mark, "arena was rewound below this scope's mark");
		return *m_arena;
	}

public:
	[[nodiscard]] explicit arenascope(arena& a) noexcept
		: m_arena{&a}
		, m_mark{a.mark()}
	{
	}

	arenascope(const arenascope&)            = delete;
	arenascope& operator=(const arenascope&) = delete;

	arenascope(arenascope&& o) noexcept
		: m_arena{std::exchange(o.m_arena, nullptr)}
		, m_mark{o.m_mark}
	{
	}

	arenascope& operator=(arenascope&& o) noexcept
	{
		if (this != &o)
		{
			rewind();
			m_arena = std::exchange(o.m_arena, nullptr);
			m_mark  = o.m_mark;
		}
		return *this;
	}

	~arenascope() { rewind(); }

	// keep the allocations; the scope becomes inert
	void release() noexcept { m_arena = nullptr; }

	// free everything allocated since construction; scope stays active for reuse
	void rewind() noexcept
	{
		if (m_arena)
			m_arena->restore(m_mark);
	}

	template<typename T, typename... Args>
	requires std::is_trivially_destructible_v<T> and std::is_constructible_v<T, Args...>
	[[nodiscard]] T* create(Args&&... args) noexcept(std::is_nothrow_constructible_v<T, Args...>)
	{
		return get().create<T>(std::forward<Args>(args)...);
	}

	template<typename T, typename... Args>
	requires std::is_trivially_destructible_v<T> and std::is_constructible_v<T, const Args&...>
	[[nodiscard]] std::span<T> create_array(usize count, const Args&... args) noexcept(
	  std::is_nothrow_constructible_v<T, const Args&...>)
	{
		return get().create_array<T>(count, args...);
	}

	template<typename T>
	[[nodiscard]] T* alloc(usize alignment = alignof(T)) noexcept
	{
		return get().alloc<T>(alignment);
	}

	template<typename T>
	[[nodiscard]] std::span<T> alloc_array(usize count, usize alignment = alignof(T)) noexcept
	{
		return get().alloc_array<T>(count, alignment);
	}
};

void area_test(arena& a)
{
	arenascope scope{a};
	auto       tmp = scope.create<u8>(u8{0xEE});
	tmp;
}

// arena + arena_view(marks and rewinds)


i32 deckard_main([[maybe_unused]] utf8::view commandline)
{
#ifndef _DEBUG
	// log::print("dbc {} ({}), ", window::build::version_string, window::build::calver);
	// log::println("deckard {} ({})", deckard_build::build::version_string, deckard_build::build::calver);
	// log::print("{}\n{}\n", big_text("DECKARD"), big_text(deckard_build::build::version_string));
#endif
	// ########################################################################

	if (not load_gameinput())
	{
		log::println("GameInput runtime not available; gamepad input disabled");
	}
	else
	{
		void* game_input_object{nullptr};
		const auto game_input_result = gameinput_initialize(GameInput::v4::IID_IGameInput, &game_input_object);

		if (auto ver = app::gameinput_version(); ver.has_value())
		{
			const auto [major, minor, patch, build] = *ver;
			log::println("GameInput version: {}.{}.{}.{}", major, minor, patch, build);
		}
		else
		{
			log::println("Failed to get GameInput v4 version: {}", ver.error());
		}

		if (FAILED(game_input_result))
		{
			log::println("Failed to initialize GameInput v4: {:X}", game_input_result);
		}
		else
		{
			game_input.Attach(static_cast<GameInput::v4::IGameInput*>(game_input_object));
		}
	}





	// ########################################################################


	const std::vector<std::vector<u32>> matrix{
	  {1, 2, 3},
	  {4, 5},
	};

	graph::binary::tree<std::pair<int, char>> t{};
	graph::binary::tree<std::pair<int, char>> t2{};


	t.insert({10, 'A'});
	t.insert({15, 'D'});
	t.insert({12, 'F'});
	t.insert({5, 'B'});
	t.insert({3, 'C'});
	t.insert({20, 'G'});
	t.insert({4, 'E'});
	// t.insert({18, 'H'});

//	dbg::win.open(1024, 768, "Deckard - Debug Window");
//	dbg::win.framebuffer(1024, 1024);
//	dbg::win.clear(dbg::rgb(20, 20, 30));
//
//	// xor texture
//	for (auto y : std::views::iota(0, 1024))
//		for (auto x : std::views::iota(0, 1024))
//			dbg::win.pixel({x, y}, (x ^ y) & 0xFF);
//
//	grid<char> ges{100, 100};
//	for (auto y : std::views::iota(0, ges.height()))
//		for (auto x : std::views::iota(0, ges.width()))
//			ges.set(x, y, '#');
//
//
//	ges.for_each(
//	  [](ivec2 pos, const char& c)
//	  {
//		  dbg::win.print(pos * 10, 0xFFFF'FFFF, "{}", c);
//		  return true;
//	  });
//
//
//	dbg::win.print({100, 100}, 0xFFFF'FFFF, "Hello Debug Window!");
//
//	dbg::win.keep_open();
//
	// ########################################################################

	log::println("hello");

	for (const auto &i : range(0,256))
		log::println("value at {:04} equal {:04}", i, i);
	log::flush();
	_;

	// ########################################################################


	ivec3 target_size{1024, 256, 1024};
	ivec3 cell_size{8, 8, 8};
	vec3  inv_cell_size{1.0f / cell_size.x, 1.0f / cell_size.y, 1.0f / cell_size.z};


	ivec3 cell_count{((target_size.x + cell_size.x - 1) / cell_size.x),
					 ((target_size.y + cell_size.y - 1) / cell_size.y),
					 ((target_size.z + cell_size.z - 1) / cell_size.z)};


	ivec3 world_size{cell_count.x * cell_size.x, cell_count.y * cell_size.y, cell_count.z * cell_size.z};


	log::println("Target size: {} x {} x {}", target_size.x, target_size.y, target_size.z);
	log::println("Cell size: {} x {} x {}", cell_size.x, cell_size.y, cell_size.z);
	log::println("Total cells count : {} x {} x {} = {}", cell_count.x, cell_count.y, cell_count.z, product(cell_count));
	log::println("World size: {} x {} x {}", world_size.x, world_size.y, world_size.z);

	log::println("World size: {}", pretty_bytes(product(cell_count) * sizeof(u32) * 8));

	vec3 world_min{-world_size.x * 0.5f, -world_size.y * 0.5f, -world_size.z * 0.5f};
	vec3 world_max{world_size.x * 0.5f, world_size.y * 0.5f, world_size.z * 0.5f};

	log::println("World min: {} x {} x {}", world_min.x, world_min.y, world_min.z);
	log::println("World max: {} x {} x {}", world_max.x, world_max.y, world_max.z);
	log::println();

	// ########################################################################

	arena a{1_MiB};

	auto arenaview = a.data<u32>();

	auto vec  = a.alloc_array<u32>(u32{4});
	auto vec2 = a.create_array<u32>(u32{4});

	for (auto& v : vec2)
		v = 0x1122'3355;

	area_test(a);
	auto v1 = a.create<u8>(u8{0xFF});
	v1;
	auto img = image::load_tga<image_rgba>("data//3x3.tga"_path);
	if (img)
	{
		_ = image::save_tga("data//3x3_copy.tga"_path, *img);
	}



	// #########################################################################

	app::on_initialize(initialize);
	app::on_destroy(destroy);

	app::on_render(render);

	app::options options{
	  .size          = {1280, 720},
	  .fullscreen    = false,
	  .resizable     = true,
	  .vsync         = true,
	  .allow_win_key = true,
	  .monitor       = 0,
	  .title         = app::active_api == app::graphics_api::d3d11 ? "Deckard - D3D11 - Window  1" : "Deckard - Vulkan - Window  1",
	};
	if (auto result = options.load_and_save(); not result)
	{
		log::println("Failed to load/save settings: {}", result.error());
		return -1;
	}


	if (auto result = app::open(options); not result)
	{
		log::println("Failed to open app: {}", result.error());
		return -1;
	}
	if (not initialize_textures())
	{
		app::close();
		return -1;
	}
	if (not initialize_mesh_demo())
	{
		app::close();
		return -1;
	}


	enum class TestCounter : u32
	{
		ui,
		logic,
		count
	};

	constexpr std::array intervals{
	  1.0f / 30.0f, // ui
	  1.0f / 5.0f,  // logic
	};


	fixed_timers<TestCounter, intervals> timer{};

	app::on_tick(
	  [&](const f32 delta) noexcept
	  {
		  timer.update(delta);

		  //
		  while (timer.tick(TestCounter::logic))
		  {
			  update(g_world, timer.interval(TestCounter::logic));
		  }
		  g_world.alpha = timer.alpha(TestCounter::logic);


		  //
		  while (timer.tick(TestCounter::ui))
		  {
			  auto title = std::format(
				"Delta: {:<3.5f} - FPS: {:<8.2f} - Client: {} - Tick: {:<8.2f}",
				app::delta_time(),
				app::fps(),
				app::size(),

				timer.alpha(TestCounter::ui));

			  Microsoft::WRL::ComPtr<GameInput::v4::IGameInputReading> reading;
			  if (game_input.Get() != nullptr and SUCCEEDED(game_input->GetCurrentReading(
					GameInput::v4::GameInputKindGamepad, nullptr, reading.GetAddressOf())) and reading.Get() != nullptr)
			  {
				  GameInput::v4::GameInputGamepadState state{};
				  if (reading->GetGamepadState(&state))
					title += std::format(
					  " - Gamepad LS ({:.2f}, {:.2f}) RS ({:.2f}, {:.2f}) LT {:.2f} RT {:.2f}",
					  state.leftThumbstickX,
					  state.leftThumbstickY,
					  state.rightThumbstickX,
					  state.rightThumbstickY,
					  state.leftTrigger,
					  state.rightTrigger);
			  }

			  app::title(title);
		  }
	  });


	while (app::running())
	{
		if (app::was_key_pressed(VK_F11))
			app::fullscreen(not app::fullscreen());

		if (app::was_key_pressed(VK_F2))
			app::resize({1920, 1080});

		if (app::was_key_pressed(VK_F3))
			app::resize({1280, 720});

		if (app::was_key_pressed(VK_F4))
			app::resize({640, 480});

		if (app::was_key_pressed(VK_F5))
			app::screenshot();

		if (app::was_key_pressed(VK_ESCAPE))
			app::close();
	}

	return 0;
}
