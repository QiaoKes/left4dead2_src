#ifndef DX11_SCENE_INPUTS_HLSLI
#define DX11_SCENE_INPUTS_HLSLI

#include "lighting_split.hlsli"
#include "reprojection.hlsli"

Texture2D<float4> sceneColor : register(t0);
Texture2D<float4> sceneDepth : register(t1);
Texture2D<float4> sceneSurface : register(t2);
Texture2D<float4> sceneDynamic : register(t3);
Texture2D<float4> sceneAmbient : register(t4);
Texture2D<float4> sceneReceiver : register(t5);
Texture2D<float4> sceneReflection : register(t6);
Texture2D<float4> sceneReflectionWeight : register(t7);
Texture2D<float4> previousDepth : register(t8);
Texture2D<float4> previousSurface : register(t9);

cbuffer SceneInputs : register(b0)
{
    row_major float4x4 inverseProjection, view, projection;
    float4 dimensions; // full-resolution width, height and reciprocals
    uint debugMode, historyValid, quality, frameNumber;
    TemporalReprojection temporal;
};

int3 ScenePixel(float2 uv)
{
    return int3(clamp(uv * dimensions.xy, 0, dimensions.xy - 1), 0);
}

uint SceneClass(float4 surface)
{
    return (uint)round(surface.a * 255);
}

// Source's row-vector camera faces down -Z. A camera cut invalidates the
// history transform but preserves the current viewport's depth range.
float3 SceneViewPosition(float2 uv, float rawDepth)
{
    float span = temporal.depth.y - temporal.depth.x;
    float z = span > 0 ? (rawDepth - temporal.depth.x) / span : rawDepth;
    float4 clip = float4(uv * float2(2, -2) + float2(-1, 1), z, 1);
    float4 p = mul(clip, inverseProjection);
    return p.xyz / max(p.w, 1e-8);
}

bool SceneIsWorld(uint materialClass)
{
    return materialClass == 1 || materialClass == 4;
}

// Until model motion vectors are available only static BSP may use history.
bool SceneHistory(float2 uv, float rawDepth, uint materialClass, out float2 historyUv,
                  out float expectedDepth)
{
    historyUv = 0;
    expectedDepth = 0;
    if (!historyValid || !SceneIsWorld(materialClass)) return false;
    if (!TemporalProject(temporal, uv, rawDepth, historyUv, expectedDepth)) return false;
    int3 pixel = ScenePixel(historyUv);
    return TemporalAccept(temporal, expectedDepth, previousDepth.Load(pixel).r,
                          true, SceneClass(previousSurface.Load(pixel)) == materialClass);
}

bool SceneHistory(float2 uv, float rawDepth, uint materialClass, out float2 historyUv)
{
    float expectedDepth;
    return SceneHistory(uv, rawDepth, materialClass, historyUv, expectedDepth);
}

#endif
