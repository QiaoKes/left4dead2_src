#include "source.hlsli"

// haloadd_ps2x.fxc computes coverage after dimming, for ONE / INV_SRC_ALPHA.
float4 main(Varyings input) : SV_Target0
{
    float3 rgb = baseTexture.Sample(baseSampler, input.uv.xy).rgb * saturate(c[0].x);
    float alpha = pow(max(0.0f, max(rgb.r, max(rgb.g, rgb.b))), 0.8f);
    TestAlpha(alpha);
    return float4(rgb, alpha);
}
