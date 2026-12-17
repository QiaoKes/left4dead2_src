// 491f7e1 vertexlit_and_unlit_generic_bump, PC PS20/20b/30.
#define MODEL_BUMP 1
#define SOURCE_FLEX 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
#if defined(OFFLINE_COMBOS)
#include "combo_index.hlsli"
#if SOURCE_VS30
#define VS_WORLD_NORMAL ((packedCombo / 64u) % 2u)
#define VS_PIXEL_FOG ((packedCombo / 256u) % 2u)
#else
#define VS_LIGHT_COUNT ((packedCombo / 4u) % 3u)
#define VS_CONTROL_FLOW ((packedCombo / 192u) % 2u)
#define VS_PIXEL_FOG ((packedCombo / 384u) % 2u)
#endif
#endif
#include "vertex_lighting.hlsli"
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
    float3 world = SkinnedPosition(input, rows);
    SetPosition(result, Project(float4(world, 1), 8), world);
#if defined(OFFLINE_COMBOS)
    if (VS_PIXEL_FOG) result.worldAndFog.w = 0;
#if SOURCE_VS30
    if (VS_WORLD_NORMAL)
        result.worldAndFog.w = dot(c[50].xyz, world - c[2].xyz);
#endif
#elif WORLD_NORMAL
    result.worldAndFog.w = dot(c[50].xyz, world - c[2].xyz);
#endif
    result.uv.xy = TransformUV(input.uv, 48);
    result.uv.zw = TransformUV(input.uv, 52);
    result.worldNormal = WorldNormal(input, rows);
#if COMPRESSED_VERTS
    float3 tangent = DecodeDirection(float2(input.normal.zw));
    float handedness = input.normal.w < 128u ? -1.0f : 1.0f;
#else
    float3 tangent = input.tangent.xyz;
    float handedness = input.tangent.w;
#endif
    tangent += input.flexNormal * c[13].x;
    result.worldTangent = float4(TransformDirection(tangent, rows), handedness);
#if STATICLIGHT3
    result.baked0 = pow(abs(input.staticLight * 2.0f), 2.2f);
    result.baked1 = pow(abs(input.staticLight2 * 2.0f), 2.2f);
    result.baked2 = pow(abs(input.staticLight3 * 2.0f), 2.2f);
#else
    [unroll] for (int j = 0; j < 4; ++j)
    {
#if SOURCE_VS30 || USE_STATIC_CONTROL_FLOW
        if (packedB[0][j] != 0)
#elif defined(VS_CONTROL_FLOW)
        if (VS_CONTROL_FLOW ? packedB[0][j] != 0 : j < int(VS_LIGHT_COUNT))
#else
        if (j < NUM_LIGHTS)
#endif
            result.attenuation[j] = VertexAttenuation(j, world);
    }
