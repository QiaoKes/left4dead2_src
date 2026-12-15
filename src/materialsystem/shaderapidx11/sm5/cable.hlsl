// Frozen 491f7e1 cable_vs20.fxc and cable_ps2x.fxc, PC pixel fog path.
#ifndef VERTEX_STAGE
#define DOPIXELFOG 1
#endif
#include "source.hlsli"

#ifdef VERTEX_STAGE
struct CableVertex
{
    float3 position : POSITION0;
    float4 light : COLOR0;
    float2 bumpUV : TEXCOORD0;
    float2 baseUV : TEXCOORD1;
};

Varyings main(CableVertex input)
{
    // Tangents are present in the mesh but never reach the original PS.
    Varyings output = (Varyings)0;
    float3 world = ModelToWorld(float4(input.position, 1));
    SetPosition(output, Project(float4(world, 1), 8), world);
    output.uv = float4(input.bumpUV, input.baseUV);
    output.color = input.light;
    return output;
}
#else
Texture2D<float4> cableAlbedo : register(t1);
SamplerState cableSampler : register(s1);

float4 main(Varyings input) : SV_Target0
{
    // cable_dx9.cpp binds the linear normal map at s0 and sRGB albedo at s1.
    // Half-Lambert against (0,0,1) cancels the unpack bias and scale.
    float halfLambert = baseTexture.Sample(baseSampler, input.uv.xy).b;
    float4 lit = cableAlbedo.Sample(cableSampler, input.uv.zw) * input.color;
    lit.rgb *= halfLambert * halfLambert;
    return FinalOutput(lit.rgb, lit.a, FogFactor(input, c[11].xy, c[12]));
}
#endif
