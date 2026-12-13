// Masked clears use normal D3D11 stencil tests. No source texture is needed.
cbuffer ClearParams : register(b0) { float4 value; };
float4 ClearVS(uint index : SV_VertexID) : SV_Position
{
    return float4(index == 1 ? 3 : -1, index == 2 ? 3 : -1, 1, 1);
}
float4 ClearPS() : SV_Target { return value; }
