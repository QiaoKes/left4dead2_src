// downsample_nohdr_ps2x.fxc at 491f7e1. Keep the luminance of the
// unshaped four-tap average in alpha for Engine_Post local contrast.
#include "source.hlsli"
float3 Tap(float2 uv)
{
    float3 rgb = baseTexture.Sample(baseSampler, uv).rgb;
#if SRGB_ADAPTER
    rgb = pow(abs(rgb), 1.0f / 2.2f);
#endif
#if FLOAT_BACK_BUFFER
    rgb = SrgbLinearToGamma(saturate(rgb));
#endif
    return rgb;
}
float4 main(Varyings input) : SV_Target0
{
    float3 rgb = (Tap(input.uv.xy) + Tap(input.uv.zw) +
                  Tap(input.worldAndFog.xy) + Tap(input.worldAndFog.zw)) * 0.25f;
    float luminance = dot(rgb, float3(0.299f, 0.587f, 0.114f));
#if BLOOMTYPE
    rgb = pow(saturate(min(0.59f, rgb * 1.55f - 0.09f)), c[1].x);
    rgb = lerp(dot(c[0].rgb, rgb), rgb, c[1].y);
#else
    rgb = pow(abs(rgb), c[0].w) * dot(rgb, c[0].rgb);
#endif
#if SRGB_ADAPTER
    rgb = pow(abs(rgb), 2.2f);
#endif
    TestAlpha(luminance);
    return float4(rgb, luminance);
}
