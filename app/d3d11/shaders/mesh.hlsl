cbuffer Scene : register(b0)
{
    float4x4 view_projection;
    float4   light_position_intensity;
    float4   light_color_radius;
};

cbuffer Object : register(b1)
{
    float4x4 model;
    float4   normal0; // columns of the inverse-transpose of the model matrix
    float4   normal1;
    float4   normal2;
    float4   color;   // RGB tint, A emissive strength
};

Texture2D    image_texture : register(t0);
SamplerState image_sampler : register(s0);

struct vs_in
{
    float3 position : POSITION;
    float3 normal   : NORMAL;
    float2 uv       : TEXCOORD0;
};

struct vs_out
{
    float4 pos            : SV_Position;
    float3 normal         : NORMAL;
    float2 uv             : TEXCOORD0;
    float3 world_position : TEXCOORD1;
};

vs_out vs_main(vs_in i)
{
    vs_out o;
    float4 world_position = mul(model, float4(i.position, 1.0));
    o.pos            = mul(view_projection, world_position);
    o.world_position = world_position.xyz;
    o.normal         = normal0.xyz * i.normal.x + normal1.xyz * i.normal.y + normal2.xyz * i.normal.z;
    o.uv             = i.uv;
    return o;
}

float4 ps_main(vs_out i) : SV_Target
{
    float3 to_light = light_position_intensity.xyz - i.world_position;
    float  dist     = length(to_light);
    float  falloff  = max(1.0 - dist / max(light_color_radius.w, 0.001), 0.0);
    float  diffuse  = max(dot(normalize(i.normal), to_light / max(dist, 0.0001)), 0.0);

    float4 texel    = image_texture.Sample(image_sampler, i.uv);
    float3 lighting = float3(0.12, 0.12, 0.12)
                      + light_color_radius.rgb * light_position_intensity.w * falloff * falloff * diffuse;
    return float4(color.rgb * (texel.rgb * lighting + color.a), texel.a);
}
