#include "scene_inputs.hlsli"

Texture2D<float4> previousSsgi : register(t13);

// Gather one visible, dynamically lit patch. The source already contains its
// albedo and direct N.L. The receiver BRDF, AO and fog belong to the composite.
float3 SsgiPatch(float2 uv, float3 p, float3 n, float2 sampleUv, float ringArea)
{
    if (any(sampleUv <= 0) || any(sampleUv >= 1)) return 0;
    int3 tap = ScenePixel(sampleUv);
    float3 light = sceneDynamic.Load(tap).rgb;
    [branch] if (!any(light > 0)) return 0;
    float4 surface = sceneSurface.Load(tap);
    if (!SceneClass(surface)) return 0;
    sampleUv = (tap.xy + 0.5) * dimensions.zw;
    float3 q = SceneViewPosition(sampleUv, sceneDepth.Load(tap).r);
    float3 delta = q - p;
    float d2 = max(dot(delta, delta), 1);
    float3 direction = delta * rsqrt(d2);
    float3 emitter = mul(DecodeSceneNormal(surface.xy), (float3x3)view);
    float cosine = saturate(dot(n, direction)) * saturate(dot(emitter, -direction));
    float range = saturate(1 - d2 / (96 * 96));
    if (cosine * range <= 0) return 0;

    // Check the chord against foreground geometry. Screen midpoint requires
    // perspective-correct interpolation of the endpoints' eye depths.
    float2 mid = (uv + sampleUv) * 0.5;
    float chord = -2 * p.z * q.z / (p.z + q.z);
    float depth = -SceneViewPosition(mid, sceneDepth.Load(ScenePixel(mid)).r).z;
    if (depth + max(1, chord * 0.01) < chord) return 0;
    return light * (min(0.25, cosine * ringArea / d2) * range);
}

float4 SsgiPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    // Use a deterministic full-resolution representative, even at odd sizes.
    int3 pixel = int3(min(int2(position.xy) * 2 + 1, int2(dimensions.xy) - 1), 0);
    uv = (pixel.xy + 0.5) * dimensions.zw;
    float4 surface = sceneSurface.Load(pixel);
    uint materialClass = SceneClass(surface);
    if (!materialClass) return 0;
    float raw = sceneDepth.Load(pixel).r;
    float3 p = SceneViewPosition(uv, raw);
    if (p.z >= 0) return 0;
    float3 n = mul(DecodeSceneNormal(surface.xy), (float3x3)view);
    uint samples = quality >= 3 ? 12 : 6;
    float radius = min(64, -p.z * 0.32);
    float2 scale = float2(projection[0][0], projection[1][1]) * (0.5 / -p.z);
    // A linear screen-space phase turns sparse flashlight hits into diagonal
    // bands. Scramble each half-resolution pixel independently, keeping the
    // seed stable so moving models do not sparkle on a stationary camera.
    uint2 cell = uint2(position.xy);
    uint seed = cell.x + 65536u * cell.y;
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    float phase = float(seed & 0x00ffffffu) / 16777216.0;
    // Restrict the temporal rotation to one sampling sector. Wholesale pattern
    // changes would flicker at thin emitters whenever a frame has no hits.
    if (SceneIsWorld(materialClass)) phase += frac((frameNumber & 7) * 0.375) / samples;
    float2 axis;
    sincos(phase * 6.2831853, axis.y, axis.x);
    float3 bounce = 0;
    [loop] for (uint i = 0; i < samples; ++i)
    {
        // Uniform radial steps, golden-angle azimuth. The annular area / pi
        // includes the Lambert normalization, even when a sample misses.
        float r = (i + 0.5) * radius / samples;
        bounce += SsgiPatch(uv, p, n, uv + axis * scale * r, 2 * r * radius / samples);
        axis = axis * -0.73736888 + float2(-axis.y, axis.x) * 0.67549029;
    }

    // Never resurrect light on a dark frame. Reject motion without vectors
    // and check the actual half-resolution history texel at silhouettes.
    [branch] if (!any(bounce > 0)) return float4(0, 0, 0, min(-p.z, 65504.0));
    float2 historyUv;
    float expectedDepth;
    [branch] if (SceneHistory(uv, raw, materialClass, historyUv, expectedDepth))
    {
        // Representatives are centered at 1.5, 3.5, ... full-resolution pixels.
        // Using the containing 2x2 tile switches samples half a pixel too early.
        // For an odd extent the final tile has only one full-resolution pixel.
        float2 projected = historyUv * dimensions.xy;
        int2 last = int2(dimensions.xy) - 1;
        int2 oldPixel = projected >= last ? last >> 1 : int2(max(projected - 0.5, 0) * 0.5);
        float4 old = previousSsgi.Load(int3(oldPixel, 0));
        int2 full = min(oldPixel * 2 + 1, last);
        float4 oldSurface = previousSurface.Load(int3(full, 0));
        // Compare both depths directly to the reprojected receiver. Chaining
        // the tolerances through the full-resolution texel admits a second layer.
        if (TemporalAcceptLinear(temporal, expectedDepth, old.a, true, SceneClass(oldSurface) == materialClass) &&
            dot(DecodeSceneNormal(surface.xy), DecodeSceneNormal(oldSurface.xy)) > 0.9)
        {
            float3 limited = clamp(old.rgb, 0.25 * bounce, 2 * bounce);
            bounce = lerp(bounce, limited, 0.6);
        }
    }
    return min(float4(bounce, -p.z), 65504.0);
}
