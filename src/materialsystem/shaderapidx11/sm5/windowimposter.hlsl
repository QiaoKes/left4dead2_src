// Frozen 491f7e1 windowimposter_vs20.fxc and windowimposter_ps2x.fxc.
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(float3 position : POSITION0)
{
    Varyings output = (Varyings)0;
    float4 model = float4(position, 1);
    float3 world = ModelToWorld(model);
    SetPosition(output, Project(model, 4), world);
    output.uv.xyz = world - c[2].xyz;
    output.color = c[47];
#if HARDWAREFOGBLEND
    // DX90 exports visibility via FOG, with the inverse c16 encoding.
    output.worldAndFog.w = saturate(max(c[16].z, c[16].x - distance(c[2].xy, world.xy) * c[16].w));
#endif
    return output;
}
#else
TextureCube<float4> environment : register(t0);
float4 main(Varyings input) : SV_Target0
{
    // The cubemap supplies RGB only. Opacity comes from instance modulation.
    float3 color = environment.Sample(baseSampler, input.uv.xyz).rgb * c[30].z * input.color.rgb;
#if HARDWAREFOGBLEND
    TestAlpha(input.color.a);
    return float4(lerp(c[29].rgb, color * c[30].x, input.worldAndFog.w), input.color.a);
#else
    return FinalOutput(color, input.color.a, RadialFog(input.worldAndFog.xy, c[11].xy, c[12]));
#endif
}
#endif
