// 491f7e1 bufferclearobeystencil_vs20/ps2x. On a depth-only pass
// the original helper can select the colorless VS with a null PS.
#define DOPIXELFOG 1
#define VERTEXCOLOR USESCOLOR
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    SetPosition(result, float4(input.position, 1), 0.0f);
#if USESCOLOR
    result.color = input.color;
#endif
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    TestAlpha(input.color.a);
    return input.color;
}
#endif
