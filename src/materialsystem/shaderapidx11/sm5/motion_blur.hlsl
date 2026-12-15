// motion_blur_ps2x.fxc at 491f7e1, PC global, falling and roll vectors.
#include "source.hlsli"
float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
    float2 falling = uv * 2.0f - 1.0f;
    float2 roll = float2(falling.y, -falling.x) * c[1].w;
    falling *= dot(falling, falling);
    falling *= -abs(c[1].z);
    float2 motion = float2(c[1].x, -c[1].y) + falling + roll;
    if (length(motion) > c[0].x)
        motion = normalize(motion) * c[0].x;
    float2 stepUV = 0;
#if D_NUM_BLUR_SAMPLES > 0
    stepUV = (clamp(uv + motion, c[2].xy, c[2].wz) - uv) / D_NUM_BLUR_SAMPLES;
#endif
    float3 rgb = 0;
    [unroll] for (int i = 0; i <= D_NUM_BLUR_SAMPLES; ++i)
        rgb += (1.0f / (D_NUM_BLUR_SAMPLES + 1)) * baseTexture.Sample(baseSampler, uv + i * stepUV).rgb;
    TestAlpha(1);
    return float4(rgb, 1);
}
