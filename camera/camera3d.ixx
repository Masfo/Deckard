export module deckard.camera;

import std;
import deckard.math;
import deckard.types;

namespace deckard
{
	export class camera3d
	{
		using vec3 = vec::vec3;
		using vec2 = vec::vec2;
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

		void look_at(
		  const vec3& position, const vec3& target, const vec3& up = vec3{0.0f, 1.0f, 0.0f}) noexcept
		{
			m_position = position;
			m_target   = target;
			m_up       = up;
		}

		void perspective(f32 vertical_fov_degrees, f32 near_plane, f32 far_plane) noexcept
		{
			m_vertical_fov_degrees = vertical_fov_degrees;
			m_near_plane           = near_plane;
			m_far_plane            = far_plane;
		}

		// Mouse deltas are in pixels; sensitivity is degrees per pixel.
		void rotate_fps(const vec2& mouse_delta, f32 sensitivity = 0.1f) noexcept
		{
			if ((mouse_delta.x == 0.0f and mouse_delta.y == 0.0f) or sensitivity == 0.0f)
				return;

			vec3 forward = m_target - m_position;
			const f32 distance = forward.length();
			if (distance == 0.0f)
				return;

			forward /= distance;
			f32 yaw   = std::atan2(forward.x, -forward.z);
			f32 pitch = std::asin(std::clamp(forward.y, -1.0f, 1.0f));
			yaw += math::to_radians(mouse_delta.x * sensitivity);
			pitch -= math::to_radians(mouse_delta.y * sensitivity);

			constexpr f32 pitch_limit = math::to_radians(89.0f);
			pitch = std::clamp(pitch, -pitch_limit, pitch_limit);

			const f32 cos_pitch = std::cos(pitch);
			forward = {std::sin(yaw) * cos_pitch, std::sin(pitch), -std::cos(yaw) * cos_pitch};
			m_target = m_position + forward * distance;
			m_up     = {0.0f, 1.0f, 0.0f};
		}

		// Input axes are right, world-up, and forward; diagonal input is normalized.
		void move_fps(const vec3& input, f32 delta_time, f32 speed) noexcept
		{
			vec3 forward{m_target.x - m_position.x, 0.0f, m_target.z - m_position.z};
			const f32 forward_length = forward.length();
			if (forward_length > 0.0f)
				forward /= forward_length;

			const vec3 world_up{0.0f, 1.0f, 0.0f};
			const vec3 right = forward.cross(world_up);
			vec3 movement   = right * input.x + world_up * input.y + forward * input.z;
			const f32 movement_length = movement.length();
			if (movement_length > 1.0f)
				movement /= movement_length;

			const vec3 offset = movement * (speed * delta_time);
			m_position += offset;
			m_target += offset;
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