// 491f7e1 depth_of_field_ps20b.fxc. Alpha stores the original depth encoding.
#include "source.hlsli"
#if QUALITY < 2
Texture2D<float4> reduced : register(t1);
SamplerState reducedSampler : register(s1);
#endif

float Blur(float depth)
{
    float2 amount = c[1].yz * saturate(c[3].xz * depth + c[3].yw);
    return max(amount.x, amount.y);
}

float4 Tap(float2 uv, float centerDepth)
{
    float4 value = baseTexture.Sample(baseSampler, uv);
#if QUALITY < 2
    value = lerp(value, reduced.Sample(reducedSampler, uv), saturate(2.2f * Blur(value.a)));
#endif
    float blur = Blur(value.a);
    return float4(value.rgb, 1) * (value.a >= centerDepth ? 1.0f : blur * blur);
}

float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
    float4 center = baseTexture.Sample(baseSampler, uv);
    float radius = c[1].x * Blur(center.a);
    center.a -= 0.001f;
#if QUALITY < 2
    float4 sum = 0;
#else
    float4 sum = float4(center.rgb, 1);
#endif
    const int pairs = QUALITY == 0 ? 4 : QUALITY == 3 ? 16 : 8;
    [unroll] for (int i = 0; i < pairs; ++i)
    {
        sum += Tap(uv + radius * c[4 + i].xy, center.a);
        sum += Tap(uv + radius * c[4 + i].wz, center.a);
    }
    float4 result = sum.a > 0 ? sum / sum.a : center;
    TestAlpha(result.a);
    return result;
}
