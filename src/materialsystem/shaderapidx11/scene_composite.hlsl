#include "scene_debug.hlsli"
#include "gtao_resolve.hlsli"
#include "ssgi_resolve.hlsli"
Texture2D<float4> sceneSsr : register(t12);
cbuffer SceneEffects : register(b1) { uint useAo, useGi, useSsr, reservedEffect; };
float4 SceneCompositePS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    int3 p = int3(position.xy, 0);
    float4 original = sceneColor.Load(p);
    if (debugMode && debugMode <= 10) return float4(DebugScene(debugMode, uv), original.a);
    if (!SceneClass(sceneSurface.Load(p))) return debugMode ? float4(0,0,0,original.a) : original;
    float visibility = 1;
    float3 bounce = 0;
    float4 hit = 0;
    [branch] if (useAo) visibility = ResolveGtao(uv);
    [branch] if (useGi) bounce = ResolveSsgi(uv);
    [branch] if (useSsr) hit = sceneSsr.Load(p);
    if (debugMode == 11) return float4(visibility.xxx, original.a);
    if (debugMode == 12) return float4(SceneDebugRadiance(bounce * 16), original.a);
    if (debugMode == 13) return float4(hit.aaa, original.a);
    if (debugMode == 14) return float4(SceneDebugRadiance(hit.rgb * hit.a), original.a);
    float3 delta = IndirectLightingDelta(sceneAmbient.Load(p).rgb, sceneReceiver.Load(p),
        sceneReflection.Load(p).rgb, sceneReflectionWeight.Load(p), visibility, bounce, hit.rgb, hit.a);
    return float4(clamp(original.rgb + delta, 0, 65504), original.a);
}
