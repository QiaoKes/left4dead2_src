#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings output = (Varyings)0;
    float3 world = SkinnedPosition(input, ModelRows(input));
    SetPosition(output, Project(float4(world, 1), 8), world);
    // black_vs20 interpolates the fogged color, not the fog factor.
    float fog = output.worldAndFog.w;
    output.color = float4(c[48].rgb * fog * fog, 1);
    return output;
}
#else
float4 main(Varyings input) : SV_Target0
{
    return input.color;
}
#endif
