cbuffer Batch : register(b0)
{
    float2 scale; // 2 / framebuffer size
    float2 padding;
};

Texture2D    image_texture : register(t0);
SamplerState image_sampler : register(s0);

struct vs_in
{
    float2 pos   : POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

struct vs_out
{
    float4 pos   : SV_Position;
    float4 color : COLOR0;
    float2 uv    : TEXCOORD0;
};

vs_out vs_main(vs_in i)
{
    vs_out o;
    o.pos   = float4(i.pos.x * scale.x - 1.0, 1.0 - i.pos.y * scale.y, 0.0, 1.0); // pixels, origin top-left
    o.color = i.color;
    o.uv    = i.uv;
    return o;
}

float4 ps_main(vs_out i) : SV_Target
{
    return image_texture.Sample(image_sampler, i.uv) * i.color;
}
