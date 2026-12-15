// 491f7e1 depthwrite_vs20/ps2x, writez_vs20 and white_ps2x.
#ifndef DOPIXELFOG
#define DOPIXELFOG 1
#endif
#if !WRITEZ
#define SOURCE_FLEX 1
#endif
#include "source.hlsli"
#define DEPTH_TREE 1
#include "tree_sway.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float4 position = float4(input.position, 1);
#if WRITEZ
    SetPosition(result, Project(position, 4), 0.0f);
#else
#if TREESWAY
    float3 world = SwayPosition(input, ModelRows(input));
#else
    float3 world = SkinnedPosition(input, ModelRows(input));
#endif
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = input.uv;
#endif
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
#if WHITE
    float4 color = 1.0f;
#elif ALPHACLIP
    float4 color = baseTexture.Sample(baseSampler, input.uv.xy);
#if ALPHACLIP == 2
    clip(1.0f - color.g - c[0].x);
#else
    clip(color.a - c[0].x);
#endif
#else
    float4 color = float4(1, 0, 0, 1);
#endif
    TestAlpha(color.a);
    return color;
}
#endif
