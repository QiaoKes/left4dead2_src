// Synthetic gradients exercise production helpers without loading game assets.
#include "model.hlsl"
#include "world_channels.hlsli"
#include "gtao.hlsl"
#include "ssgi.hlsl"
#include "ssr.hlsl"

RWStructuredBuffer<float4> Output : register(u0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint pixel = id.y * 64 + id.x;
    float u = (id.x + 0.5) / 64;
    float v = (id.y + 0.5) / 64;
    float3 tint = float3(u, v, u * v);
    float4 probe = WorldProbeResponse(tint * 16, v * 5, id.x < 32 ? 1 : 6,
                                      WorldLegacyProbe | WorldScaledProbe);
    Output[pixel] = probe;
    Output[pixel + 4096] = float4(PhongProbeWeight(float3(1, 0.5, 0.25), u, v, id.x < 32 ? 0 : 8), 1);
    float visibility = 2 * GtaoArc(u * 1.57079632679, 1, 0);
    Output[pixel + 8192] = float4(visibility.xxx, 1);
    float3 current = id.x < 32 ? 0 : tint;
    Output[pixel + 12288] = float4(SsgiAccumulate(current, tint * 0.8), 1);
    float confidence = SsrReceiver(1, v, probe.rgb) ? 1 : 0;
    float3 delta = IndirectLightingDelta(0, 0, 0.25 * probe.rgb, probe, 1, 0, 1, confidence);
    Output[pixel + 16384] = float4(delta, confidence);
    uint transition = WorldEnhanced | 16u | (id.x < 32 ? 0u : WorldMaskedBlend);
    float mixWeight = WorldTransitionWeight(v, float2(0.25, 0.5), transition);
    float blended = lerp(u, 1 - u, mixWeight);
    Output[pixel + 20480] = float4(mixWeight,
        WorldNormalMask(u, 1 - u, mixWeight, transition | WorldNoEnvSecond),
        WorldCoverage(u, blended, transition), WorldCoverage(u, blended, transition | 512u));
}
