// 491f7e1 sprite_vs20.fxc + sprite_ps2x.fxc, Windows PC.
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = ModelToWorld(float4(input.position, 1));
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = input.uv;
#if VERTEXCOLOR
    result.color = input.color;
#if SRGB
    result.color.rgb = pow(abs(result.color.rgb), 2.2f);
#endif
#endif
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    float4 result = baseTexture.Sample(baseSampler, input.uv.xy);
#if VERTEXCOLOR
    result *= input.color;
#endif
#if CONSTANTCOLOR
    result *= c[0];
#endif
#if HDRTYPE && HDRENABLED
    result.rgb *= c[1].x;
#endif
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
#if SRGB
    return FinalOutput(result.rgb, result.a, fog);
#else
    TestAlpha(result.a);
    return float4(lerp(result.rgb * c[30].w, c[29].rgb, fog * fog), result.a);
#endif
}
#endif
