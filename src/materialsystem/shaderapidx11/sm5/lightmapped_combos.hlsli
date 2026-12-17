// PC lightmappedgeneric_ps20[b].inc share the same mixed-radix layout.
// Only CUBEMAP and LIGHTING_PREVIEW change interpolators or render targets.
#include "combo_index.hlsli"
#define LM_BIT(weight) ((packedCombo / weight) & 1u)
Texture2D<float4> lightmap : register(t1);
SamplerState lightmapSampler : register(s1);
#if CUBEMAP
TextureCube<float4> environment : register(t2);
SamplerState environmentSampler : register(s2);
#endif
Texture2D<float4> blendMask : register(t3);
SamplerState blendSampler : register(s3);
Texture2D<float4> bumpMap : register(t4);
SamplerState bumpSampler : register(s4);
// The second bump map and the environment mask share slot 5.
Texture2D<float4> secondary : register(t5);
SamplerState secondarySampler : register(s5);
Texture2D<float4> warp : register(t6);
SamplerState warpSampler : register(s6);
Texture2D<float4> secondBase : register(t7);
SamplerState secondSampler : register(s7);
Texture2D<float4> bumpMask : register(t8);
SamplerState bumpMaskSampler : register(s8);
Texture2D<float4> detailTexture : register(t12);
SamplerState detailSampler : register(s12);

float4 WorldSample(Texture2D<float4> tex, SamplerState samp, float2 uv, Varyings input)
{
    float4 color = 0;
    if (LM_BIT(196608u))
    {
        float3 p = input.blendAndBump.yzw;
        color = input.color.r * tex.Sample(samp, p.zy) + input.color.g * tex.Sample(samp, p.xz)
             + input.color.b * tex.Sample(samp, p.xy);
    }
    else color = tex.Sample(samp, uv);
    return color;
}

