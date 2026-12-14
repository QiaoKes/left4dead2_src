#include "lighting_split.hlsli"
#include "world_channels.hlsli"

RWBuffer<float4> samples : register(u0);

[numthreads(1, 1, 1)]
void main()
{
    uint modulated = 16u, masked = modulated | WorldMaskedBlend;
    samples[0] = float4(WorldTransitionWeight(0.25, 0, 0), WorldTransitionWeight(1, 0, WorldMaskedBlend),
                        WorldTransitionWeight(0, float2(0.25, 0.5), masked),
                        WorldTransitionWeight(1, float2(0.25, 0.5), masked));
    samples[1] = float4(WorldTransitionWeight(0, float2(0.25, 0.5), modulated),
                        WorldTransitionWeight(1, float2(0.25, 0.5), modulated),
                        WorldTransitionWeight(0.5, float2(0.25, 0.5), modulated),
                        WorldTransitionWeight(0.7, float2(0, 0.5), modulated));
    samples[2] = float4(WorldNormalMask(0.8, 0.4, 0.25, 0),
                        WorldNormalMask(0.8, 0.4, 0.25, WorldNoEnvFirst),
                        WorldNormalMask(0.8, 0.4, 0.25, WorldNoEnvSecond),
                        WorldNormalMask(0.8, 0.4, 0.25, WorldNoEnvFirst | WorldNoEnvSecond));
    samples[3] = float4(WorldDirectionalPages(0.1, 4), WorldDirectionalPages(0, 4),
                        WorldDirectionalPages(0.1, 0), WorldDirectionalPages(0.1, 4 | WorldFlatLightmap));
    float3 n = float3(0, 0, 1), lobes = float3(0.3, 0.4, 0);
    samples[4] = float4(WorldProjectedNormal(n, lobes, 64).z, WorldProjectedNormal(n, lobes, WorldEnhanced).z,
                        WorldProjectedNormal(n, lobes, WorldEnhanced | 64u).z,
                        WorldProjectedNormal(n, 0, WorldEnhanced | 64u).z);
    float4 response = WorldProbeResponse(float3(8, 4, 0), 2, 6, WorldLegacyProbe | WorldScaledProbe);
    samples[5] = response;
    samples[6] = WorldProbeResponse(float3(0.5, 0.25, 0), 2, 6, WorldLegacyProbe);
    samples[7] = WorldProbeResponse(0.5.xxx, 0, 1, WorldLegacyProbe);
    samples[8] = WorldProbeResponse(0.5.xxx, 0, 6, 0);
    samples[9] = WorldProbeResponse(2.0.xxx, 0, 6, WorldLegacyProbe);
    samples[10] = WorldProbeResponse(0, 0, 6, WorldLegacyProbe);

    // Never attenuate mixed BSP lighting or apply the 16x probe scale to SSR.
    IndirectLighting terms = SplitIndirectLighting(0.8.xxx, 0, 0, 0, 0);
    terms.reflectionWeight = response.rgb;
    terms.reflection = float3(2, 1, 0);
    SceneLightingOutput p = PackSceneLighting(0, 0, 0, terms, 1, 0.5, true);
    samples[11] = p.receiver;
    samples[12] = p.reflectionWeight;
    samples[13] = float4(IndirectLightingDelta(p.ambient, p.receiver, p.reflection, p.reflectionWeight,
                                              0.1, 0, 8.0.xxx, 0), 0);
    samples[14] = float4(IndirectLightingDelta(p.ambient, p.receiver, p.reflection, p.reflectionWeight,
                                              1, 0, 8.0.xxx, 1), 0);
    samples[15] = WorldProbeResponse(0.5.xxx, -1, 6, WorldLegacyProbe);
    samples[16] = float4(WorldCoverage(1, 0, WorldEnhanced), WorldCoverage(0, 1, WorldEnhanced),
                         WorldCoverage(1, 0, 0), WorldCoverage(0, 0, WorldEnhanced | 512u));
    samples[17] = float4(WorldValidNormal(0), WorldValidNormal(0.0001.xxx),
                         WorldValidNormal(lerp(n, -n, 0.5)), WorldValidNormal(n));
}
