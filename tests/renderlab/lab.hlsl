#include "world.hlsl"
RWStructuredBuffer<float4> Output : register(u0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    float2 uv = (float2(id.xy) + 0.5) / 64;
    Output[id.y * 64 + id.x] = DecodeBump(float4(uv, 0, 0), true);
}
