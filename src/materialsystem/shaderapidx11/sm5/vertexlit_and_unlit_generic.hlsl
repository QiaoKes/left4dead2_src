// 491f7e1 vertexlit_and_unlit_generic_vs20.fxc and
// vertexlit_and_unlit_generic_ps2x.fxc. Non-bump PC combinations.
#define SOURCE_FLEX 1
#if GENERIC_REFLECT || CUBEMAP || FLASHLIGHT || SEAMLESS_DETAIL || SEAMLESS_BASE || LIGHTING_PREVIEW
#define MODEL_REFLECT 1
#endif
#if FLASHLIGHT
#define GENERIC_FLASH 1
#endif
#include "source.hlsli"
#ifdef VERTEX_STAGE
#if defined(OFFLINE_COMBOS)
#include "combo_index.hlsli"
#if SOURCE_VS30
#define VS_HALF_LAMBERT ((packedCombo / 64u) % 2u)
#define VS_PREVIEW ((packedCombo / 4096u) % 4u)
#define VS_SWAY ((packedCombo / 16384u) % 3u)
#define VS_PIXEL_FOG ((packedCombo / 98304u) % 2u)
#else
#define VS_LIGHT_COUNT ((packedCombo / 16u) % 3u)
#define VS_HALF_LAMBERT ((packedCombo / 192u) % 2u)
#define VS_PREVIEW ((packedCombo / 6144u) % 4u)
#define VS_SWAY ((packedCombo / 24576u) % 3u)
#define VS_CONTROL_FLOW ((packedCombo / 147456u) % 2u)
#define VS_PIXEL_FOG ((packedCombo / 294912u) % 2u)
#endif
// Compile both original sway functions once. Mode 2 is the tarp deformation.
#define TREESWAY 1
#include "tree_sway.hlsli"
#undef TREESWAY
#undef _TREE_SWAY_H
#define TREESWAY 2
#define ComputeTreeSway ComputeTarpSway
#include "../../stdshaders/tree_sway.h"
#undef ComputeTreeSway
#undef TREESWAY
#else
#include "tree_sway.hlsli"
#endif
#include "vertex_lighting.hlsli"
void main(VertexInput input,
#if SEAMLESS_BASE
          out float3 baseProjection : TEXCOORD8,
#endif
#if SEAMLESS_DETAIL
          out float3 detailProjection : TEXCOORD6,
#endif
#if SEAMLESS_BASE || SEAMLESS_DETAIL
          out float3 projectionWeights : TEXCOORD7,
#endif
          out Varyings result)
{
    result = (Varyings)0;
    BoneRows rows = ModelRows(input);
#if defined(OFFLINE_COMBOS)
    float3 world = SkinnedPosition(input, rows);
    if (VS_SWAY == 1)
        world = SwayPosition(input, rows);
    else if (VS_SWAY == 2)
    {
        float3 p = input.position + input.flexPosition.xyz * c[13].x;
        float4 offset = float4(ComputeTarpSway(p, g_flTime), 1);
        world = float3(dot(offset, rows.x), dot(offset, rows.y), dot(offset, rows.z));
    }
#elif TREESWAY
    float3 world = SwayPosition(input, rows);
#else
    float3 world = SkinnedPosition(input, rows);
#endif
    SetPosition(result, Project(float4(world, 1), 8), world);
#if defined(OFFLINE_COMBOS)
    if (VS_PIXEL_FOG) result.worldAndFog.w = 0;
#endif
#if GENERIC_REFLECT || CUBEMAP || FLASHLIGHT || LIGHTING_PREVIEW
    result.worldNormal = WorldNormal(input, rows);
    result.eyeVector = c[2].xyz - world;
#endif
#if SEAMLESS_BASE
    baseProjection = input.position * c[51].x;
    result.uv.xy = baseProjection.xy;
#else
    result.uv.xy = TransformUV(input.uv, 48);
#endif
#if SEAMLESS_BASE || SEAMLESS_DETAIL
    // 491f7e1 vertexlit_and_unlit_generic_vs20.fxc projects in object
    // space, before flex offsets or skinning. The shader uses c51.x * c52.x.
#if COMPRESSED_VERTS
    float3 objectNormal = DecodeDirection(float2(input.normal.xy));
#else
    float3 objectNormal = normalize(input.normal);
#endif
    projectionWeights = objectNormal * objectNormal;
#endif
#if SEAMLESS_DETAIL
    detailProjection = input.position * (c[51].x * c[52].x);
#elif SEPARATE_DETAIL_UVS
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
#if defined(OFFLINE_COMBOS) && GENERIC_REFLECT
    if (VS_PREVIEW)
        result.color.rgb = 0.5f + 0.35355f * result.worldNormal.x;
    if (VS_PREVIEW == 3)
        result.worldAndFog.w = dot(c[50].xyz, world - c[2].xyz);
#elif LIGHTING_PREVIEW
    result.color.rgb = 0.5f + 0.35355f * result.worldNormal.x;
#endif
#if LIGHTING_PREVIEW == 3
    result.worldAndFog.w = dot(c[50].xyz, world - c[2].xyz);
#endif
}
#else
#if defined(OFFLINE_COMBOS)
#include "combo_index.hlsli"
#if SOURCE_PS20
#define OPT_WRITEWATERFOGTODESTALPHA ((packedCombo / 1u) % 2u)
#define OPT_DETAILTEXTURE ((packedCombo / 2u) % 2u)
#define OPT_DIFFUSELIGHTING ((packedCombo / 8u) % 2u)
#define OPT_ENVMAPMASK ((packedCombo / 16u) % 2u)
#define OPT_BASEALPHAENVMAPMASK ((packedCombo / 32u) % 2u)
#define OPT_SELFILLUM ((packedCombo / 64u) % 2u)
#define OPT_VERTEXCOLOR ((packedCombo / 128u) % 2u)
#define OPT_SELFILLUM_ENVMAPMASK_ALPHA ((packedCombo / 512u) % 2u)
#define OPT_DETAIL_BLEND_MODE ((packedCombo / 1024u) % 10u)
#define OPT_BLENDTINTBYBASEALPHA ((packedCombo / 40960u) % 2u)
#define OPT_ENVMAPFRESNEL ((packedCombo / 327680u) % 2u)
#define OPT_HEIGHT_FOG ((packedCombo / 655360u) % 2u)
#define OPT_DOPIXELFOG 0
#else
#define OPT_DETAILTEXTURE ((packedCombo / 4u) % 2u)
#define OPT_DIFFUSELIGHTING ((packedCombo / 16u) % 2u)
#define OPT_ENVMAPMASK ((packedCombo / 32u) % 2u)
#define OPT_BASEALPHAENVMAPMASK ((packedCombo / 64u) % 2u)
#define OPT_SELFILLUM ((packedCombo / 128u) % 2u)
#define OPT_VERTEXCOLOR ((packedCombo / 256u) % 2u)
#define OPT_SELFILLUM_ENVMAPMASK_ALPHA ((packedCombo / 1024u) % 2u)
#define OPT_DETAIL_BLEND_MODE ((packedCombo / 2048u) % 10u)
#define OPT_BLENDTINTBYBASEALPHA ((packedCombo / 245760u) % 2u)
#define OPT_ENVMAPFRESNEL ((packedCombo / 1966080u) % 2u)
#define OPT_HEIGHT_FOG ((packedCombo / 3932160u) % 2u)
#if SOURCE_PS20B
// ps20b inserts SRGB_INPUT_ADAPTER before DOPIXELFOG in its static radix.
#define OPT_SRGB_INPUT_ADAPTER ((packedCombo / 7864320u) % 2u)
#define OPT_DOPIXELFOG ((packedCombo / 15728640u) % 2u)
#else
#define OPT_DOPIXELFOG ((packedCombo / 7864320u) % 2u)
#endif
#define OPT_WRITEWATERFOGTODESTALPHA ((packedCombo / 2u) % 2u)
#endif
#else
#if DETAILTEXTURE
#define OPT_DETAILTEXTURE DETAILTEXTURE
#else
#define OPT_DETAILTEXTURE 0
#endif
#if DIFFUSELIGHTING
#define OPT_DIFFUSELIGHTING DIFFUSELIGHTING
#else
#define OPT_DIFFUSELIGHTING 0
#endif
#if ENVMAPMASK
#define OPT_ENVMAPMASK ENVMAPMASK
#else
#define OPT_ENVMAPMASK 0
#endif
#if BASEALPHAENVMAPMASK
#define OPT_BASEALPHAENVMAPMASK BASEALPHAENVMAPMASK
#else
#define OPT_BASEALPHAENVMAPMASK 0
#endif
#if SELFILLUM
#define OPT_SELFILLUM SELFILLUM
#else
#define OPT_SELFILLUM 0
#endif
#if VERTEXCOLOR
#define OPT_VERTEXCOLOR VERTEXCOLOR
#else
#define OPT_VERTEXCOLOR 0
#endif
#if SELFILLUM_ENVMAPMASK_ALPHA
#define OPT_SELFILLUM_ENVMAPMASK_ALPHA SELFILLUM_ENVMAPMASK_ALPHA
#else
#define OPT_SELFILLUM_ENVMAPMASK_ALPHA 0
#endif
#if DETAIL_BLEND_MODE
#define OPT_DETAIL_BLEND_MODE DETAIL_BLEND_MODE
#else
#define OPT_DETAIL_BLEND_MODE 0
#endif
#if BLENDTINTBYBASEALPHA
#define OPT_BLENDTINTBYBASEALPHA BLENDTINTBYBASEALPHA
#else
#define OPT_BLENDTINTBYBASEALPHA 0
#endif
#if ENVMAPFRESNEL
#define OPT_ENVMAPFRESNEL ENVMAPFRESNEL
#else
#define OPT_ENVMAPFRESNEL 0
#endif
#if HEIGHT_FOG
#define OPT_HEIGHT_FOG HEIGHT_FOG
#else
#define OPT_HEIGHT_FOG 0
#endif
#if DOPIXELFOG
#define OPT_DOPIXELFOG DOPIXELFOG
#else
#define OPT_DOPIXELFOG 0
#endif
#if WRITEWATERFOGTODESTALPHA
#define OPT_WRITEWATERFOGTODESTALPHA WRITEWATERFOGTODESTALPHA
#else
#define OPT_WRITEWATERFOGTODESTALPHA 0
#endif
#endif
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
#if defined(OFFLINE_COMBOS) || ENVMAPMASK
Texture2D<float4> envMask : register(t4);
SamplerState envMaskSampler : register(s4);
#endif
#endif
#if defined(OFFLINE_COMBOS) || DETAILTEXTURE
#if !defined(OFFLINE_COMBOS)
#include "detail.hlsli"
#else
float4 CombineDetail(float4 base, float4 detail, float factor)
{
    switch (OPT_DETAIL_BLEND_MODE)
    {
    case 0: base.rgb *= lerp(1.0f, 2.0f * detail.rgb, factor); break;
    case 1: base.rgb += factor * detail.rgb; break;
    case 2: base.rgb = lerp(base.rgb, detail.rgb, factor * detail.a); break;
    case 3: base = lerp(base, detail, factor); break;
    case 4: base.rgb = lerp(base.rgb, detail.rgb, factor * (1.0f - base.a)); base.a = detail.a; break;
    case 7: base.rgb *= lerp(1.0f, 2.0f * lerp(detail.r, detail.a, base.a), factor); break;
    case 8: base = lerp(base, base * detail, factor); break;
    case 9: base.a = lerp(base.a, base.a * detail.a, factor); break;
    }
    return base;
}
#endif
Texture2D<float4> detailTexture : register(t2);
SamplerState detailSampler : register(s2);
#endif
#if defined(OFFLINE_COMBOS) || SELFILLUM
Texture2D<float4> selfIllumMask : register(t11);
SamplerState selfIllumSampler : register(s11);
#endif

