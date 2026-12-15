// 491f7e1 sample4x4*.fxc use downsample_vs20's four UVs. Other passes use screenspaceeffect_vs20.
#include "source.hlsli"

#if LOG_LUMINANCE
float LogLuminance(float3 rgb)
{
    return log(dot(rgb, float3(.2125f, .7154f, .0721f)) + .000001f);
}
#endif

float4 main(Varyings input
#if DEPTH_MIN
            , out float depth : SV_Depth
#endif
            ) : SV_Target0
{
    float2 uv = input.uv.xy;
#if DEPTH_MIN
    // downsampledepth_extractnormal_ps2x.fxc outputs white and the closest of four depths.
    float2 stepUV = c[4].xy;
    float a = baseTexture.Sample(baseSampler, uv).x;
    float b = baseTexture.Sample(baseSampler, uv + float2(stepUV.x, 0)).x;
    float d = baseTexture.Sample(baseSampler, uv + float2(0, stepUV.y)).x;
    float e = baseTexture.Sample(baseSampler, uv + stepUV).x;
    depth = min(min(a, d), min(b, e));
    return 1;
#elif DEFERRED_SHADOW
    return float4(0, 0, 0, 1 - baseTexture.Sample(baseSampler, uv).x);
#elif GAUSSIAN
    return .25f * (baseTexture.Sample(baseSampler, uv + c[0].xy) + baseTexture.Sample(baseSampler, uv - c[0].xy)
                 + baseTexture.Sample(baseSampler, uv + c[1].xy) + baseTexture.Sample(baseSampler, uv - c[1].xy));
#else
    float3 a = baseTexture.Sample(baseSampler, uv).rgb;
    float3 b = baseTexture.Sample(baseSampler, input.uv.zw).rgb;
    float3 d = baseTexture.Sample(baseSampler, input.worldAndFog.xy).rgb;
    float3 e = baseTexture.Sample(baseSampler, input.worldAndFog.zw).rgb;
#if MAXMIN
    e = e.xzy; // sample4x4maxmin_ps2x uses the fourth tap's swapped channels.
#endif
    float3 mean = .25f * (a + b + d + e);
#if LOG_LUMINANCE
    float logMean = .25f * (LogLuminance(a) + LogLuminance(b) + LogLuminance(d) + LogLuminance(e));
    float4 result = float4(logMean, 0, .5f, c[0].x);
#elif EXP_LUMINANCE
    float4 result = float4(exp(mean.xxx), 1);
#elif BLEND
    float4 result = float4(exp(mean), .01f);
#else
    float4 result = float4(mean, 1);
#endif
    TestAlpha(result.a);
    return result;
#endif
}
