// Standalone BC5 probe. Only valid unit-disk inputs are supplied, matching
// the ATI2N branch of stdshaders/common_ps_fxc.h at 491f7e1.
Texture2D<float2> NormalMap : register(t0);
RWStructuredBuffer<float4> Output : register(u0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    float2 xy = NormalMap.Load(int3(id.xy, 0)) * 2.0f - 1.0f;
    Output[id.y * 64 + id.x] = float4(xy, sqrt(1.0f - dot(xy, xy)), 1.0f);
}
