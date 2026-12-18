export module deckard.camera;

import deckard.math;
import deckard.types;

namespace deckard
{
	export class camera3d
	{
		using vec3 = vec::vec3;
		using mat4 = matrix::mat4;

		vec3 m_position{0.0f, 1.5f, 4.0f};
		vec3 m_target{0.0f, 0.0f, 0.0f};
		vec3 m_up{0.0f, 1.0f, 0.0f};
		f32  m_vertical_fov_degrees{60.0f};
		f32  m_near_plane{0.1f};
		f32  m_far_plane{100.0f};

	public:
		camera3d() = default;

		camera3d(const vec3& position, const vec3& target, const vec3& up = vec3{0.0f, 1.0f, 0.0f},
				 f32 vertical_fov_degrees = 60.0f, f32 near_plane = 0.1f, f32 far_plane = 100.0f) noexcept
			: m_position{position}
			, m_target{target}
			, m_up{up}
			, m_vertical_fov_degrees{vertical_fov_degrees}
			, m_near_plane{near_plane}
			, m_far_plane{far_plane}
		{
		}

		void set_look_at(
		  const vec3& position, const vec3& target, const vec3& up = vec3{0.0f, 1.0f, 0.0f}) noexcept
		{
			m_position = position;
			m_target   = target;
			m_up       = up;
		}

		void set_perspective(f32 vertical_fov_degrees, f32 near_plane, f32 far_plane) noexcept
		{
			m_vertical_fov_degrees = vertical_fov_degrees;
			m_near_plane           = near_plane;
			m_far_plane            = far_plane;
		}

		[[nodiscard]] const vec3& position() const noexcept { return m_position; }
		[[nodiscard]] const vec3& target() const noexcept { return m_target; }

		[[nodiscard]] mat4 view_matrix() const noexcept { return matrix::lookat_rh(m_position, m_target, m_up); }

		[[nodiscard]] mat4 projection_matrix(f32 aspect) const noexcept
		{
			return matrix::perspective(
			  math::to_radians(m_vertical_fov_degrees), aspect, m_near_plane, m_far_plane);
		}

		[[nodiscard]] mat4 view_projection_matrix(f32 aspect) const noexcept
		{
			return projection_matrix(aspect) * view_matrix();
		}
	};
} // namespace deckard