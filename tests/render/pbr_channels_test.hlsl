#include "../../src/materialsystem/shaderapidx11/pbr_channels.hlsli"

Texture2D<float2> normalMap : register(t0);
Texture2D<float> roughnessMap : register(t1);
Texture2D<float4> albedoMap : register(t2);
Texture2D<float4> detailMap : register(t3);
RWBuffer<float4> result : register(u0);

[numthreads(1, 1, 1)]
void main()
{
    float2 xy = normalMap.Load(int3(0, 0, 0));
    result[0] = float4(PbrDecodeNormal(float3(xy, 0), 17), 0);
    result[1] = float4(PbrDecodeNormal(float3(0.5, 0.5, 0), 17), 0);
    result[2] = float4(normalize(PbrDecodeNormal(float3(1, 0, 0), 17)), 0);
    result[3] = float4(PbrDecodeNormal(float3(0.5, 0.5, 0), 1), 0);
    float r = roughnessMap.Load(int3(0, 0, 0));
    result[4] = float4(PbrDecodeOrm(float3(r, 0, 0), 8, 0.5, 0.25), 0);
    result[5] = float4(PbrDecodeOrm(float3(1, r, 0.25), 2, 0.5, 0), 0);
    result[6] = float4(PbrDecodeOrm(float3(0, 0, 0), 0, r, 0.25), 0);
    result[7] = float4(PbrDecodeOrm(float3(0.3, 0.8, 1), 2, 0.5, 0), 0);
    result[8] = float4(albedoMap.Load(int3(0, 0, 0)).r,
                       albedoMap.Load(int3(0, 0, 1)).r,
                       albedoMap.Load(int3(0, 0, 2)).r, 0);
    result[9] = float4(detailMap.Load(int3(0, 0, 0)).r,
                       detailMap.Load(int3(0, 0, 1)).r,
                       detailMap.Load(int3(0, 0, 2)).r, 0);
    float3 n = float3(0, 0, 1), dx = float3(1, 0, 0), dy = float3(0, -1, 0);
    float2 du = float2(1, 0), dv = float2(0, 1);
    float3 map = PbrDecodeNormal(float3(xy, 0), 17), local;
    result[10] = float4(PbrWorldNormal(n, dx, dy, du, dv, map, local), 0);
    result[11] = float4(PbrWorldNormal(n, dx, dy, -du, dv, map, local), 0);
    result[12] = float4(PbrWorldNormal(n, dx, dy, du, -dv, map, local), 0);
    result[13] = float4(PbrWorldNormal(n, dx, dy, du, du, map, local), 0);
    result[14] = float4(local, 0);
}
