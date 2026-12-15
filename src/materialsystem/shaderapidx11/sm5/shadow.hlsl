// PC, non-deferred shadow_vs20 and shadow_ps2x from 491f7e1.
#define SHADOW_PASS 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float3 world = ModelToWorld(float4(input.position, 1));
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.color = float4(input.falloff, input.uv.z);
    // shadow.cpp supplies a three-component TEXCOORD0, DX9 fills w with 1.
    float4 source = float4(input.uv, 1);
    float2 uv = float2(dot(source, c[48]), dot(source, c[49]));
    result.uv.xy = uv;
    result.jitter0 = float4(uv + c[50].xy, uv - c[50].xy);
    result.jitter1 = float4(uv + c[51].xy, uv - c[51].xy);
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    float coverage = baseTexture.Sample(baseSampler, input.uv.xy).a;
#if !BLOBBY_SHADOWS
    coverage += baseTexture.Sample(baseSampler, input.jitter0.xy).a;
    coverage += baseTexture.Sample(baseSampler, input.jitter0.zw).a;
    coverage += baseTexture.Sample(baseSampler, input.jitter1.xy).a;
    coverage += baseTexture.Sample(baseSampler, input.jitter1.zw).a;
    coverage *= 0.2f;
#endif
    float fade = saturate(input.color.w * input.color.y + input.color.x);
    coverage = saturate(coverage - saturate(input.color.z + fade * c[4].x));
    float fog = RadialFog(input.worldAndFog.xy, c[2].xy, c[3]);
    float transmission = (1.0f - fog) * (1.0f - fog);
    TestAlpha(1.0f);
    return float4(1.0f - coverage * (1.0f - c[1].rgb) * transmission * transmission, 1);
}
#endif
