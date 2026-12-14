#include "scene_inputs.hlsli"

bool SsrReceiver(uint materialClass, float roughness, float3 weight)
{
    // Legacy and PBR paths explicitly export the matching, replaceable probe
    // term. A moving brush can trace this frame even though it cannot reproject.
    uint family = materialClass & ~SceneUntrackedBrush;
    return family >= 1 && family <= 4 && roughness < 0.65 && any(weight > 0);
}

// Sample at the refined intersection rather than jumping one whole texel at
// a time. A rough surface widens the footprint by at most one texel. Reject
// taps on other surfaces instead of blurring foreground color across a gap.
float3 SsrRadiance(float2 hitUv, float4 hit, float hitDepth, float thickness, float roughness)
{
    float2 center = hitUv * dimensions.xy - 0.5;
    int2 first = int2(floor(center));
    float3 normal = DecodeSceneNormal(hit.xy);
    float3 sum = 0;
    float total = 0;
    [unroll] for (uint i = 0; i < 4; ++i)
    {
        int2 offset = int2(i & 1, i >> 1);
        int3 tap = int3(clamp(first + offset, 0, int2(dimensions.xy) - 1), 0);
        float4 surface = sceneSurface.Load(tap);
        float raw = sceneDepth.Load(tap).r;
        if (SceneClass(surface) != SceneClass(hit) || !SceneValidDepth(raw)) continue;
        float depth = -SceneViewPosition((tap.xy + 0.5) * dimensions.zw, raw).z;
        float alignment = saturate((dot(normal, DecodeSceneNormal(surface.xy)) - 0.75) * 4);
        float2 tent = 1 - abs(center - (first + offset));
        float weight = lerp(tent.x * tent.y, 0.25, roughness * roughness);
        weight *= alignment * saturate(1 - abs(depth - hitDepth) / (2 * thickness));
        sum += sceneColor.Load(tap).rgb * weight;
        total += weight;
    }
    return total > 1e-5 ? sum / total : sceneColor.Load(ScenePixel(hitUv)).rgb;
}

// D3D perspective depth is affine in reciprocal eye distance. March in screen
// space to keep the step bounded near the camera, including rays towards it.
float SsrDepthGap(float2 sampleUv, float inverseRayDepth, float2 depthRange)
{
    float raw = sceneDepth.Load(ScenePixel(sampleUv)).r;
    if (raw < depthRange.x || raw >= depthRange.y) return -1e8;
    float z = (raw - depthRange.x) / (depthRange.y - depthRange.x);
    float eyeDepth = projection[3][2] / min(z + projection[2][2], -1e-8);
    return rcp(inverseRayDepth) - eyeDepth;
}

float4 SsrPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    int3 pixel = int3(position.xy, 0);
    float4 surface = sceneSurface.Load(pixel);
    if (!SsrReceiver(SceneClass(surface), surface.z, sceneReflectionWeight.Load(pixel).rgb)) return 0;

    float2 range = SceneDepthRange();
    float raw = sceneDepth.Load(pixel).r;
    if (raw < range.x || raw >= range.y) return 0;
    float3 p = SceneViewPosition(uv, raw);
    float3 n = normalize(mul(DecodeSceneNormal(surface.xy), (float3x3)view));
    float3 incident = normalize(p);
    float facing = -dot(n, incident);
    if (facing <= 0) return 0;
    float3 ray = reflect(incident, n);

    // Offset along the normal to avoid a hit on the receiver's own depth.
    float bias = clamp(-p.z * 0.001, 0.08, 1.0);
    float3 start = p + n * bias;
    float nearZ = projection[3][2] / projection[2][2] + 0.01;
    if (-start.z <= nearZ) return 0;
    float travel = 768;
    if (ray.z > 0) travel = min(travel, (-nearZ - start.z) / ray.z);
    if (travel <= bias) return 0;
    float3 end = start + ray * travel;
    float4 a = mul(float4(start, 1), projection);
    float4 b = mul(float4(end, 1), projection);
    if (min(a.w, b.w) <= 0) return 0;
    float2 origin = a.xy / a.w * float2(0.5, -0.5) + 0.5;
    float2 delta = (b.xy / b.w - a.xy / a.w) * float2(0.5, -0.5);
    if (any(origin <= 0) || any(origin >= 1)) return 0;
    float2 edge = (delta >= 0 ? 1 - origin : origin) / max(abs(delta), 1e-7);
    float limit = min(1, min(edge.x, edge.y));
    float2 span = abs(delta) * dimensions.xy;
    float pixels = max(span.x, span.y) * limit;
    if (pixels < 3) return 0;

    float invStart = rcp(a.w), invDelta = rcp(b.w) - invStart;
    uint steps = min(quality >= 3 ? 48u : 24u, (uint)ceil(pixels));
    float lo = 1.5 * limit / pixels;
    float initialGap = SsrDepthGap(origin + delta * lo, invStart + invDelta * lo, range);
    bool inFront = initialGap < 0;
    [loop] for (uint i = 1; i <= steps; ++i)
    {
        // Concentrate samples near the receiver, without frame-dependent noise.
        float f = float(i) / float(steps);
        float hi = limit * lerp(1.5 / pixels, 1.0, f * (0.35 + 0.65 * f));
        float gap = SsrDepthGap(origin + delta * hi, invStart + invDelta * hi, range);
        if (inFront && gap >= 0)
        {
            // Refine the first visible crossing. A discontinuity may be a foreground
            // silhouette, in which case reject it instead of looking through it.
            [unroll] for (uint j = 0; j < 5; ++j)
            {
                float mid = (lo + hi) * 0.5;
                float g = SsrDepthGap(origin + delta * mid, invStart + invDelta * mid, range);
                if (g < 0) lo = mid;
                else { hi = mid; gap = g; }
            }
            float2 hitUv = origin + delta * hi;
            float2 separation = (hitUv - uv) * dimensions.xy;
            float separationSq = dot(separation, separation);
            if (separationSq < 6.25) return 0;
            float hitDepth = rcp(invStart + invDelta * hi);
            float thickness = clamp(hitDepth * 0.008, 0.5, 4.0);
            if (gap >= thickness) return 0;
            int3 hitPixel = ScenePixel(hitUv);
            float4 hit = sceneSurface.Load(hitPixel);
            if (!SceneClass(hit)) return 0;
            float3 hitNormal = mul(DecodeSceneNormal(hit.xy), (float3x3)view);
            float backface = -dot(hitNormal, ray);
            if (backface <= 0) return 0;
            float2 border = min(hitUv, 1 - hitUv);
            float confidence = smoothstep(0, 0.06, min(border.x, border.y));
            confidence *= smoothstep(6.25, 25, separationSq);
            confidence *= 1 - smoothstep(0.8, 1, hi);
            confidence *= 1 - smoothstep(0.15, 0.65, surface.z);
            confidence *= smoothstep(0, 0.15, backface) * smoothstep(0, 0.08, facing);
            confidence *= 1 - smoothstep(0.25, 1, gap / thickness);
            // Return unweighted radiance. IndirectLightingDelta replaces only
            // the matching fraction of the existing IBL contribution.
            float3 radiance = SsrRadiance(hitUv, hit, hitDepth - gap, thickness, surface.z);
            return float4(clamp(radiance, 0, 65504), confidence);
        }
        inFront = gap < 0;
        lo = hi;
    }
    return 0;
}
