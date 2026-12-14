// Windows PC StretchRect(D3DTEXF_LINEAR), shaderapidx8.cpp at 491f7e1.
// Use linear views for both directions, including depth stored in color alpha.
Texture2D<float4> sourceImage : register(t0);
SamplerState linearClamp : register(s0);
cbuffer SourceRegion : register(b0)
{
    float2 origin;
    float2 extent;
    float2 inverseSize;
    float2 padding;
};

struct Vertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex BlitVS(uint id : SV_VertexID)
{
    Vertex output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return output;
}

float4 BlitPS(Vertex input) : SV_Target
{
    // Pixel centers come from the destination viewport. Clamp to the selected
    // rectangle, so magnification cannot pull in an adjacent atlas tile.
    float2 texel = origin + clamp(input.uv * extent, 0.5, extent - 0.5);
    return sourceImage.SampleLevel(linearClamp, texel * inverseSize, 0);
}
