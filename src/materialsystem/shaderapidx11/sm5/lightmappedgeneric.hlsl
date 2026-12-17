// 491f7e1 lightmappedgeneric_vs20.fxc and lightmappedgeneric_ps2_3_x.h.
// One or two base textures, non-directional or three directional pages.
#define LIGHTMAPPED 1
#if (LIGHTING_PREVIEW || PARALLAX_MAPPING) && !TANGENTSPACE
#undef TANGENTSPACE
#define TANGENTSPACE 1
#endif
#include "source.hlsli"

#ifdef VERTEX_STAGE
#if defined(OFFLINE_COMBOS)
#include "combo_index.hlsli"
#endif
#if TANGENTSPACE || SEAMLESS
float3 WorldAxis(float3 v)
{
    return float3(dot(v, c[58].xyz), dot(v, c[59].xyz), dot(v, c[60].xyz));
}
#endif
#if SEAMLESS && !TANGENTSPACE
Varyings main(VertexInput input, float3 normal : NORMAL0)
#else
Varyings main(VertexInput input)
#endif
{
    Varyings result = (Varyings)0;
    float4 position = float4(input.position, 1);
    SetPosition(result, Project(position, 4), ModelToWorld(position));
#if TANGENTSPACE
    result.tangentS = WorldAxis(input.tangentS);
    result.tangentT = WorldAxis(input.tangentT);
    result.worldNormal = WorldAxis(input.normal);
#endif
#if defined(OFFLINE_COMBOS)
    // lightmappedgeneric_vs20.inc and vs30.inc use the same bit positions.
    bool fast = (packedCombo & 1u) != 0;
    bool bump = (packedCombo & 8u) != 0;
    bool detail = (packedCombo & 16u) != 0;
    bool fancy = (packedCombo & 2048u) != 0;
    bool emissive = (packedCombo & 4096u) != 0;
    result.uv.xy = fast ? input.uv : TransformUV(input.uv, 48);
    result.uv.zw = input.uv1;
    result.detailUV = fast ? input.uv : TransformUV(input.uv, 50);
    // DETAILORBUMPCOORDS is shared. When detail is enabled the spare
    // lightmap components take the bump transform or the blend mask.
    float2 extra = fast ? input.uv : TransformUV(input.uv, 14);
    result.blendAndBump.yz = !detail ? result.detailUV :
        (bump && !emissive && !fancy ? extra : result.uv.xy);
    if (fancy) result.maskUV = extra.yx;
    if (packedCombo & (2u | 1024u))
        result.maskUV = fast ? input.uv : TransformUV(input.uv, 52);
#else
#if ENVMAP_MASK || BUMPMASK
#if FASTPATH
    result.maskUV = input.uv;
#else
    result.maskUV = TransformUV(input.uv, 52);
#endif
#endif
#if FASTPATH
    result.uv.xy = input.uv;
#else
    result.uv.xy = TransformUV(input.uv, 48);
#endif
    result.uv.zw = input.uv1;
#if DETAILTEXTURE
#if FASTPATH
    result.detailUV = input.uv;
#else
    result.detailUV = TransformUV(input.uv, 50);
#endif
#endif
#endif
#if DIFFUSEBUMPMAP
    // DX9 packs lightmap2.yx then swaps back in ComputeBumpedLightmapCoordinates.
    result.uv.zw += input.pageOffset;
    result.lightmap23.xy = result.uv.zw + input.pageOffset;
    result.lightmap23.zw = result.lightmap23.xy + input.pageOffset;
#endif
#if !defined(OFFLINE_COMBOS)
#if BUMPMAP || DIFFUSEBUMPMAP || NORMALMAPALPHAENVMAPMASK
#if DETAILTEXTURE && FANCY_BLENDING
    // common_lightmappedgeneric_fxc.h BUMPCOORDS uses base UVs when
    // the blend mask occupies the spare lightmap components.
    result.blendAndBump.yz = result.uv.xy;
#elif FASTPATH
    result.blendAndBump.yz = input.uv;
#elif DETAILTEXTURE
    result.blendAndBump.yz = TransformUV(input.uv, 14);
#else
    result.blendAndBump.yz = TransformUV(input.uv, 50);
#endif
#endif
#if FANCY_BLENDING
    // FANCYBLENDMASKCOORDS writes .wz, the PS samples .zw.
#if FASTPATH
    result.maskUV = input.uv.yx;
#else
    result.maskUV = TransformUV(input.uv, 14).yx;
#endif
#endif
#endif
    result.color = float4(1, 1, 1, c[47].a);
#if defined(OFFLINE_COMBOS)
#if VERTEXCOLOR || VERTEXALPHATEXBLENDFACTOR
    if (packedCombo & 64u)
    {
        result.color.rgb = input.color.rgb;
        if (!(packedCombo & 128u)) result.color.a *= input.color.a;
    }
    if (packedCombo & 128u) result.blendAndBump.x = input.color.a;
#endif
    // Emulate legacy fixed-function fog with the same interpolated factor.
    if (!(packedCombo & 32768u))
        result.worldAndFog.w = RadialFog(result.worldAndFog.xy, c[2].xy, c[16]);
#else
#if VERTEXCOLOR
    result.color.rgb = input.color.rgb;
#if !VERTEXALPHATEXBLENDFACTOR
    result.color.a *= input.color.a;
#endif
#endif
#if VERTEXALPHATEXBLENDFACTOR
    result.blendAndBump.x = input.color.a;
#endif
#endif
#if SEAMLESS
#if TANGENTSPACE
    float3 axis = normalize(result.worldNormal);
#else
    float3 axis = normalize(WorldAxis(normal));
#endif
    result.color.rgb = axis * axis;
    result.blendAndBump.yzw = result.worldAndFog.xyz * c[48].x;
#endif
#if LIGHTING_PREVIEW == 3
    result.worldAndFog.w = dot(c[12].xyz, result.worldAndFog.xyz - c[2].xyz);
#elif LIGHTING_PREVIEW == 2
    result.worldAndFog.w = Project(position, 4).z;
#endif
    return result;
}
#elif defined(OFFLINE_COMBOS)
#include "lightmapped_combos.hlsli"
#else
Texture2D<float4> lightmap : register(t1);
SamplerState lightmapSampler : register(s1);
#if CUBEMAP
TextureCube<float4> environment : register(t2);
SamplerState environmentSampler : register(s2);
#if ENVMAPMASK
Texture2D<float4> envMask : register(t5);
SamplerState envMaskSampler : register(s5);
#endif

