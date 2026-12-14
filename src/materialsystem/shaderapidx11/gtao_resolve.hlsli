#ifndef DX11_GTAO_RESOLVE_HLSLI
#define DX11_GTAO_RESOLVE_HLSLI
#include "scene_inputs.hlsli"

Texture2D<float> gtaoVisibility : register(t10);

float ResolveGtao(float2 uv)
{
    int3 pixel = ScenePixel(uv);
    float4 surface = sceneSurface.Load(pixel);
    float depth = sceneDepth.Load(pixel).r;
    if (!SceneClass(surface) || !SceneValidDepth(depth)) return 1;
    float2 coord = SceneHalfCoord(pixel.xy);
    bool high = quality >= 3;
    float3 normal = DecodeSceneNormal(surface.xy);
    float3 viewNormal = mul(normal, (float3x3)view);
    float3 origin = SceneViewPosition((pixel.xy + 0.5) * dimensions.zw, depth);
    float tolerance = max(0.75, 0.003 * abs(origin.z));
    float total = 0, sum = 0;
    [loop] for (int i = 0; i < (high ? 9 : 4); ++i)
    {
        int2 tap;
        float spatial = SceneHalfTap(coord, high, i, tap);
        if (spatial <= 0) continue;
        int3 samplePixel = int3(SceneRepresentative(tap), 0);
        float4 neighbor = sceneSurface.Load(samplePixel);
        if (SceneClass(neighbor) != SceneClass(surface)) continue;
        float sampleZ = sceneDepth.Load(samplePixel).r;
        if (!SceneValidDepth(sampleZ)) continue;
        float3 samplePos = SceneViewPosition((samplePixel.xy + 0.5) * dimensions.zw, sampleZ);
        float alignment = saturate(dot(normal, DecodeSceneNormal(neighbor.xy)));
        float weight = spatial * ScenePlaneWeight(origin, samplePos, viewNormal, tolerance) * pow(alignment, 8);
        sum += weight * gtaoVisibility.Load(int3(tap, 0));
        total += weight;
    }
    return total > 1e-4 ? saturate(sum / total) : 1;
}
#endif
