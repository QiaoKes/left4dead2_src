// 491f7e1 vertexlit_and_unlit_generic_vs20.fxc and
// vertexlit_and_unlit_generic_ps2x.fxc. Non-bump PC combinations.
#define SOURCE_FLEX 1
#if CUBEMAP || FLASHLIGHT
#define MODEL_REFLECT 1
#endif
#if FLASHLIGHT
#define GENERIC_FLASH 1
#endif
#include "source.hlsli"
#include "tree_sway.hlsli"

#ifdef VERTEX_STAGE
#include "vertex_lighting.hlsli"
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
#if TREESWAY
    float3 world = SwayPosition(input, rows);
#else
    float3 world = SkinnedPosition(input, rows);
#endif
    SetPosition(result, Project(float4(world, 1), 8), world);
#if CUBEMAP || FLASHLIGHT
    result.worldNormal = WorldNormal(input, rows);
    result.eyeVector = c[2].xyz - world;
#endif
    result.uv.xy = TransformUV(input.uv, 48);
#if SEPARATE_DETAIL_UVS
    result.uv.zw = input.uv1;
#else
    result.uv.zw = TransformUV(input.uv, 52);
#endif
#if VERTEXCOLOR
    result.color = float4(pow(abs(input.color.rgb), 2.2f), input.color.a);
#else
    result.color.rgb = VertexLighting(input, rows, world);
#endif
#if FLASHLIGHT
    result.flashPosition = Project(float4(world, 1), 54);
    result.color.rgb *= c[12].x;
#endif
    return result;
}
#else
#if FLASHLIGHT
#define FLASH_COOKIE t7
#define FLASH_SAMPLER s7
#define FLASH_DEPTH t8
#define FLASH_DEPTH_SAMPLER s8
#define FLASH_NOISE t6
#define FLASH_NOISE_SAMPLER s6
#include "flashlight.hlsli"
#endif
#if CUBEMAP
#include "model_environment.hlsli"
#if ENVMAPMASK
Texture2D<float4> envMask : register(t4);
SamplerState envMaskSampler : register(s4);
#endif
#endif
#if DETAILTEXTURE
#include "detail.hlsli"
Texture2D<float4> detailTexture : register(t2);
SamplerState detailSampler : register(s2);
#endif
#if SELFILLUM
Texture2D<float4> selfIllumMask : register(t11);
SamplerState selfIllumSampler : register(s11);
#endif

float4 main(Varyings input) : SV_Target0
{
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
#if SRGB_INPUT_ADAPTER
    base.rgb = pow(abs(base.rgb), 2.2f);
#endif
#if DETAILTEXTURE
    float4 detail = detailTexture.Sample(detailSampler, input.uv.zw);
    detail.rgb *= c[10].rgb;
    float factor = c[4].w;
    base = CombineDetail(base, detail, factor);
#endif
    float3 lighting = 1.0f;
#if VERTEXCOLOR || DIFFUSELIGHTING
    lighting = input.color.rgb;
#endif
#if FLASHLIGHT
    float3 flash = FlashDiffuse(input.worldAndFog.xyz, input.worldNormal, input.flashPosition,
                                c[23].xyz, c[22], DIFFUSELIGHTING != 0, input.position.xy);
    lighting = lighting * c[0].a + flash;
#endif
#if BLENDTINTBYBASEALPHA
    lighting *= lerp(1.0f, c[1].rgb, base.a);
#else
    lighting *= c[1].rgb;
#endif
    float3 rgb = base.rgb * lighting;
#if DETAILTEXTURE && DETAIL_BLEND_MODE == 5
    rgb += factor * detail.rgb;
#elif DETAILTEXTURE && DETAIL_BLEND_MODE == 6
    if (factor > 0.5f)
        rgb += min(1.0f, (1.0f / factor) * max(0.0f, detail.rgb - (1.0f - factor)));
    else
        rgb += 2.0f * factor * 2.0f * max(0.0f, detail.rgb - 0.5f);
#endif
    // VS VERTEXCOLOR is set for color OR alpha. PS VERTEXCOLOR is
    // independent of the vertex alpha gate in c12.w.
#if SELFILLUM
    float3 mask = selfIllumMask.Sample(selfIllumSampler, input.uv.xy).rgb;
    rgb = lerp(rgb, c[4].rgb * base.rgb, lerp(base.aaa, mask, c[3].w));
    float alpha = c[1].a;
#elif BASEALPHAENVMAPMASK
    float alpha = c[1].a;
#else
    float alpha = lerp(1.0f, base.a, c[20].w) * c[1].a;
#endif
    alpha = lerp(alpha, alpha * input.color.a, c[12].w);
#if CUBEMAP
    float3 reflectMask = 1;
#if ENVMAPMASK
    reflectMask = envMask.Sample(envMaskSampler, input.uv.xy).rgb;
#elif BASEALPHAENVMAPMASK
    reflectMask = saturate(c[7].w * pow(abs(base.a), c[13].w) + c[7].z);
#endif
#if ENVMAPFRESNEL
    float f = 1.0f - saturate(dot(normalize(input.worldNormal), normalize(input.eyeVector)));
    reflectMask *= c[13].y * pow(abs(f), c[13].z) + c[13].x;
#endif
    rgb += ModelReflection(input.worldNormal, input.eyeVector, reflectMask);
#endif
    float4 fogParams = c[21];
    fogParams.z *= c[19].x;
    float fog = FogFactor(input, c[20].xy, fogParams);
#if HEIGHT_FOG
    fog = saturate(fog + pow(saturate(input.worldAndFog.z * c[5].x + c[5].y), c[5].z));
#endif
#if WRITEWATERFOGTODESTALPHA
    alpha = WaterAlpha(c[21].y, input.worldAndFog.z, c[19].y);
#endif
    return FinalOutput(rgb, alpha, fog);
}
#endif
