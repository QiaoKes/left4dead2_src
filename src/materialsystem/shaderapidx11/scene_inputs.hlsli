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

float2 SceneDepthRange()
{
    return temporal.depth.y > temporal.depth.x ? temporal.depth.xy : float2(0, 1);
}

bool SceneValidDepth(float raw)
{
    float2 range = SceneDepthRange();
    return raw >= range.x && raw < range.y;
}

// Half-resolution targets use the lower-right full pixel of each 2x2 cell.
// At an odd extent the final cell has only one pixel along that axis.
int2 SceneRepresentative(int2 cell)
{
    return min(cell * 2 + 1, int2(dimensions.xy) - 1);
}

// Input and output both use integer texel centers. Between the last two
// representatives of an odd extent the spacing is one pixel instead of two.
float2 SceneHalfCoord(float2 pixel)
{
    int2 extent = int2(dimensions.xy);
    float2 oddTail = saturate(pixel - (extent - 2)) * float2(extent & 1);
    return (pixel - 1 + oddTail) * 0.5;
}

// Center the spatial kernel on the receiver. On ultra the separable quadratic
// B-spline smooths interleaved samples without a directional shift.
float SceneHalfTap(float2 coord, bool high, int i, out int2 cell)
{
    int2 start = high ? int2(floor(coord + 0.5)) - 1 : int2(floor(coord));
    int2 offset = high ? int2(uint(i) % 3u, uint(i) / 3u) : int2(i & 1, i >> 1);
    float2 d = abs(coord - float2(start + offset));
    float2 tail = 1.5 - d;
    float2 spline = d < 0.5 ? 0.75 - d * d : 0.5 * tail * tail;
    float2 tent = high ? spline : 1 - d;
    cell = clamp(start + offset, 0, (int2(dimensions.xy) - 1) >> 1);
    return tent.x * tent.y;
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

// A fixed eye-depth threshold rejects taps along a sloping floor. Use the
// receiver plane for those taps while keeping a hard depth limit at silhouettes.
// Normals in the MRT are in world space; positions here are in view space.
float ScenePlaneWeight(float3 origin, float3 samplePos, float3 normal, float tolerance)
{
    float3 offset = samplePos - origin;
    float eyeGap = abs(offset.z);
    float planeGap = abs(dot(normal, offset));
    float gap = max(planeGap, eyeGap * 0.25) / tolerance;
    return exp2(-gap * gap);
}

// Until model motion vectors are available only static BSP may use history.
bool SceneHistory(float2 uv, float rawDepth, uint materialClass, out float2 historyUv,
                  out float expectedDepth)
{
    historyUv = 0;
    expectedDepth = 0;
    if (!historyValid || !SceneStaticReceiver(materialClass)) return false;
    if (!TemporalProject(temporal, uv, rawDepth, historyUv, expectedDepth)) return false;
    int3 pixel = ScenePixel(historyUv);
    float4 old = previousSurface.Load(pixel);
    float4 current = sceneSurface.Load(ScenePixel(uv));
    if (dot(DecodeSceneNormal(current.xy), DecodeSceneNormal(old.xy)) <= 0.9) return false;
    return TemporalAccept(temporal, expectedDepth, previousDepth.Load(pixel).r,
                          true, SceneClass(old) == materialClass);
}

bool SceneHistory(float2 uv, float rawDepth, uint materialClass, out float2 historyUv)
{
    float expectedDepth;
    return SceneHistory(uv, rawDepth, materialClass, historyUv, expectedDepth);
}

#endif
