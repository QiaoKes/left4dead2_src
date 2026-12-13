#include "../../src/materialsystem/shaderapidx11/pbr_channels.hlsli"

#include "../../src/materialsystem/shaderapidx11/fog.hlsli"
#include "../../src/materialsystem/shaderapidx11/lighting_split.hlsli"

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

    float4 fog = float4(10, 0.01, 0, 0);
    float partial = FogTransmission(float2(36, 48), 300, 1, fog);
    float distant = FogTransmission(float2(120, 0), 0, 1, fog);
    float capped = FogTransmission(float2(120, 0), 0, 0.6, fog);
    result[15] = float4(partial, distant, capped, 0);
    float4 water = float4(0, 0.1, 50, 1);
    result[16] = float4(FogTransmission(0, 48, 1, water), FogTransmission(0, 43, 1, water),
                        FogTransmission(0, 36, 1, water), 0);
    float4 direct = float4(4, 2, 1, 0.25);
    float3 bounce = float3(3, 2, 1);
    SceneLightingOutput projected = PackProjectedLighting(direct, bounce, partial);
    result[17] = projected.scene;
    result[18] = float4(projected.dynamicDiffuse, 0);
    result[19] = PackProjectedLighting(direct, bounce, distant).scene;
    result[21] = float4(PbrBakedWeights(float3(0.2, 0.4, 0.8), true, 0.5), 0);
    result[22] = float4(PbrBakedWeights(float3(-1, 0.5, 1), false, 0.5), 0);
    result[23] = float4(PbrReflectionMask(float3(0, 0.125, 1), 0.4), 0);
    result[20] = float4(DecalVisibility(0.1), DecalVisibility(0.45), DecalVisibility(0.8), 0);
}
