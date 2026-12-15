// Refract_vs20 and refract_ps2x, PC non-model path without blur or envmap.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
struct RefractVertex
{
    float3 position : POSITION0;
    float4 uv : TEXCOORD0;
#if COLORMODULATE
    float4 color : COLOR0;
#endif
};

Varyings main(RefractVertex v)
{
    Varyings result = (Varyings)0;
    float3 world = ModelToWorld(float4(v.position, 1));
    float4 projected = Project(float4(world, 1), 8);
    SetPosition(result, projected, world);
    // Build projected UVs before moving the raster sample center.
    float2 screen = (projected.xy * float2(1, -1) + projected.w) * 0.5f;
    result.worldAndFog.xy = screen * c[54].xy + projected.w * c[54].zw;
    result.worldAndFog.z = projected.w;
    result.uv = float4(dot(v.uv, c[49]), dot(v.uv, c[50]), dot(v.uv, c[51]), dot(v.uv, c[52]));
#if COLORMODULATE
    result.color = v.color;
#else
    result.color = 1;
#endif
    return result;
}
#else
Texture2D<float4> normal2Tex : register(t1);
SamplerState normal2Sampler : register(s1);
Texture2D<float4> sceneTex : register(t2);
SamplerState sceneSampler : register(s2);
Texture2D<float4> normalTex : register(t3);
SamplerState normalSampler : register(s3);
Texture2D<float4> tintTex : register(t5);
SamplerState tintSampler : register(s5);

float4 main(Varyings input) : SV_Target0
{
    float4 normal = normalTex.Sample(normalSampler, input.uv.xy);
    normal.xyz = normal.xyz * 2 - 1;
#if SECONDARY_NORMAL
    normal.xyz = normalize(normal.xyz + normal2Tex.Sample(normal2Sampler, input.uv.zw).xyz * 2 - 1);
#endif
    float coverage = normal.a;
    float3 tint = c[1].rgb;
#if COLORMODULATE
    coverage *= input.color.a;
    tint *= input.color.rgb;
#endif
#if REFRACTTINTTEXTURE
    tint *= 2 * tintTex.Sample(tintSampler, input.uv.xy).rgb;
#endif
    float2 uv = input.worldAndFog.xy / input.worldAndFog.z + normal.xy * coverage * c[5].x;
    float4 result = sceneTex.Sample(sceneSampler, uv);
#if !MASKED
    result = float4(result.rgb * tint, coverage);
#endif
    // The scene texture already contains tone-mapped color.
    TestAlpha(result.a);
    return result;
}
#endif
