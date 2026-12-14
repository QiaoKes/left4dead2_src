#ifndef DX11_SCENE_DEBUG_HLSLI
#define DX11_SCENE_DEBUG_HLSLI

#include "scene_inputs.hlsli"

// Compress HDR for inspection without giving black samples a visible floor.
float3 SceneDebugRadiance(float3 value)
{
    return value / (1 + value);
}

float3 DebugScene(uint mode, float2 uv)
{
    int3 pixel = ScenePixel(uv);
    float3 result = 0;
    switch (mode)
    {
    case 1:
    {
        float raw = sceneDepth.Load(pixel).r;
        float farDepth = temporal.depth.y > temporal.depth.x ? temporal.depth.y : 1;
        float distanceToEye = max(0, -SceneViewPosition(uv, raw).z);
        if (raw < farDepth) result = distanceToEye / (distanceToEye + 256);
        break;
    }
    case 2:
    case 3:
    case 4:
    case 7:
    {
        float4 surface = sceneSurface.Load(pixel);
        uint materialClass = SceneClass(surface);
        if (!materialClass) break;
        if (mode == 2) result = DecodeSceneNormal(surface.xy) * 0.5 + 0.5;
        else if (mode == 3) result = surface.zzz;
        else if (mode == 4)
        {
            materialClass &= ~SceneUntrackedBrush;
            if (materialClass == 1) result = float3(0.1, 0.45, 1); // BSP
            if (materialClass == 2) result = float3(1, 0.3, 0.05); // legacy model
            if (materialClass == 3) result = float3(0.1, 1, 0.3); // PBR model
            if (materialClass == 4) result = float3(1, 0.15, 0.8); // PBR BSP
        }
        else
        {
            float2 historyUv;
            result = SceneHistory(uv, sceneDepth.Load(pixel).r, materialClass, historyUv) ? 1 : 0;
        }
        break;
    }
    case 5: result = SceneDebugRadiance(sceneDynamic.Load(pixel).rgb); break;
    case 6: result = SceneDebugRadiance(sceneAmbient.Load(pixel).rgb); break;
    case 8: result = SceneDebugRadiance(sceneReflection.Load(pixel).rgb); break;
    case 9: result = sceneReceiver.Load(pixel).rgb; break;
    case 10: result = sceneReflectionWeight.Load(pixel).rgb; break;
    default: result = sceneColor.Load(pixel).rgb; break;
    }
    return result;
}

#endif