float3 ReflectedLight(float3 n, float3 eye, float3 mask)
{
    float3 direction = 2.0f * dot(n, eye) * n - dot(n, n) * eye;
    float3 specular = c[30].z * environment.Sample(environmentSampler, direction).rgb * mask * c[0].rgb;
#if FASTPATH
#if FASTPATHENVMAPCONTRAST
    specular *= specular;
#endif
#else
    specular = lerp(specular, specular * specular, c[2].rgb);
    float grey = dot(specular, float3(0.299f, 0.587f, 0.114f));
    specular = lerp(grey.xxx, specular, c[3].rgb);
    float f = 1.0f - dot(n, normalize(eye));
    specular *= (f * f * f * f * f) * c[4].b + c[4].a;
#endif
    return specular;
}
#endif
#if DETAIL_BLEND_MODE != 12
#include "detail.hlsli"
Texture2D<float4> detailTexture : register(t12);
SamplerState detailSampler : register(s12);
#endif
#if BASETEXTURE2
Texture2D<float4> secondBase : register(t7);
SamplerState secondSampler : register(s7);
#endif

#if FANCY_BLENDING
Texture2D<float4> maskTexture : register(t3);
SamplerState maskSampler : register(s3);
#endif
#if DIFFUSEBUMPMAP
Texture2D<float4> bumpMap : register(t4);
SamplerState bumpSampler : register(s4);
#if BUMPMAP2
Texture2D<float4> secondBump : register(t5);
SamplerState secondBumpSampler : register(s5);
#endif

float3 BumpWeights(float3 normal)
{
#if BUMPMAP == 2
    return normal;
#else
    const float z = 0.57735025882720947f;
    float3 dp;
    dp.x = dot(normal, float3(0.81649661064147949f, 0, z));
    dp.y = dot(normal, float3(-0.40824833512306213f, 0.70710676908493042f, z));
    dp.z = dot(normal, float3(-0.40824821591377258f, -0.7071068286895752f, z));
    dp = saturate(dp);
    return dp * dp;
#endif
}
#endif