float4 main(
#if LIGHTING_PREVIEW == 2
    out float4 previewNormal : SV_Target1, out float4 previewPosition : SV_Target2,
    out float4 previewFlags : SV_Target3,
#endif
    Varyings input) : SV_Target0
{
    bool contrast = LM_BIT(1u), fast = LM_BIT(2u), water = LM_BIT(4u);
    bool masked = LM_BIT(8u), twoBases = LM_BIT(16u);
    uint bump = (packedCombo / 32u) % 3u;
    bool twoBumps = LM_BIT(96u), envMask = LM_BIT(384u), alphaEnv = LM_BIT(768u);
    bool emissive = LM_BIT(1536u), normalEnv = LM_BIT(3072u), directional = LM_BIT(6144u);
    bool noFirstEnv = LM_BIT(12288u), noSecondEnv = LM_BIT(24576u);
    bool warpLighting = LM_BIT(49152u), fancy = LM_BIT(98304u);
    bool seamless = LM_BIT(196608u), maskedBump = LM_BIT(393216u);
    uint detailMode = (packedCombo / 786432u) % 13u;
    bool blendTint = LM_BIT(40894464u), pixelFog = LM_BIT(81788928u);

    float4 base = WorldSample(baseTexture, baseSampler, input.uv.xy, input);
    float factor = masked ? 0.5f : input.blendAndBump.x;
    float blendedAlpha = base.a;
    if (twoBases)
    {
        if (fancy && !emissive && !normalEnv)
        {
            float2 m = blendMask.Sample(blendSampler, input.maskUV).rg;
            float2 range = m.g + float2(-m.r, m.r);
            if (!masked) range = saturate(range);
            factor = smoothstep(range.x, range.y, factor);
        }
        float4 layer = WorldSample(secondBase, secondSampler, input.uv.xy, input);
        base.rgb = lerp(base.rgb, layer.rgb, factor);
        blendedAlpha = lerp(base.a, layer.a, factor);
    }

    float3 mask = 1;
    float4 n = float4(0, 0, 1, 1);
    if (bump || normalEnv)
    {
        float2 uv = input.blendAndBump.yz;
        n = WorldSample(bumpMap, bumpSampler, uv, input);
        if (bump == 1) n.xyz = n.xyz * 2 - 1;
        if (bump && noFirstEnv) n.a = 0;
        if (bump && twoBumps)
        {
            float4 other = secondary.Sample(secondarySampler, maskedBump ? input.maskUV : uv);
            if (bump == 1) other.xyz = other.xyz * 2 - 1;
            if (noSecondEnv) other.a = 0;
            if (maskedBump)
            {
                float4 m = bumpMask.Sample(bumpMaskSampler, input.uv.xy);
                n.xyz = lerp(2 * m.xyz - 1, normalize(n.xyz + other.xyz), m.a);
                mask = m.aaa;
            }
            else
                n.xyz = lerp(n.xyz, other.xyz, factor);
        }
        if (normalEnv) mask *= n.a;
    }
    if (!twoBumps && envMask) mask *= secondary.Sample(secondarySampler, input.maskUV).rgb;
    if (alphaEnv) mask *= 1 - blendedAlpha;

    float4 albedo = base;
    float4 detail = 1;
    float amount = c[8].w;
    if (detailMode != 12)
    {
        detail = detailTexture.Sample(detailSampler, input.detailUV);
#if !SOURCE_PS20
        detail.rgb *= c[8].rgb;
#endif
        switch (detailMode)
        {
        case 0: albedo.rgb *= lerp(1.0f, 2 * detail.rgb, amount); break;
        case 1: albedo.rgb += amount * detail.rgb; break;
        case 2: albedo.rgb = lerp(albedo.rgb, detail.rgb, amount * detail.a); break;
        case 3: albedo = lerp(albedo, detail, amount); break;
        case 4: albedo.rgb = lerp(albedo.rgb, detail.rgb, amount * (1 - base.a)); albedo.a = detail.a; break;
        case 7:
            albedo.rgb *= lerp(1.0f, 2 * lerp(detail.r, detail.a, base.a), amount);
            if (!masked && !twoBases && !emissive) mask *= 2 * lerp(detail.g, detail.b, base.a);
            break;
        case 8: albedo = lerp(albedo, albedo * detail, amount); break;
        case 9: albedo.a *= lerp(1.0f, detail.a, amount); break;
        case 11: albedo.rgb *= dot(detail.rgb, float3(2, 2, 2) / 3.0f); break;
        }
    }
    if (!seamless) albedo.rgb *= input.color.rgb;
    float alpha = input.color.a;
    if (!emissive && !alphaEnv) alpha *= base.a;
    float3 tint = blendTint ? lerp(c[12].aaa, c[12].rgb, albedo.a) : c[12].rgb;
    float3 page = lightmap.Sample(lightmapSampler, input.uv.zw).rgb;
    float3 lighting = page * tint;
    if (bump && directional)
    {
        const float3x3 basis = float3x3(0.81649661f, 0, 0.57735026f,
            -0.40824834f, 0.70710677f, 0.57735026f, -0.40824822f, -0.70710683f, 0.57735026f);
        float3 dp = saturate(mul(basis, n.xyz));
        float3 weights = bump == 2 ? n.xyz : dp * dp;
        if (detailMode == 10) weights *= 2 * detail.rgb;
        lighting = weights.x * page + weights.y * lightmap.Sample(lightmapSampler, input.lightmap23.xy).rgb
                 + weights.z * lightmap.Sample(lightmapSampler, input.lightmap23.zw).rgb;
        if (bump == 2)
        {
            lighting *= c[1].x * tint;
            n.xyz = normalize(mul(weights, basis));
        }
        else lighting *= tint / max(1e-8f, dot(weights, float3(1, 1, 1)));
    }
#if CUBEMAP || LIGHTING_PREVIEW
    float3 worldNormal = n.x * input.tangentS + n.y * input.tangentT + n.z * input.worldNormal;
#endif
#if LIGHTING_PREVIEW == 3
    return float4(worldNormal, input.worldAndFog.w);
#elif LIGHTING_PREVIEW == 2
    TestAlpha(alpha);
    previewNormal = float4(worldNormal, input.worldAndFog.w);
    previewPosition = float4(input.worldAndFog.xyz, alpha);
    previewFlags = float4(1, 1, 1, alpha);
    return float4(albedo.rgb, alpha);
#elif LIGHTING_PREVIEW == 1
    TestAlpha(alpha);
    float intensity = 0.7f + 0.25f * dot(worldNormal, normalize(float3(1, 2, -0.5f)));
    return float4(albedo.rgb * intensity, alpha);
#else
    if (warpLighting && !seamless)
        lighting *= 2 * warp.Sample(warpSampler, float2(0.5f * length(lighting), 0)).rgb;
    float3 rgb = albedo.rgb * lighting;
    if (emissive)
        rgb = lerp(rgb, fast ? albedo.rgb : c[7].rgb * albedo.rgb, base.a);
    if (detailMode == 5) rgb += amount * detail.rgb;
    if (detailMode == 6)
    {
        if (amount > 0.5f) rgb += saturate((detail.rgb + amount - 1) / amount);
        else rgb += 4 * amount * max(0.0f, detail.rgb - 0.5f);
    }
#if CUBEMAP
    float3 eye = c[10].xyz - input.worldAndFog.xyz;
    float3 direction = 2 * dot(worldNormal, eye) * worldNormal - dot(worldNormal, worldNormal) * eye;
    float3 specular = c[30].z * environment.Sample(environmentSampler, direction).rgb * mask * c[0].rgb;
    if (fast)
    {
        if (contrast) specular *= specular;
    }
    else
    {
        specular = lerp(specular, specular * specular, c[2].rgb);
        float grey = dot(specular, float3(0.299f, 0.587f, 0.114f));
        specular = lerp(grey.xxx, specular, c[3].rgb);
        float f = 1 - dot(worldNormal, normalize(eye));
        specular *= f * f * f * f * f * c[4].b + c[4].a;
    }
    rgb += specular;
#endif
    if (water) alpha = WaterAlpha(c[11].y, input.worldAndFog.z, c[22].x);
    float fog = pixelFog ? RadialFog(input.worldAndFog.xy, c[10].xy, c[11]) : input.worldAndFog.w;
    return FinalOutput(rgb, alpha, fog);
#endif
}
