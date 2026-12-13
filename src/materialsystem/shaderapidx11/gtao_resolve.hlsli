#ifndef DX11_GTAO_RESOLVE_HLSLI
#define DX11_GTAO_RESOLVE_HLSLI
#include "scene_inputs.hlsli"

Texture2D<float> gtaoVisibility : register(t10);

float ResolveGtao(float2 uv)
{
    int3 pixel = ScenePixel(uv);
    float4 surface = sceneSurface.Load(pixel);
    float depth = sceneDepth.Load(pixel).r;
    if (!SceneClass(surface) || depth >= 1) return 1;
    uint width, height;
    gtaoVisibility.GetDimensions(width, height);
    if (!width || !height) return 1;
    float2 size = float2(width, height);
    float2 coord = uv * size - 0.5;
    int2 first = int2(floor(coord));
    float2 f = frac(coord);
    float3 normal = DecodeSceneNormal(surface.xy);
    float3 origin = SceneViewPosition((pixel.xy + 0.5) * dimensions.zw, depth);
    float tolerance = max(0.75, 0.003 * abs(origin.z));
    float total = 0, sum = 0;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        int2 offset = int2(i & 1, i >> 1);
        int2 tap = first + offset;
        if (any(tap < 0) || any(tap >= int2(width, height))) continue;
        // Match the full-resolution pixel selected by GtaoPS, including odd sizes.
        int3 samplePixel = ScenePixel((tap + 0.5) / size + 0.001 * dimensions.zw);
        float4 neighbor = sceneSurface.Load(samplePixel);
        if (SceneClass(neighbor) != SceneClass(surface)) continue;
        float sampleZ = sceneDepth.Load(samplePixel).r;
        float3 samplePos = SceneViewPosition((samplePixel.xy + 0.5) * dimensions.zw, sampleZ);
        float dz = (samplePos.z - origin.z) / tolerance;
        float alignment = saturate(dot(normal, DecodeSceneNormal(neighbor.xy)));
        float2 bilinear = lerp(1 - f, f, float2(offset));
        float weight = bilinear.x * bilinear.y * exp2(-dz * dz) * pow(alignment, 8);
        sum += weight * gtaoVisibility.Load(int3(tap, 0));
        total += weight;
    }
    return total > 1e-4 ? saturate(sum / total) : 1;
}
#endif
