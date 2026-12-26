#version 450
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color;

layout(set = 0, binding = 0, std140) uniform Scene
{
    mat4 view_projection;
    vec4 light_position_intensity;
    vec4 light_color_radius;
} scene;

layout(location = 0) out vec4 v_color;

void main()
{
    gl_Position = scene.view_projection * vec4(in_position, 1.0);
    v_color = in_color;
}
