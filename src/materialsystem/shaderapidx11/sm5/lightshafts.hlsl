// 491f7e1 lightshafts_vs30/ps30.fxc. The PC path forces the single-tap shadow kernel.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(float3 world : POSITION0)
{
    Varyings result = (Varyings)0;
    float4 position = float4(world, 1);
    result.color = Project(position, 8);
    result.uv = Project(position, 48);
    SetPosition(result, result.color, world);
    return result;
}
#else
Texture2D<float4> noise : register(t3);
SamplerState noiseSampler : register(s3);
#if FLASHLIGHTSHADOWS
Texture2D<float> shadowDepth : register(t1);
#if FLASHLIGHTDEPTHFILTERMODE == 0
SamplerComparisonState shadowSampler : register(s1);
#else
SamplerState shadowSampler : register(s1);
#endif
Texture2D<float4> rotation : register(t2);
SamplerState rotationSampler : register(s2);

float Visibility(float3 projected, float2 screen)
{
    float2 uv = c[31].xy * (screen * .5f + .5f) + c[2].zw;
    float2 axis = (rotation.Sample(rotationSampler, uv).xy * 2 - 1) * (2 * c[2].x);
    const float2 tap = float2(.8806f, .3430f);
    float2 coord = projected.xy + float2(dot(axis, tap), dot(float2(-axis.y, axis.x), tap));
    float z = min(projected.z, .99999f);
#if FLASHLIGHTDEPTHFILTERMODE == 0
    return shadowDepth.SampleCmpLevelZero(shadowSampler, coord, z);
#elif FLASHLIGHTDEPTHFILTERMODE == 1
    return shadowDepth.SampleLevel(shadowSampler, coord, 0) > z ? 1 : 0;
#else
    float4 lit = shadowDepth.GatherRed(shadowSampler, coord) > z;
    return dot(lit, float4(.25f, .25f, .25f, .25f));
#endif
}
#endif

float4 main(Varyings input) : SV_Target0
{
    float3 projected = input.uv.xyz / input.uv.w;
    float3 delta = c[14].xyz - input.worldAndFog.xyz;
    float d2 = dot(delta, delta);
    float d = sqrt(d2);
    float falloff = saturate((c[13].w - d) / (.4f * c[13].w));
    float attenuation = saturate(dot(c[13].xyz, float3(1, 1 / d, 1 / d2)));
    // lightshafts_helper.cpp binds t1/t2 only for a valid shadow map.
    float shadow = 1;
#if FLASHLIGHTSHADOWS
    shadow = Visibility(projected, input.color.xy / input.color.w);
    shadow = saturate(lerp(lerp(shadow, 1, c[2].y), shadow, attenuation));
#endif
    float3 cookie = baseTexture.Sample(baseSampler, projected.xy).rgb * (input.uv.w > 0 ? c[28].rgb : 0);
    float fog = noise.Sample(noiseSampler, projected.xy + c[1].xy).x
              * noise.Sample(noiseSampler, projected.xy + c[1].zw).y;
    float strength = .005f * c[0].y * lerp(1, fog, c[0].x);
    return FinalOutput(cookie * attenuation * falloff * shadow * strength, 1, 0);
}
#endif
