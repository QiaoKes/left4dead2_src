#include "source.hlsli"

// Preserve both inclusive range boundaries and the PC depth output.
float4 main(Varyings input, out float depth : SV_Depth) : SV_Target0
{
    float3 rgb = baseTexture.Sample(baseSampler, input.uv.xy).rgb;
    float luminance = dot(rgb, float3(0.2125f, 0.7154f, 0.0721f));
    float within = step(c[0].x, luminance) * step(luminance, c[0].y);
    TestAlpha(within);
    depth = 0;
    return within.xxxx;
}