#endif
    return result;
}
#else
#if defined(OFFLINE_COMBOS)
#include "combo_index.hlsli"
#if SOURCE_PS20
#define OPT_WRITEWATERFOGTODESTALPHA ((packedCombo / 1u) % 2u)
#define OPT_NUM_LIGHTS ((packedCombo / 2u) % 3u)
#define OPT_AMBIENT_LIGHT ((packedCombo / 6u) % 2u)
#define OPT_DIFFUSELIGHTING ((packedCombo / 24u) % 2u)
#define OPT_LIGHTWARPTEXTURE ((packedCombo / 48u) % 2u)
#define OPT_SELFILLUM ((packedCombo / 96u) % 2u)
#define OPT_NORMALMAPALPHAENVMAPMASK ((packedCombo / 192u) % 2u)
#define OPT_HALFLAMBERT ((packedCombo / 384u) % 2u)
#define OPT_DETAILTEXTURE ((packedCombo / 1536u) % 2u)
#define OPT_DETAIL_BLEND_MODE ((packedCombo / 3072u) % 7u)
#define OPT_BLENDTINTBYBASEALPHA ((packedCombo / 43008u) % 2u)
#define OPT_WORLD_NORMAL 0
#define OPT_DOPIXELFOG 0
#else
#define OPT_WRITEWATERFOGTODESTALPHA ((packedCombo / 1u) % 2u)
#define OPT_NUM_LIGHTS ((packedCombo / 2u) % 5u)
#define OPT_AMBIENT_LIGHT ((packedCombo / 10u) % 2u)
#define OPT_DIFFUSELIGHTING ((packedCombo / 80u) % 2u)
#define OPT_LIGHTWARPTEXTURE ((packedCombo / 160u) % 2u)
#define OPT_SELFILLUM ((packedCombo / 320u) % 2u)
#define OPT_NORMALMAPALPHAENVMAPMASK ((packedCombo / 640u) % 2u)
#define OPT_HALFLAMBERT ((packedCombo / 1280u) % 2u)
#define OPT_DETAILTEXTURE ((packedCombo / 5120u) % 2u)
#define OPT_DETAIL_BLEND_MODE ((packedCombo / 10240u) % 7u)
#define OPT_BLENDTINTBYBASEALPHA ((packedCombo / 430080u) % 2u)
#if SOURCE_PS20B
#define OPT_WORLD_NORMAL 0
#define OPT_DOPIXELFOG ((packedCombo / 860160u) % 2u)
#else
#define OPT_WORLD_NORMAL ((packedCombo / 860160u) % 2u)
#define OPT_DOPIXELFOG ((packedCombo / 1720320u) % 2u)
#endif
#endif
#else
#ifndef WRITEWATERFOGTODESTALPHA
#define WRITEWATERFOGTODESTALPHA 0
#endif
#define OPT_WRITEWATERFOGTODESTALPHA WRITEWATERFOGTODESTALPHA
#ifndef NUM_LIGHTS
#define NUM_LIGHTS 0
#endif
#define OPT_NUM_LIGHTS NUM_LIGHTS
#ifndef AMBIENT_LIGHT
#define AMBIENT_LIGHT 0
#endif
#define OPT_AMBIENT_LIGHT AMBIENT_LIGHT
#ifndef DIFFUSELIGHTING
#define DIFFUSELIGHTING 0
#endif
#define OPT_DIFFUSELIGHTING DIFFUSELIGHTING
#ifndef LIGHTWARPTEXTURE
#define LIGHTWARPTEXTURE 0
#endif
#define OPT_LIGHTWARPTEXTURE LIGHTWARPTEXTURE
#ifndef SELFILLUM
#define SELFILLUM 0
#endif
#define OPT_SELFILLUM SELFILLUM
#ifndef NORMALMAPALPHAENVMAPMASK
#define NORMALMAPALPHAENVMAPMASK 0
#endif
#define OPT_NORMALMAPALPHAENVMAPMASK NORMALMAPALPHAENVMAPMASK
#ifndef HALFLAMBERT
#define HALFLAMBERT 0
#endif
#define OPT_HALFLAMBERT HALFLAMBERT
#ifndef DETAILTEXTURE
#define DETAILTEXTURE 0
#endif
#define OPT_DETAILTEXTURE DETAILTEXTURE
#ifndef BLENDTINTBYBASEALPHA
#define BLENDTINTBYBASEALPHA 0
#endif
#define OPT_BLENDTINTBYBASEALPHA BLENDTINTBYBASEALPHA
#ifndef WORLD_NORMAL
#define WORLD_NORMAL 0
#endif
#define OPT_WORLD_NORMAL WORLD_NORMAL
#ifndef DOPIXELFOG
#define DOPIXELFOG 0
#endif
#define OPT_DOPIXELFOG DOPIXELFOG
#endif
Texture2D<float4> normalMap : register(t3);
SamplerState normalSampler : register(s3);
#if FLASHLIGHT
#define OPT_FLASHLIGHT 1
#define FLASH_COOKIE t7
#define FLASH_SAMPLER s7
#define FLASH_DEPTH t8
#define FLASH_DEPTH_SAMPLER s8
#define FLASH_NOISE t6
#define FLASH_NOISE_SAMPLER s6
#include "flashlight.hlsli"
#else
#define OPT_FLASHLIGHT 0
#endif
#if defined(OFFLINE_COMBOS) || DETAILTEXTURE
#if defined(OFFLINE_COMBOS)
float4 CombineDetail(float4 base, float4 detail, float factor)
{
    switch (OPT_DETAIL_BLEND_MODE)
    {
    case 0: base.rgb *= lerp(1.0f, 2.0f * detail.rgb, factor); break;
    case 1: base.rgb += factor * detail.rgb; break;
    case 2: base.rgb = lerp(base.rgb, detail.rgb, factor * detail.a); break;
    case 3: base = lerp(base, detail, factor); break;
    case 4: base.rgb = lerp(base.rgb, detail.rgb, factor * (1.0f - base.a)); base.a = detail.a; break;
    }
    return base;
}
#else
#include "detail.hlsli"
#endif
Texture2D<float4> detailTexture : register(t2);
SamplerState detailSampler : register(s2);
#endif
#if defined(OFFLINE_COMBOS) || LIGHTWARPTEXTURE
Texture2D<float4> diffuseWarp : register(t9);
SamplerState diffuseWarpSampler : register(s9);
#endif
#if CUBEMAP
#include "model_environment.hlsli"
#endif

