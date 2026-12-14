#include "scene_inputs.hlsli"

Texture2D<float4> previousSsgi : register(t13);

// The sampling disk is parameterized on a plane at receiver depth. Project
// its annuli onto the actual emitter. Limit the footprint at silhouettes,
// where one depth texel cannot represent an arbitrarily large surface.
float SsgiProjectedArea(float3 p, float3 q, float3 emitter)
{
    float ratio = q.z / p.z;
    float projected = abs(dot(emitter, q / q.z));
    return min(4, ratio * ratio / max(0.25, projected));
}

bool SsgiBlocked(float2 uv, float2 sampleUv, float nearEye, float farEye, float t)
{
    float2 mid = lerp(uv, sampleUv, t);
    float raw = sceneDepth.Load(ScenePixel(mid)).r;
    if (!SceneValidDepth(raw)) return false;
    float chord = rcp(lerp(rcp(nearEye), rcp(farEye), t));
    float depth = -SceneViewPosition(mid, raw).z;
    return depth + max(0.5, chord * 0.005) < chord;
}

float3 SsgiAccumulate(float3 bounce, float3 old)
{
    // Reject sudden lighting and hue changes even if the geometry still
    // matches. Never blend positive history into a channel which turned off.
    float currentPeak = max(bounce.r, max(bounce.g, bounce.b));
    float difference = max(abs(bounce.r - old.r), max(abs(bounce.g - old.g), abs(bounce.b - old.b)));
    float reuse = 0.65 * (1 - smoothstep(0.25, 1, difference / max(currentPeak, 1e-5)));
    return lerp(bounce, clamp(old, 0.25 * bounce, 2 * bounce), reuse);
}

// Gather one visible, dynamically lit patch. The source already contains its
// albedo and direct N.L. The receiver BRDF, AO and fog belong to the composite.
float4 SsgiPatch(float2 uv, float3 p, float3 n, float2 sampleUv, float ringArea)
{
    if (any(sampleUv <= 0) || any(sampleUv >= 1)) return 0;
    int3 tap = ScenePixel(sampleUv);
    float3 light = sceneDynamic.Load(tap).rgb;
    [branch] if (!any(light > 0)) return 0;
    float4 surface = sceneSurface.Load(tap);
    if (!SceneClass(surface)) return 0;
    sampleUv = (tap.xy + 0.5) * dimensions.zw;
    float raw = sceneDepth.Load(tap).r;
    if (!SceneValidDepth(raw)) return 0;
    float3 q = SceneViewPosition(sampleUv, raw);
    if (q.z >= -1e-4) return 0;
    float3 delta = q - p;
    float d2 = max(dot(delta, delta), 1);
    float3 direction = delta * rsqrt(d2);
    float3 emitter = mul(DecodeSceneNormal(surface.xy), (float3x3)view);
    float cosine = saturate(dot(n, direction)) * saturate(dot(emitter, -direction));
    float range = saturate(1 - d2 / (96 * 96));
    if (cosine * range <= 0) return 0;

    if (SsgiBlocked(uv, sampleUv, -p.z, -q.z, 0.5)) return 0;
    float2 span = abs((sampleUv - uv) * dimensions.xy);
    if (quality >= 3 && max(span.x, span.y) >= 8)
    {
        if (SsgiBlocked(uv, sampleUv, -p.z, -q.z, 0.25) ||
            SsgiBlocked(uv, sampleUv, -p.z, -q.z, 0.75)) return 0;
    }
    ringArea *= SsgiProjectedArea(p, q, emitter);
    return float4(light, 1) * (min(0.25, cosine * ringArea / d2) * range);
}

float3 SsgiIrradiance(float4 gathered)
{
    // The sum of Lambertian form factors over one hemisphere cannot exceed
    // one. Keep missing solid angle dark, including screen-edge misses.
    return gathered.rgb / max(1, gathered.a);
}

float4 SsgiPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    // Use a deterministic full-resolution representative, even at odd sizes.
    int3 pixel = int3(SceneRepresentative(int2(position.xy)), 0);
    uv = (pixel.xy + 0.5) * dimensions.zw;
    float4 surface = sceneSurface.Load(pixel);
    uint materialClass = SceneClass(surface);
    if (!materialClass) return 0;
    float raw = sceneDepth.Load(pixel).r;
    if (!SceneValidDepth(raw)) return 0;
    float3 p = SceneViewPosition(uv, raw);
    if (p.z >= -1e-4) return 0;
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
    if (SceneStaticReceiver(materialClass)) phase += frac((frameNumber & 7) * 0.375) / samples;
    float2 axis;
    sincos(phase * 6.2831853, axis.y, axis.x);
    float4 gathered = 0;
    [loop] for (uint i = 0; i < samples; ++i)
    {
        // Uniform radial steps, golden-angle azimuth. The annular area / pi
        // includes the Lambert normalization, even when a sample misses.
        float r = (i + 0.5) * radius / samples;
        gathered += SsgiPatch(uv, p, n, uv + axis * scale * r, 2 * r * radius / samples);
        axis = axis * -0.73736888 + float2(-axis.y, axis.x) * 0.67549029;
    }

    float3 bounce = SsgiIrradiance(gathered);
    // Never resurrect light on a dark frame. Reject motion without vectors
    // and check the actual half-resolution history texel at silhouettes.
    [branch] if (!any(bounce > 0)) return float4(0, 0, 0, min(-p.z, 65504.0));
    float2 historyUv;
    float expectedDepth;
    [branch] if (SceneHistory(uv, raw, materialClass, historyUv, expectedDepth))
    {
        float2 projected = historyUv * dimensions.xy - 0.5;
        int2 oldPixel = int2(max(SceneHalfCoord(projected) + 0.5, 0));
        float4 old = previousSsgi.Load(int3(oldPixel, 0));
        int2 full = SceneRepresentative(oldPixel);
        float4 oldSurface = previousSurface.Load(int3(full, 0));
        // Compare both depths directly to the reprojected receiver. Chaining
        // the tolerances through the full-resolution texel admits a second layer.
        if (TemporalAcceptLinear(temporal, expectedDepth, old.a, true, SceneClass(oldSurface) == materialClass) &&
            dot(DecodeSceneNormal(surface.xy), DecodeSceneNormal(oldSurface.xy)) > 0.9)
        {
            bounce = SsgiAccumulate(bounce, old.rgb);
        }
    }
    return min(float4(bounce, -p.z), 65504.0);
}
