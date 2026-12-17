// 491f7e1 infected_vs20.fxc and infected_ps2x.fxc, PC ordinary and additive passes.
#define MODEL_INFECTED 1
#define DYNAMIC_LIGHT 1
#ifndef NUM_LIGHTS
#define NUM_LIGHTS 0
#endif
#if SOURCE_VS30
#define USE_STATIC_CONTROL_FLOW 1
#endif
#include "source.hlsli"
#include "model_light.hlsli"

#ifdef VERTEX_STAGE
float3 WoundPosition(float3 local, float3 center, float3 forward, float3 up, float3 side)
{
    float3 delta = local - center;
    return float3(dot(side, delta), -dot(up, delta), dot(forward, delta));
}

Varyings main(VertexInput input, out float aoDepth : TEXCOORD6)
{
    aoDepth = 0;
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
    float3 world = SkinnedPosition(input, rows);
    SetPosition(result, Project(float4(world, 1), 8), world);
#if !DEPTHONLY
    result.worldAndFog.w = max(result.worldAndFog.w, 0.0001f);
    result.worldNormal = WorldNormal(input, rows);
    // infected_vs20.fxc SHADER_SPECIFIC_CONST_12 is camera direction / far Z.
    aoDepth = dot(c[12].xyz, world - c[2].xyz);
    result.attenuation = ModelAttenuation(world);
    result.color.rgb = VertexLighting(input, rows, world);
    // The original dot uses a float2 UV, with no translation component.
    result.uv = float4(input.uv, dot(input.uv, c[50].xy), dot(input.uv, c[51].xy));
#endif
#if WOUNDED
    float3 a = WoundPosition(input.position, c[52].xyz, c[53].xyz, c[54].xyz, c[55].xyz);
    float3 b = WoundPosition(input.position, c[56].xyz, c[57].xyz, c[14].xyz, c[15].xyz);
    result.color.w = length(b) + c[15].w;
    b = lerp(a, b, c[15].w);
    float2 z = float2(a.z, b.z);
    float2 scale = rsqrt(saturate(1.0f - z * z)) / c[53].w;
    result.woundUV = float4(a.xy, b.xy) * scale.xxyy * c[48] + c[49];
#endif
    return result;
}
#else
Texture2D<float4> detailTexture : register(t4);
SamplerState detailSampler : register(s4);
Texture2D<float4> gradient : register(t5);
SamplerState gradientSampler : register(s5);
Texture2D<float4> cutout : register(t6);
SamplerState cutoutSampler : register(s6);
Texture2D<float4> occlusion : register(t7);
SamplerState occlusionSampler : register(s7);
Texture2D<float4> burnTexture : register(t8);
SamplerState burnSampler : register(s8);

// The offline catalog resolves retail aliases by their complete bytecode.
// Always use the anchor's constants, never the caller's extra high bits.
float4 main(Varyings input, float aoDepth : TEXCOORD6) : SV_Target0
{
    float splatter = 0;
#if WOUNDED
    float4 uv = saturate(input.woundUV);
    splatter = max(cutout.Sample(cutoutSampler, uv.xy * c[7].xy + c[7].zw).r,
                   cutout.Sample(cutoutSampler, uv.zw * c[8].xy + c[8].zw).r);
    clip(min(c[3].z - splatter, input.color.w - 1.0f));
#endif
#if DEPTHONLY
    TestAlpha(c[1].a);
    return float4(1, 1, 1, c[1].a);
#else
#if WORLD_NORMAL
    return float4(normalize(input.worldNormal), aoDepth);
#elif INFECTED_FOG_ONLY
#if TRANSLUCENT
    float alpha = c[1].a;
#else
    float alpha = WaterAlpha(c[12].y, input.worldAndFog.z, c[4].w);
#endif
    TestAlpha(alpha);
    return float4(c[29].rgb * (input.worldAndFog.w * input.worldAndFog.w), alpha);
#else
#if INFECTED_DIRECT
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
    float3 low = base.rgb / 12.92f;
    float3 high = pow(abs((base.rgb + 0.055f) / 1.055f), 2.4f);
    float3 albedo = float3(base.r <= 0.04045f ? low.r : high.r,
                           base.g <= 0.04045f ? low.g : high.g,
                           base.b <= 0.04045f ? low.b : high.b);
    float mask = max(base.a, 0);
    float exponent = c[27].z;
#else
    float4 masks = baseTexture.Sample(baseSampler, input.uv.xy);
    masks.rg = baseTexture.Sample(baseSampler, input.uv.xy * 0.5f + c[10].xy).rg;
    masks.rgb = masks.rgb * 2.0f - 1.0f;
    float blood = smoothstep(c[3].x, c[3].y, saturate(masks.g) + splatter);
    float skin = saturate(masks.b);
    float lum = masks.a * masks.a;
    float3 skinColor = gradient.Sample(gradientSampler, float2(masks.a, c[10].z)).rgb;
    float3 tint = gradient.Sample(gradientSampler, float2(masks.a, c[10].w)).rgb;
    tint = lerp(lerp(lum.xxx, skinColor, skin), tint, saturate(-masks.b));
#if DETAILTEXTURE
    float detailMask = saturate(masks.r);
    float4 detail = detailTexture.Sample(detailSampler, input.uv.wz);
#else
    float detailMask = 0;
    float4 detail = float4(0.5f, 0.5f, 0.5f, 0);
#endif
    float3 albedo = lerp(1.0f, c[4].rgb, blood) * lerp(tint, lum * detail.rgb * 2.0f, detailMask);
#if BURNDETAILTEXTURE
    float4 burn = burnTexture.Sample(burnSampler, input.uv.zw);
    albedo = lerp(albedo, burn.rgb, saturate(2.0f * c[5].x + burn.a - (skin * c[5].x + 1.0f)));
#endif
    float mask = saturate(lerp(saturate(-masks.r), detail.a, detailMask));
    mask = lerp(mask, c[0].a, blood * detail.a);
    float exponent = lerp(lerp(c[27].z, lerp(c[27].y, c[27].x, detailMask), skin), c[27].w, blood);
#endif
    float3 n = normalize(input.worldNormal);
    float3 eye = normalize(c[11].xyz - input.worldAndFog.xyz);
    float3 diffuse, specular;
    ModelLights(input, n, eye, exponent, diffuse, specular);
    specular *= c[26].rgb * c[19].w * mask * ModelFresnel(n, eye, mask);
#if EYEGLOW && !INFECTED_DIRECT
    {
        float glow = saturate(-1.1f * masks.g - 0.1f);
#if FLASHLIGHT
        float ambient = c[6].x;
#else
        float ambient = 2.0f * dot(diffuse, float3(0.33f, 0.33f, 0.33f));
#endif
        specular += glow * c[0].rgb * ambient * pow(saturate(dot(n, eye)), 30.0f);
    }
#endif
    float3 result = specular + albedo * diffuse;
#if SOURCE_PS30
    result *= lerp(1.0f, occlusion.Sample(occlusionSampler, ModelScreenUV(input.position.xy)).r, c[3].w);
#endif
    float alpha = c[1].a;
#if !TRANSLUCENT
        alpha = WaterAlpha(c[12].y, input.worldAndFog.z, c[4].w);
#elif FLASHLIGHT
        result *= alpha;
#endif
    return FinalOutput(result, alpha, input.worldAndFog.w);
#endif
#endif
}
#endif
