// 491f7e1 BlurFilter_vs20.fxc / BlurFilter_ps2x.fxc. Preserve the
// positive and negative tap coordinates interpolated by kernel zero.
#if KERNEL == 0
#define BLUR_CROSS 1
#endif
#define DOPIXELFOG 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    SetPosition(result, float4(input.position, 1), 0.0f);
    result.uv.xy = input.uv;
#if BLUR_CROSS
    result.worldAndFog = input.uv.xyxy + float4(c[48].xy, -c[48].xy);
    result.color = input.uv.xyxy + float4(c[49].xy, -c[49].xy);
    result.middle = input.uv.xyxy + float4(c[50].xy, -c[50].xy);
#endif
    return result;
}
#else
float4 Pair(float4 uv)
{
    return saturate(baseTexture.Sample(baseSampler, uv.xy)) +
           saturate(baseTexture.Sample(baseSampler, uv.zw));
}

float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
#if BLUR_CROSS
    float4 result = saturate(baseTexture.Sample(baseSampler, uv)) * 0.2013f;
    result += Pair(input.worldAndFog) * 0.2185f;
    result += Pair(input.color) * 0.0821f;
    result += Pair(input.middle) * 0.0461f;
    result += Pair(float4(uv + c[0].xy, uv - c[0].xy)) * 0.0262f;
    result += Pair(float4(uv + c[1].xy, uv - c[1].xy)) * 0.0162f;
    result += Pair(float4(uv + c[2].xy, uv - c[2].xy)) * 0.0102f;
#else
#if KERNEL == 1
    const float weights[5] = {0.004433f, 0.296042f, 0.399050f, 0.296042f, 0.004433f};
    const float offsets[5] = {-3, -1.182425f, 0, 1.182425f, 3};
    const int taps = 5;
#elif KERNEL == 2
    const float weights[5] = {0.019827f, 0.320561f, 0.319224f, 0.320561f, 0.019827f};
    const float offsets[5] = {-3.096215f, -1.276878f, 0, 1.276878f, 3.096215f};
    const int taps = 5;
#elif KERNEL == 3
    const float weights[7] = {0.004487f, 0.069185f, 0.312325f, 0.228005f, 0.312325f, 0.069185f, 0.004487f};
    const float offsets[7] = {-5.142349f, -3.241796f, -1.379942f, 0, 1.379942f, 3.241796f, 5.142349f};
    const int taps = 7;
#elif KERNEL == 4
    const float weights[13] = {0.000534f, 0.003733f, 0.018004f, 0.059928f, 0.137740f, 0.218677f, 0.122765f,
                               0.218677f, 0.137740f, 0.059928f, 0.018004f, 0.003733f, 0.000534f};
    const float offsets[13] = {-11.251852f, -9.289172f, -7.329586f, -5.372686f, -3.417910f, -1.464557f, 0,
                               1.464557f, 3.417910f, 5.372686f, 7.329586f, 9.289172f, 11.251852f};
    const int taps = 13;
#endif
    float4 result = 0;
    [unroll] for (int j = 0; j < taps; ++j)
    {
        float4 texel = baseTexture.Sample(baseSampler, uv + offsets[j] * c[4].xy);
#if APPROX_SRGB_ADAPTER
        texel.rgb = max(texel.rgb, 0.00001f);
        texel.rgb *= rsqrt(texel.rgb);
#endif
        result += weights[j] * texel;
    }
#endif
#if CLEAR_COLOR
    result.rgb = c[5].rgb;
#else
    result.rgb *= c[3].rgb;
#if APPROX_SRGB_ADAPTER
    result.rgb *= result.rgb;
#endif
#endif
    TestAlpha(result.a);
    return result;
}
#endif
