#version 450
layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec2 in_uv;

layout(set = 1, binding = 0, std140) uniform Scene
{
    mat4 view_projection;
    vec4 light_position_intensity;
    vec4 light_color_radius;
} scene;

struct MeshInstance
{
    mat4 model;
    mat3 normal;
    vec4 color;
};

layout(set = 1, binding = 1, std430) readonly buffer MeshInstances
{
    MeshInstance instances[];
} mesh_instances;

layout(location = 0) out vec3 v_normal;
layout(location = 1) out vec2 v_uv;
layout(location = 2) out vec4 v_color;
layout(location = 3) out vec3 v_world_position;

void main()
{
    MeshInstance instance = mesh_instances.instances[gl_InstanceIndex];
    vec4 world_position = instance.model * vec4(in_position, 1.0);
    gl_Position         = scene.view_projection * world_position;
    v_world_position    = world_position.xyz;
    v_normal            = instance.normal * in_normal;
    v_uv                = in_uv;
    v_color             = instance.color;
}
