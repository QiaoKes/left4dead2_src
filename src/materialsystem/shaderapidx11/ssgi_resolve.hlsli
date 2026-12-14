#ifndef DX11_SSGI_RESOLVE_HLSLI
#define DX11_SSGI_RESOLVE_HLSLI

#include "scene_inputs.hlsli"

Texture2D<float4> sceneSsgi : register(t11);

float3 ResolveSsgi(float2 uv)
{
    int3 pixel = ScenePixel(uv);
    float4 surface = sceneSurface.Load(pixel);
    uint materialClass = SceneClass(surface);
    float raw = sceneDepth.Load(pixel).r;
    if (!materialClass || !SceneValidDepth(raw)) return 0;
    float3 n = DecodeSceneNormal(surface.xy);
    float3 viewNormal = mul(n, (float3x3)view);
    float3 origin = SceneViewPosition((pixel.xy + 0.5) * dimensions.zw, raw);
    float tolerance = max(0.75, -origin.z * 0.003);
    float2 coord = SceneHalfCoord(pixel.xy);
    bool high = quality >= 3;
    float3 sum = 0;
    float total = 0;
    [loop] for (int i = 0; i < (high ? 9 : 4); ++i)
    {
        int2 halfPixel;
        float spatial = SceneHalfTap(coord, high, i, halfPixel);
        if (spatial <= 0) continue;
        float4 tap = sceneSsgi.Load(int3(halfPixel, 0));
        int2 full = SceneRepresentative(halfPixel);
        float4 neighbor = sceneSurface.Load(int3(full, 0));
        float sampleZ = sceneDepth.Load(int3(full, 0)).r;
        if (SceneClass(neighbor) != materialClass || tap.a <= 0 || !SceneValidDepth(sampleZ)) continue;
        float3 samplePos = SceneViewPosition((full + 0.5) * dimensions.zw, sampleZ);
        float depthWeight = ScenePlaneWeight(origin, samplePos, viewNormal, tolerance);
        float normalWeight = saturate((dot(n, DecodeSceneNormal(neighbor.xy)) - 0.75) * 4);
        float w = spatial * depthWeight * normalWeight;
        sum += tap.rgb * w;
        total += w;
    }
    return sum / max(total, 1e-4);
}

#endif
