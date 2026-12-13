#include "scene_debug.hlsli"
float4 SceneCompositePS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    return float4(DebugScene(debugMode, uv), sceneColor.Load(int3(position.xy, 0)).a);
}
