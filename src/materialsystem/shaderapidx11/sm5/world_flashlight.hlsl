// 491f7e1 lightmappedgeneric_flashlight_vs20.fxc, flashlight_ps2x.fxc
// and CBaseVSShader::DrawFlashlight_dx90. PC additive projected light.
#define WORLD_FLASH 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
struct WorldVertex
{
    float3 position : POSITION0;
    float3 normal : NORMAL0;
    float2 uv : TEXCOORD0;
#if WORLDVERTEXTRANSITION
    float4 color : COLOR0;
#endif
#if NORMALMAP
    float3 tangentS : TANGENT0;
    float3 tangentT : BINORMAL0;
#endif
};

float3 WorldAxis(float3 axis)
{
    return float3(dot(axis, c[58].xyz), dot(axis, c[59].xyz), dot(axis, c[60].xyz));
}

Varyings main(WorldVertex input)
{
    Varyings result = (Varyings)0;
    float4 position = float4(input.position, 1);
    float3 world = ModelToWorld(position);
    SetPosition(result, Project(position, 4), world);
    result.flashPosition = Project(float4(world, 1), 49);
    result.uv.xy = TransformUV(input.uv, 54);
#if DETAIL || NORMALMAP
    result.uv.zw = TransformUV(input.uv, 56);
#endif
    float3 delta = c[48].xyz - world;
    float3 normal = WorldAxis(input.normal);
#if NORMALMAP
    result.toLight = float3(dot(delta, WorldAxis(input.tangentS)),
                            dot(delta, WorldAxis(input.tangentT)), dot(delta, normal));
#else
    result.toLight = delta;
    result.surfaceNormal = normal;
#endif
#if WORLDVERTEXTRANSITION
    result.color.a = input.color.a;
#endif
    return result;
}
#else
#define FLASH_DEPTH t7
#define FLASH_DEPTH_SAMPLER s7
#define FLASH_NOISE t5
#define FLASH_NOISE_SAMPLER s5
#include "flash_shadow.hlsli"
// t0 is the spotlight cookie in this program. The world surface starts at t1.
Texture2D<float4> surface : register(t1);
SamplerState surfaceSampler : register(s1);
#if NORMALMAP != 2
TextureCube<float4> normalizer : register(t2);
SamplerState normalizerSampler : register(s2);
#endif
#if NORMALMAP
Texture2D<float4> normalMap : register(t3);
SamplerState normalSampler : register(s3);
#endif
#if WORLDVERTEXTRANSITION
Texture2D<float4> surface2 : register(t4);
SamplerState surfaceSampler2 : register(s4);
#endif
#if NORMALMAP2
Texture2D<float4> normalMap2 : register(t6);
SamplerState normalSampler2 : register(s6);
#endif
#if DETAILTEXTURE
#include "detail.hlsli"
Texture2D<float4> detailTexture : register(t8);
SamplerState detailSampler : register(s8);
#endif

float4 main(Varyings input) : SV_Target0
{
    float4 projected = input.flashPosition;
    float3 spot = baseTexture.Sample(baseSampler, projected.xy / projected.w).rgb;
    spot *= projected.w > 0 ? c[28].rgb : 0.0f;
    float4 base = surface.Sample(surfaceSampler, input.uv.xy);
#if WORLDVERTEXTRANSITION
    float3 second = surface2.Sample(surfaceSampler2, input.uv.xy).rgb;
    base.rgb = lerp(base.rgb, second, input.color.a);
#endif
#if DETAILTEXTURE
    float4 detail = detailTexture.Sample(detailSampler, input.uv.zw);
    detail.rgb *= c[0].rgb;
    base.rgb = CombineDetail(base, detail, c[0].w).rgb;
#endif
#if NORMALMAP
    // Detail and normal transforms share c56..57. If detail is active the
    // original vertex shader uses base coordinates for the normal texture.
#if DETAILTEXTURE
    float2 uv = input.uv.xy;
#else
    float2 uv = input.uv.zw;
#endif
    float3 normal = normalMap.Sample(normalSampler, uv).rgb;
#if NORMALMAP2
    normal = lerp(normal, normalMap2.Sample(normalSampler2, uv).rgb, input.color.a);
#endif
#if NORMALMAP == 1
    normal = normal * 2.0f - 1.0f;
#elif DETAILTEXTURE && DETAIL_BLEND_MODE == 10
    normal *= 2.0f * detail.rgb;
#endif
#else
    float3 normal = input.surfaceNormal;
#endif
#if NORMALMAP == 2
    float3 direction = normalize(input.toLight);
    const float z = 0.57735025882720947f;
    float3 response = float3(dot(direction, float3(0.81649661064147949f, 0, z)),
                             dot(direction, float3(-0.40824833512306213f, 0.70710676908493042f, z)),
                             dot(direction, float3(-0.40824821591377258f, -0.7071068286895752f, z)));
    float ndotl = dot(normal, response);
#else
    float3 direction = normalizer.Sample(normalizerSampler, input.toLight).rgb * 2.0f - 1.0f;
    float ndotl = dot(normalize(normal), direction);
#endif
    // flashlight_ps2x saturates the product, unlike common_flashlight_fxc.h
    // which saturates attenuation first, then multiplies by the distance fade.
    float3 delta = c[14].xyz - input.worldAndFog.xyz;
    float d2 = dot(delta, delta);
    float d = sqrt(d2);
    float fade = saturate((c[13].w - d) / (0.4f * c[13].w));
    float scale = saturate(fade * dot(c[13].xyz, float3(1, 1.0f / d, 1.0f / d2)));
#if FLASHLIGHTSHADOWS
    spot *= FilterShadow(projected, input.position.xy, scale);
#endif
    float3 tint = c[1].rgb;
#if BLENDTINTBYBASEALPHA
    tint = lerp(1.0f, tint, base.a);
#endif
    float3 result = tint * spot * base.rgb * saturate(ndotl) * scale;
    return FinalOutput(result, base.a, FogFactor(input, c[11].xy, c[12]));
}
#endif