float4 main(
#if LIGHTING_PREVIEW == 2
            out float4 previewNormal : SV_Target1, out float4 previewPosition : SV_Target2,
            out float4 previewFlags : SV_Target3,
#endif
#if SEAMLESS_BASE
            float3 baseProjection : TEXCOORD8,
#endif
#if SEAMLESS_DETAIL
            float3 detailProjection : TEXCOORD6,
#endif
#if SEAMLESS_BASE || SEAMLESS_DETAIL
            float3 projectionWeights : TEXCOORD7,
#endif
            Varyings input) : SV_Target0
{
#if SEAMLESS_BASE
    float4 base = projectionWeights.x * baseTexture.Sample(baseSampler, baseProjection.yz)
                + projectionWeights.y * baseTexture.Sample(baseSampler, baseProjection.zx)
                + projectionWeights.z * baseTexture.Sample(baseSampler, baseProjection.xy);
#else
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
#endif
#if defined(OFFLINE_COMBOS) && SOURCE_PS20B
    if (OPT_SRGB_INPUT_ADAPTER)
        base.rgb = pow(abs(base.rgb), 2.2f);
#elif SRGB_INPUT_ADAPTER
    base.rgb = pow(abs(base.rgb), 2.2f);
#endif
    float4 detail = 0;
    float factor = c[4].w;
#if defined(OFFLINE_COMBOS) || DETAILTEXTURE
    if (OPT_DETAILTEXTURE)
    {
#if SEAMLESS_DETAIL
        detail = projectionWeights.x * detailTexture.Sample(detailSampler, detailProjection.yz)
               + projectionWeights.y * detailTexture.Sample(detailSampler, detailProjection.zx)
               + projectionWeights.z * detailTexture.Sample(detailSampler, detailProjection.xy);
#else
        detail = detailTexture.Sample(detailSampler, input.uv.zw);
#endif
        detail.rgb *= c[10].rgb;
        base = CombineDetail(base, detail, factor);
    }
#endif
    float3 lighting = 1.0f;
    if (OPT_VERTEXCOLOR || OPT_DIFFUSELIGHTING)
        lighting = input.color.rgb;
#if FLASHLIGHT
    float3 flash = FlashDiffuse(input.worldAndFog.xyz, input.worldNormal, input.flashPosition,
                                c[23].xyz, c[22], OPT_DIFFUSELIGHTING != 0, input.position.xy);
    lighting = lighting * c[0].a + flash;
#endif
    if (OPT_BLENDTINTBYBASEALPHA)
        lighting *= lerp(1.0f, c[1].rgb, base.a);
    else
        lighting *= c[1].rgb;
    if (OPT_VERTEXCOLOR && OPT_DIFFUSELIGHTING)
        base.rgb *= input.color.rgb;
    float3 rgb = base.rgb * lighting;
    if (OPT_DETAILTEXTURE && OPT_DETAIL_BLEND_MODE == 5)
        rgb += factor * detail.rgb;
    else if (OPT_DETAILTEXTURE && OPT_DETAIL_BLEND_MODE == 6)
    {
        if (factor > 0.5f)
            rgb += min(1.0f, (1.0f / factor) * max(0.0f, detail.rgb - (1.0f - factor)));
        else
            rgb += 2.0f * factor * 2.0f * max(0.0f, detail.rgb - 0.5f);
    }
#if defined(OFFLINE_COMBOS) || SELFILLUM
    if (OPT_SELFILLUM)
    {
        float3 mask = selfIllumMask.Sample(selfIllumSampler, input.uv.xy).rgb;
        rgb = lerp(rgb, c[4].rgb * base.rgb, lerp(base.aaa, mask, c[3].w));
    }
#endif
    float alpha = c[1].a;
    if (!OPT_SELFILLUM && !OPT_BASEALPHAENVMAPMASK)
        alpha *= lerp(1.0f, base.a, c[20].w);
    alpha = lerp(alpha, alpha * input.color.a, c[12].w);
#if CUBEMAP
    float3 reflectMask = 1;
#if defined(OFFLINE_COMBOS) || ENVMAPMASK
    if (OPT_ENVMAPMASK)
    {
        float4 envTexel = envMask.Sample(envMaskSampler, input.uv.xy);
        reflectMask = envTexel.rgb;
        if (OPT_SELFILLUM_ENVMAPMASK_ALPHA)
        {
            float brightness = 8.0f * envTexel.a;
            rgb = max(0.0f, 1.0f - brightness) * rgb + brightness * c[4].rgb * base.rgb;
        }
    }
#endif
    if (OPT_BASEALPHAENVMAPMASK)
        reflectMask = saturate(c[7].w * pow(abs(base.a), c[13].w) + c[7].z);
    if (OPT_ENVMAPFRESNEL)
    {
        float f = 1.0f - saturate(dot(normalize(input.worldNormal), normalize(input.eyeVector)));
        reflectMask *= c[13].y * pow(abs(f), c[13].z) + c[13].x;
    }
    rgb += ModelReflection(input.worldNormal, input.eyeVector, reflectMask);
#endif
#if LIGHTING_PREVIEW == 1
    float intensity = 0.7f + 0.25f * dot(input.worldNormal, normalize(float3(1, 2, -0.5f)));
    return FinalOutput(intensity * base.rgb, alpha, 0);
#elif LIGHTING_PREVIEW == 2
    TestAlpha(alpha);
    previewNormal = float4(input.worldNormal, alpha);
    previewPosition = float4(input.worldAndFog.xyz, alpha);
    previewFlags = 1;
    return float4(base.rgb, alpha);
#elif LIGHTING_PREVIEW == 3
    return float4(normalize(input.worldNormal), input.worldAndFog.w);
#else
    float4 fogParams = c[21];
    fogParams.z *= c[19].x;
    float fog = OPT_DOPIXELFOG ? RadialFog(input.worldAndFog.xy, c[20].xy, fogParams) : input.worldAndFog.w;
    if (OPT_HEIGHT_FOG)
        fog = saturate(fog + pow(saturate(input.worldAndFog.z * c[5].x + c[5].y), c[5].z));
    if (OPT_WRITEWATERFOGTODESTALPHA)
        alpha = WaterAlpha(c[21].y, input.worldAndFog.z, c[19].y);
    return FinalOutput(rgb, alpha, fog);
#endif
}
#endif
