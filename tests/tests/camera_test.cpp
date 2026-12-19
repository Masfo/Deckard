#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

import deckard.camera;
import deckard.math;

TEST_CASE("3D camera", "[camera][3d]")
{
	using namespace deckard;
	using namespace deckard::vec;

	const camera3d camera{{0.0f, 0.0f, 4.0f}, {0.0f, 0.0f, 0.0f}};
	const auto view = camera.view_matrix();

	CHECK(view * vec4{camera.position(), 1.0f} == vec4{0.0f, 0.0f, 0.0f, 1.0f});
	CHECK(view * vec4{camera.target(), 1.0f} == vec4{0.0f, 0.0f, -4.0f, 1.0f});
	CHECK(camera.projection_matrix(1.0f) == matrix::perspective(math::to_radians(60.0f), 1.0f, 0.1f, 100.0f));
}

TEST_CASE("3D camera FPS movement", "[camera][3d][movement]")
{
	using namespace deckard;
	using namespace deckard::vec;

	camera3d camera{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
	camera.move_fps({0.0f, 0.0f, 1.0f}, 0.5f, 4.0f);
	CHECK(camera.position() == vec3{0.0f, 0.0f, -2.0f});
	CHECK(camera.target() == vec3{0.0f, 0.0f, -3.0f});

	camera.move_fps({1.0f, 0.0f, 0.0f}, 0.5f, 4.0f);
	CHECK(camera.position() == vec3{2.0f, 0.0f, -2.0f});
	CHECK(camera.target() == vec3{2.0f, 0.0f, -3.0f});

	camera3d diagonal_camera{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
	diagonal_camera.move_fps({1.0f, 0.0f, 1.0f}, 1.0f, 1.0f);
	CHECK(diagonal_camera.position().length() == Catch::Approx(1.0f));
}

TEST_CASE("3D camera FPS mouse look", "[camera][3d][mouse]")
{
	using namespace deckard;
	using namespace deckard::vec;

	camera3d yaw_camera{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
	yaw_camera.rotate_fps(vec2{90.0f, 0.0f}, 1.0f);
	CHECK(yaw_camera.target().x == Catch::Approx(1.0f));
	CHECK(yaw_camera.target().z == Catch::Approx(0.0f).margin(0.000001f));

	camera3d pitch_camera{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
	pitch_camera.rotate_fps(vec2{0.0f, -100.0f}, 1.0f);
	CHECK(pitch_camera.target().y > 0.99f);
	CHECK(pitch_camera.target().y < 1.0f);
	CHECK(pitch_camera.target().length() == Catch::Approx(1.0f));
}
