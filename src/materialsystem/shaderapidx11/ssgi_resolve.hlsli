#ifndef DX11_SSGI_RESOLVE_HLSLI
#define DX11_SSGI_RESOLVE_HLSLI

#include "scene_inputs.hlsli"

Texture2D<float4> sceneSsgi : register(t11);

float3 ResolveSsgi(float2 uv)
{
    int3 pixel = ScenePixel(uv);
    float4 surface = sceneSurface.Load(pixel);
    uint materialClass = SceneClass(surface);
    if (!materialClass) return 0;
    float3 n = DecodeSceneNormal(surface.xy);
    float eye = -SceneViewPosition(uv, sceneDepth.Load(pixel).r).z;
    // Representatives are full-resolution pixels 1, 3, 5, ... . A widened
    // 2x2 tent biased exact samples toward the lower right. At high quality
    // center a quadratic B-spline on the receiver, keeping edge tests per tap.
    float2 coord = (float2(pixel.xy) - 1) * 0.5;
    bool high = quality >= 3;
    int2 start = high ? int2(floor(coord + 0.5)) - 1 : int2(floor(coord));
    float3 sum = 0;
    float total = 0;
    [loop] for (int i = 0; i < (high ? 9 : 4); ++i)
    {
        int2 offset = high ? int2(uint(i) % 3u, uint(i) / 3u) : int2(i & 1, i >> 1);
        float2 distanceToTap = abs(coord - float2(start + offset));
        float2 tail = 1.5 - distanceToTap;
        float2 spline = distanceToTap < 0.5 ? 0.75 - distanceToTap * distanceToTap : 0.5 * tail * tail;
        float2 tent = high ? spline : 1 - distanceToTap;
        if (tent.x * tent.y <= 0) continue;
        int2 halfPixel = clamp(start + offset, 0, (int2(dimensions.xy) - 1) >> 1);
        float4 tap = sceneSsgi.Load(int3(halfPixel, 0));
        int2 full = min(halfPixel * 2 + 1, int2(dimensions.xy) - 1);
        float4 neighbor = sceneSurface.Load(int3(full, 0));
        float depthWeight = saturate(1 - abs(tap.a - eye) / max(1, eye * 0.025));
        float normalWeight = saturate((dot(n, DecodeSceneNormal(neighbor.xy)) - 0.75) * 4);
        float w = tent.x * tent.y * depthWeight * normalWeight;
        if (SceneClass(neighbor) != materialClass || tap.a <= 0) w = 0;
        sum += tap.rgb * w;
        total += w;
    }
    return sum / max(total, 1e-4);
}

#endif