float4 main(Varyings input) : SV_Target0
{
#if SEAMLESS
    // PC common_lightmappedgeneric_fxc.h uses the interpolated weights directly.
    float3 p = input.blendAndBump.yzw;
    float4 base = input.color.r * baseTexture.Sample(baseSampler, p.zy)
                + input.color.g * baseTexture.Sample(baseSampler, p.xz)
                + input.color.b * baseTexture.Sample(baseSampler, p.xy);
#else
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
#endif
#if MASKEDBLENDING
    float factor = 0.5f;
#else
    float factor = input.blendAndBump.x;
#endif
#if FANCY_BLENDING && BASETEXTURE2
    float2 mask = maskTexture.Sample(maskSampler, input.maskUV).rg;
#if MASKEDBLENDING
    factor = smoothstep(mask.g - mask.r, mask.g + mask.r, factor);
#else
    factor = smoothstep(max(0.0f, mask.g - mask.r), min(1.0f, mask.g + mask.r), factor);
#endif
#endif
    float blendedAlpha = base.a;
#if BASETEXTURE2
    // The original uses blendedAlpha for environment masking only.
    float4 layer = secondBase.Sample(secondSampler, input.uv.xy);
    base.rgb = lerp(base.rgb, layer.rgb, factor);
    blendedAlpha = lerp(base.a, layer.a, factor);
#endif
#if DETAIL_BLEND_MODE != 12
    float4 detail = detailTexture.Sample(detailSampler, input.detailUV);
    detail.rgb *= c[8].rgb;
    float3 albedo = CombineDetail(base, detail, c[8].w).rgb * input.color.rgb;
#else
#if SEAMLESS
    float3 albedo = base.rgb;
#else
    float3 albedo = base.rgb * input.color.rgb;
#endif
#endif
    float3 tint = c[12].rgb;
#if BLENDTINTBYBASEALPHA
    tint = lerp(c[12].aaa, tint, base.a);
#endif
    float3 page1 = lightmap.Sample(lightmapSampler, input.uv.zw).rgb;
#if DIFFUSEBUMPMAP
    float2 bumpUV = input.blendAndBump.yz;
    float4 normalTexel = bumpMap.Sample(bumpSampler, bumpUV);
    float3 normal = normalTexel.rgb;
#if BUMPMAP == 1
    normal = normal * 2.0f - 1.0f;
#endif
#if BUMPMAP2
    float3 normal2 = secondBump.Sample(secondBumpSampler, bumpUV).rgb;
#if BUMPMAP == 1
    normal2 = normal2 * 2.0f - 1.0f;
#endif
    normal = lerp(normal, normal2, factor);
#endif
    float3 weights = BumpWeights(normal);
#if DETAIL_BLEND_MODE == 10
    weights *= 2.0f * detail.rgb;
#endif
    float3 page2 = lightmap.Sample(lightmapSampler, input.lightmap23.xy).rgb;
    float3 page3 = lightmap.Sample(lightmapSampler, input.lightmap23.zw).rgb;
    float3 lighting = weights.x * page1 + weights.y * page2 + weights.z * page3;
#if BUMPMAP == 2
    lighting *= c[1].x;
    lighting *= tint;
#else
    lighting *= tint / dot(weights, float3(1, 1, 1));
#endif
#else
    float3 lighting = page1 * tint;
#endif
    float alpha = input.color.a;
#if !SELFILLUM && !BASEALPHAENVMAPMASK
    alpha *= base.a;
#endif
#if WRITEWATERFOGTODESTALPHA
    alpha = WaterAlpha(c[11].y, input.worldAndFog.z, c[22].x);
#endif
    float3 diffuse = albedo * lighting;
#if SELFILLUM
#if FASTPATH
    diffuse = lerp(diffuse, albedo, base.a);
#else
    diffuse = lerp(diffuse, c[7].rgb * albedo, base.a);
#endif
#endif
#if DETAIL_BLEND_MODE == 5
    diffuse += c[8].w * detail.rgb;
#endif
#if CUBEMAP
    float3 reflectNormal = input.worldNormal;
#if BUMPMAP == 2
    // Reconstruct from the same responses used for lighting, including
    // TCOMBINE_SSBUMP_BUMP detail (lightmappedgeneric_ps2_3_x.h).
    normal = weights;
    normal = normalize(float3(0.81649661f * normal.x - 0.40824834f * normal.y - 0.40824822f * normal.z,
                              0.70710677f * normal.y - 0.70710683f * normal.z,
                              0.57735026f * (normal.x + normal.y + normal.z)));
#endif
#if BUMPMAP
    reflectNormal = normal.x * input.tangentS + normal.y * input.tangentT + normal.z * input.worldNormal;
#endif
    float3 reflectMask = 1;
#if NORMALMAPALPHAENVMAPMASK
    reflectMask = normalTexel.aaa;
#elif BASEALPHAENVMAPMASK
    reflectMask = 1.0f - blendedAlpha;
#elif ENVMAPMASK
    reflectMask = envMask.Sample(envMaskSampler, input.maskUV).rgb;
#endif
#if DETAIL_BLEND_MODE == 7 && !MASKEDBLENDING && !BASETEXTURE2 && !SELFILLUM
    reflectMask *= 2.0f * lerp(detail.g, detail.b, base.a);
#endif
    diffuse += ReflectedLight(reflectNormal, c[10].xyz - input.worldAndFog.xyz, reflectMask);
#endif
    return FinalOutput(diffuse, alpha, FogFactor(input, c[10].xy, c[11]));
}
#endif
