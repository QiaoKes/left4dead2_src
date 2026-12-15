// 491f7e1 non-flashlight vertexlit_and_unlit_generic_bump, PC PS20b/30.
#define MODEL_BUMP 1
#define SOURCE_FLEX 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
#include "vertex_lighting.hlsli"
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
    float3 world = SkinnedPosition(input, rows);
    SetPosition(result, Project(float4(world, 1), 8), world);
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
#else
        if (j < NUM_LIGHTS)
#endif
            result.attenuation[j] = VertexAttenuation(j, world);
    }
#endif
    return result;
}
#else
Texture2D<float4> normalMap : register(t3);
SamplerState normalSampler : register(s3);
#if FLASHLIGHT
#define FLASH_COOKIE t7
#define FLASH_SAMPLER s7
#define FLASH_DEPTH t8
#define FLASH_DEPTH_SAMPLER s8
#define FLASH_NOISE t6
#define FLASH_NOISE_SAMPLER s6
#include "flashlight.hlsli"
#endif
#if DETAILTEXTURE
#include "detail.hlsli"
Texture2D<float4> detailTexture : register(t2);
SamplerState detailSampler : register(s2);
#endif
#if LIGHTWARPTEXTURE
Texture2D<float4> diffuseWarp : register(t9);
SamplerState diffuseWarpSampler : register(s9);
#endif
#if CUBEMAP
#include "model_environment.hlsli"
#endif

float3 Diffuse(float3 n, float3 world, float3 position, float3 color, float attenuation)
{
    float ndotl = dot(n, normalize(position - world));
#if HALFLAMBERT
    ndotl = saturate(ndotl * 0.5f + 0.5f);
#if !LIGHTWARPTEXTURE
    ndotl *= ndotl;
#endif
#else
    ndotl = saturate(ndotl);
#endif
#if LIGHTWARPTEXTURE
    return color * attenuation * 2.0f * diffuseWarp.Sample(diffuseWarpSampler, float2(ndotl, 0)).rgb;
#else
    return color * attenuation * ndotl;
#endif
}

float4 main(Varyings input) : SV_Target0
{
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
#if DETAILTEXTURE
    base = CombineDetail(base, detailTexture.Sample(detailSampler, input.uv.zw), c[4].w);
#endif
    float4 normalTexel = normalMap.Sample(normalSampler, input.uv.xy);
    float3 local = normalTexel.xyz * 2.0f - 1.0f;
    float3 tangent = input.worldTangent.xyz;
    float3 binormal = cross(input.worldNormal, tangent) * input.worldTangent.w;
    float3 rawNormal = local.x * tangent + local.y * binormal + local.z * input.worldNormal;
    float3 n = normalize(rawNormal);
    float3 world = input.worldAndFog.xyz;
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
#if LIGHTWARPTEXTURE
    lighting *= 2.0f * diffuseWarp.Sample(diffuseWarpSampler, float2(0.5f * length(lighting), 0)).rgb;
#endif
#elif !DIFFUSELIGHTING
    float3 lighting = 1;
#else
    float3 lighting = 0;
#if AMBIENT_LIGHT
    float3 sq = n * n;
    lighting += sq.x * c[n.x < 0 ? 6 : 5].rgb +
                sq.y * c[n.y < 0 ? 8 : 7].rgb +
                sq.z * c[n.z < 0 ? 10 : 9].rgb;
#endif
    // common_vertexlitgeneric_dx9.h packs the fourth light into .w.
#if NUM_LIGHTS > 0
    lighting += Diffuse(n, world, c[14].xyz, c[13].rgb, input.attenuation.x);
#endif
#if NUM_LIGHTS > 1
    lighting += Diffuse(n, world, c[16].xyz, c[15].rgb, input.attenuation.y);
#endif
#if NUM_LIGHTS > 2
    lighting += Diffuse(n, world, c[18].xyz, c[17].rgb, input.attenuation.z);
#endif
#if NUM_LIGHTS > 3
    lighting += Diffuse(n, world, float3(c[16].w, c[17].w, c[18].w),
                         float3(c[13].w, c[14].w, c[15].w), input.attenuation.w);
#endif
#endif
#if BLENDTINTBYBASEALPHA
    lighting *= lerp(1.0f, c[1].rgb, base.a);
#else
    lighting *= c[1].rgb;
#endif
#if SELFILLUM
    float alpha = c[1].a;
#else
    float alpha = lerp(1.0f, base.a, c[20].w) * c[1].a;
#endif
    float4 params = c[21];
    params.z *= c[19].x;
    float fog = FogFactor(input, c[20].xy, params);
#if WRITEWATERFOGTODESTALPHA
    alpha = WaterAlpha(c[21].y, world.z, c[19].y);
#endif
    float3 rgb = base.rgb * lighting;
#if SELFILLUM
    rgb = lerp(rgb, c[4].rgb * base.rgb, base.a);
#endif
#if CUBEMAP
    float mask = 1;
#if NORMALMAPALPHAENVMAPMASK
    mask = normalTexel.a;
#endif
    rgb += ModelReflection(rawNormal, c[20].xyz - world, mask.xxx);
#endif
    return FinalOutput(rgb, alpha, fog);
}
#endif
