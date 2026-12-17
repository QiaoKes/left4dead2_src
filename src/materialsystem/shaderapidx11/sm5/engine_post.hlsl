// 491f7e1 engine_post_ps2x.fxc, PC gameplay and tool output.
// s0 is the downsampled bloom buffer. The full framebuffer is s1.
#include "source.hlsli"
#include "combo_index.hlsli"
Texture2D<float4> framebuffer : register(t1);
SamplerState framebufferSampler : register(s1);
#if COL_CORRECT_NUM_LOOKUPS > 0
Texture3D<float4> lookup[COL_CORRECT_NUM_LOOKUPS] : register(t2);
SamplerState lookupSampler[COL_CORRECT_NUM_LOOKUPS] : register(s2);
#endif
#if NOISE_ENABLE
Texture2D<float4> noiseTexture : register(t6);
SamplerState noiseSampler : register(s6);
#endif
#if VIGNETTE_ENABLE
Texture2D<float4> vignette : register(t7);
SamplerState vignetteSampler : register(s7);
#endif

// engine_post_ps20b.inc: the dynamic stride is 1024.
float3 PostLinear(float3 rgb)
{
    float3 hi = pow(abs((rgb + 0.055f) / 1.055f), 2.4f);
    return rgb <= 0.04045f ? rgb / 12.92f : hi;
}

float4 PostBloom(float2 uv)
{
    float4 bloom = baseTexture.Sample(baseSampler, uv);
    if (packedCombo & 2048u)
        bloom.rgb = pow(abs(bloom.rgb), 1.0f / 2.2f);
    return bloom;
}

float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
    float4 coords = float4(uv * c[2].wz + c[2].xy, uv);
    float4 bloom = PostBloom(uv);
#if VOMIT_ENABLE
    float3 refractParams = bloom.xyz;
    coords += c[11].a * (refractParams.xyxy - 0.5f);
    float4 normalized = c[13].xyxy * coords + c[13].zwzw;
    normalized = min(2.0f - normalized, abs(normalized));
    coords = c[14].xyxy * normalized + c[14].zwzw;
    bloom = PostBloom(coords.zw);
#endif
    float3 rgb = framebuffer.Sample(framebufferSampler, coords.xy).rgb;
#if CONVERT_FROM_LINEAR
    rgb = SrgbLinearToGamma(rgb);
#else
    if (packedCombo & 2048u)
        rgb = pow(saturate(rgb), 1.0f / 2.2f);
#endif
#if VOMIT_ENABLE
    float3 tint = lerp(c[11].rgb, c[12].rgb, refractParams.z);
    rgb *= lerp(1.0f, tint, refractParams.z);
    rgb = lerp(rgb, tint * bloom.aaa, refractParams.z);
#endif
#if LOCAL_CONTRAST_ENABLE
    float luminance = dot(rgb, float3(0.299f, 0.587f, 0.114f));
    float2 center = 2.0f * (c[13].xy * uv + c[13].zw) - 1.0f;
    float edge = smoothstep(c[9].x, c[9].y, length(center));
    float mask = lerp(c[8].x, c[9].z, edge);
    rgb += max(mask * (luminance - bloom.aaa), -1.0f + step(0.0f, mask));
#if BLURRED_VIGNETTE_ENABLE
    rgb = lerp(rgb, bloom.aaa, edge * c[8].z);
#endif
#endif
    rgb += c[5].x * bloom.rgb;
    float3 fade = lerp(c[15].rgb, c[15].rgb * rgb, c[16].y);
    rgb = lerp(rgb, fade, c[15].a);
    if (packedCombo & 512u)
    {
        float luma = saturate(dot(rgb, float3(0.3f, 0.59f, 0.11f)));
        rgb = lerp(saturate(rgb), luma.xxx, saturate(c[16].x));
    }
#if COL_CORRECT_NUM_LOOKUPS > 0
    else
    {
        float3 lookupUV = rgb * (31.0f / 32.0f) + 0.5f / 32.0f;
        rgb *= c[3].x;
        [unroll] for (int i = 0; i < COL_CORRECT_NUM_LOOKUPS; ++i)
            rgb += lookup[i].Sample(lookupSampler[i], lookupUV).rgb * c[4][i];
    }
#endif
#if VIGNETTE_ENABLE
    float opacity = vignette.Sample(vignetteSampler, uv * 0.96875f + 0.015625f).r;
    rgb *= lerp(1.0f, saturate(opacity * 0.55f + 0.46f), c[10].y);
#endif
#if NOISE_ENABLE
    float2 noiseUV;
    noiseUV.x = noiseTexture.Sample(noiseSampler, uv * 10.0f + c[7].x).g;
    noiseUV.y = noiseTexture.Sample(noiseSampler, uv.yx * 20.0f - c[7].x).g;
    float noiseValue = noiseTexture.Sample(noiseSampler, noiseUV).g;
    float lum = saturate(dot(rgb, float3(0.2125f, 0.7154f, 0.0721f)));
    float scale = 0.2f + 0.8f * saturate(pow(abs(1.0f - lum), 12.0f));
    rgb += (noiseValue * 0.3f - 0.15f) * c[6].x * scale;
#endif
    rgb = lerp(rgb, 0.0f, c[10].x);
    if (packedCombo & 256u)
        rgb = SrgbLinearToGamma(pow(abs(PostLinear(rgb)), 1.0f / 1.2f));
    if (packedCombo & 4u)
        rgb = PostLinear(rgb);
    if (packedCombo & 4096u)
        rgb = pow(abs(rgb), 2.2f);
    TestAlpha(1);
    return float4(rgb, 1);
}