float3 Diffuse(float3 n, float3 world, float3 position, float3 color, float attenuation)
{
    float ndotl = dot(n, normalize(position - world));
    if (OPT_HALFLAMBERT)
    {
        ndotl = saturate(ndotl * 0.5f + 0.5f);
        if (!OPT_LIGHTWARPTEXTURE) ndotl *= ndotl;
    }
    else ndotl = saturate(ndotl);
    float3 response = ndotl.xxx;
#if defined(OFFLINE_COMBOS) || LIGHTWARPTEXTURE
    if (OPT_LIGHTWARPTEXTURE)
        response = 2.0f * diffuseWarp.Sample(diffuseWarpSampler, float2(ndotl, 0)).rgb;
#endif
    return color * attenuation * response;
}

float4 main(Varyings input) : SV_Target0
{
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
#if defined(OFFLINE_COMBOS) || DETAILTEXTURE
    if (OPT_DETAILTEXTURE)
        base = CombineDetail(base, detailTexture.Sample(detailSampler, input.uv.zw), c[4].w);
#endif
    float4 normalTexel = normalMap.Sample(normalSampler, input.uv.xy);
    float3 local = normalTexel.xyz * 2.0f - 1.0f;
    float3 tangent = input.worldTangent.xyz;
    float3 binormal = cross(input.worldNormal, tangent) * input.worldTangent.w;
    float3 rawNormal = local.x * tangent + local.y * binormal + local.z * input.worldNormal;
    float3 n = normalize(rawNormal);
    float3 world = input.worldAndFog.xyz;
    if (OPT_WORLD_NORMAL)
        return float4((OPT_DIFFUSELIGHTING || OPT_FLASHLIGHT) ? n : float3(0, 0, 1), input.worldAndFog.w);
#if FLASHLIGHT
    float3 lighting = FlashDiffuse(world, n, FlashProject(world, 24), c[23].xyz, c[22], true, input.position.xy);
#elif STATICLIGHT3
    // The model basis is rotated 90 degrees from the world lightmap basis.
    const float z = 0.57735025882720947f;
    float3 weights = saturate(float3(dot(local, float3(0, 0.81649661064147949f, z)),
                                    dot(local, float3(-0.70710676908493042f, -0.40824833512306213f, z)),
                                    dot(local, float3(0.7071068286895752f, -0.40824821591377258f, z))));
    weights *= weights;
    float3 lighting = weights.x * input.baked0 + weights.y * input.baked1 + weights.z * input.baked2;
#if defined(OFFLINE_COMBOS) || LIGHTWARPTEXTURE
    if (OPT_LIGHTWARPTEXTURE)
        lighting *= 2.0f * diffuseWarp.Sample(diffuseWarpSampler, float2(0.5f * length(lighting), 0)).rgb;
#endif
    if (!OPT_DIFFUSELIGHTING) lighting = 1;
#else
    float3 lighting = 1;
    if (OPT_DIFFUSELIGHTING)
    {
        lighting = 0;
        if (OPT_AMBIENT_LIGHT)
        {
            float3 sq = n * n;
            lighting += sq.x * c[n.x < 0 ? 6 : 5].rgb +
                        sq.y * c[n.y < 0 ? 8 : 7].rgb +
                        sq.z * c[n.z < 0 ? 10 : 9].rgb;
        }
        // common_vertexlitgeneric_dx9.h packs the fourth light into .w.
        if (OPT_NUM_LIGHTS > 0) lighting += Diffuse(n, world, c[14].xyz, c[13].rgb, input.attenuation.x);
        if (OPT_NUM_LIGHTS > 1) lighting += Diffuse(n, world, c[16].xyz, c[15].rgb, input.attenuation.y);
        if (OPT_NUM_LIGHTS > 2) lighting += Diffuse(n, world, c[18].xyz, c[17].rgb, input.attenuation.z);
        if (OPT_NUM_LIGHTS > 3)
            lighting += Diffuse(n, world, float3(c[16].w, c[17].w, c[18].w),
                                 float3(c[13].w, c[14].w, c[15].w), input.attenuation.w);
    }
#endif
    lighting *= OPT_BLENDTINTBYBASEALPHA ? lerp(1.0f, c[1].rgb, base.a) : c[1].rgb;
    float alpha = c[1].a;
    if (!OPT_SELFILLUM)
        alpha *= lerp(1.0f, base.a, c[20].w);
    float4 params = c[21];
    params.z *= c[19].x;
    float fog = OPT_DOPIXELFOG ? RadialFog(world.xy, c[20].xy, params) : input.worldAndFog.w;
    if (OPT_WRITEWATERFOGTODESTALPHA)
        alpha = WaterAlpha(c[21].y, world.z, c[19].y);
    float3 rgb = base.rgb * lighting;
    if (OPT_SELFILLUM)
        rgb = lerp(rgb, c[4].rgb * base.rgb, base.a);
#if CUBEMAP
    float mask = OPT_NORMALMAPALPHAENVMAPMASK ? normalTexel.a : 1;
    rgb += ModelReflection(rawNormal, c[20].xyz - world, mask.xxx);
#endif
    return FinalOutput(rgb, alpha, fog);
}
#endif
