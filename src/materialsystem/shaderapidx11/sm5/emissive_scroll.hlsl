// PC emissive_scroll_blended_pass_vs20.fxc / ps2x.fxc.
#define SOURCE_FLEX 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = SkinnedPosition(input, ModelRows(input));
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = input.uv;
    return result;
}
#else
Texture2D<float4> flow : register(t1);
Texture2D<float4> glow : register(t2);
SamplerState flowSampler : register(s1);
SamplerState glowSampler : register(s2);

float4 main(Varyings input) : SV_Target0
{
    float3 base = baseTexture.Sample(baseSampler, input.uv.xy).rgb;
    float2 uv = flow.Sample(flowSampler, input.uv.xy).xy + c[1].xy * c[0].y;
    float3 emissive = glow.Sample(glowSampler, uv).rgb;
    return FinalOutput(base * emissive * c[2].rgb * c[0].x, 0, 0);
}
#endif
