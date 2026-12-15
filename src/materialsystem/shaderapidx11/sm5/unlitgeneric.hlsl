// The separate unlitgeneric_vs20 program is used by ShadowBuild and
// Modulate, not by the UnlitGeneric material. See 491f7e1 unlitgeneric_vs20.fxc.
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = SkinnedPosition(input, ModelRows(input));
    SetPosition(result, Project(float4(world, 1), 8), world);
    // Original mul(float2, float2x4) truncated to xy, without translation.
    result.uv.xy = input.uv.x * c[48].xy + input.uv.y * c[49].xy;
    result.uv.zw = input.uv.x * c[52].xy + input.uv.y * c[53].xy;
    result.color = c[47];
#if VERTEXCOLOR
    result.color *= input.color;
#endif
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    float4 value = input.color;
#if !NO_TEXTURE
    value *= baseTexture.Sample(baseSampler, input.uv.xy);
#endif
#if BUILD_SHADOW
    value.rgb = 1;
#elif MODULATE
    value = saturate(value);
    value.rgb = lerp(c[0].rgb, value.rgb, value.a);
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
    value.rgb = lerp(value.rgb, c[29].rgb, fog * fog);
#endif
    TestAlpha(value.a);
    return value;
}
#endif
