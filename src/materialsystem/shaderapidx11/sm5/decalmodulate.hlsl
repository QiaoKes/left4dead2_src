// 491f7e1 decalmodulate_vs20.fxc + decalmodulate_ps2x.fxc
#define SOURCE_FLEX 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = SkinnedPosition(input, ModelRows(input));
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = TransformUV(input.uv, 48);
#if VERTEXCOLOR
    result.color = float4(pow(abs(input.color.rgb), 2.2f), input.color.a);
#else
    result.color = 1.0f;
#endif
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    float4 result = baseTexture.Sample(baseSampler, input.uv.xy);
#if VERTEXALPHA
    result.rgb = lerp(0.5f, result.rgb, input.color.a);
#endif
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
    // The PC modulation pass fades to neutral grey without FinalOutput.
    fog = 1.0f - pow(abs(1.0f - saturate((fog - 0.1f) / (0.8f - 0.1f))), 4.0f);
    result.rgb = lerp(result.rgb, 0.5f, fog);
    TestAlpha(result.a);
    return result;
}
#endif
