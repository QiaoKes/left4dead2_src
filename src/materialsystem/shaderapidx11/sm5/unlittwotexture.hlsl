// 491f7e1 unlittwotexture_vs20.fxc + unlittwotexture_ps2x.fxc
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = SkinnedPosition(input, ModelRows(input));
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = TransformUV(input.uv, 48);
    result.uv.zw = TransformUV(input.uv, 50);
    result.color = c[47]; // monitorscreen_ps2x consumes cModulationColor
    return result;
}
#else
Texture2D<float4> secondTexture : register(t1);
SamplerState secondSampler : register(s1);
float4 main(Varyings input) : SV_Target0
{
    float4 result = baseTexture.Sample(baseSampler, input.uv.xy) *
                    secondTexture.Sample(secondSampler, input.uv.zw) * c[1];
#if !TRANSLUCENT
    result.a = 1.0f;
#endif
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
    return FinalOutput(result.rgb, result.a, fog);
}
#endif
