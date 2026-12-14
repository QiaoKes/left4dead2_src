#include "scene_inputs.hlsli"

// Integrate cos(theta - gamma) * sin(theta) from the view ray to each
// horizon. The signed tangent term changes sign on the other half-slice.
float GtaoArc(float h, float cosGamma, float sinGamma)
{
    float s, c;
    sincos(h, s, c);
    return 0.5 * (cosGamma * s * s + sinGamma * (h - s * c));
}

float GtaoHorizon(float2 center, float2 stride, float3 origin, float3 eye,
                  float tangentCos, float radiusSq, float jitter)
{
    float horizon = tangentCos;
    // At close range the first quadratic sample can land 6 pixels away.
    // Add a one-pixel contact sample and keep the outer horizon unchanged.
    float2 contact = stride / max(1, length(stride * dimensions.xy));
    [unroll] for (int k = -1; k < 4; ++k)
    {
        // Quadratic distribution keeps a near contact sample even at close range.
        float step = (k + 0.62 + 0.38 * jitter) * 0.25;
        float2 sampleUV = center + (k < 0 ? contact : stride * (step * step));
        if (any(sampleUV < 0) || any(sampleUV >= 1)) break;
        int3 pixel = ScenePixel(sampleUV);
        float z = sceneDepth.Load(pixel).r;
        if (!SceneValidDepth(z)) continue;
        float3 delta = SceneViewPosition((pixel.xy + 0.5) * dimensions.zw, z) - origin;
        float distanceSq = dot(delta, delta);
        if (distanceSq <= 1e-6 || distanceSq >= radiusSq) continue;
        float cosine = dot(delta, eye) * rsqrt(distanceSq);
        // Fade the candidate toward the unoccluded tangent, not the view plane.
        float falloff = saturate((1 - distanceSq / radiusSq) * 1.5);
        horizon = max(horizon, lerp(tangentCos, cosine - 0.025, falloff));
    }
    return acos(clamp(horizon, -1, 1));
}

float GtaoPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    int3 pixel = int3(SceneRepresentative(int2(position.xy)), 0);
    float4 surface = sceneSurface.Load(pixel);
    float depth = sceneDepth.Load(pixel).r;
    if (!SceneClass(surface) || !SceneValidDepth(depth)) return 1;
    float2 center = (pixel.xy + 0.5) * dimensions.zw;
    float3 origin = SceneViewPosition(center, depth);
    if (origin.z >= -1e-4) return 1;
    float3 eye = normalize(-origin);
    float3 normal = normalize(mul(DecodeSceneNormal(surface.xy), (float3x3)view));
    if (dot(normal, eye) < 0) normal = -normal;
    const float radius = 42; // Source world units
    float2 focal = 0.5 * dimensions.xy * abs(float2(projection[0][0], projection[1][1]));
    float radiusPixels = min(96, radius * focal.y / -origin.z);
    if (radiusPixels < 1) return 1;

    // Stable interleaved rotation. No temporal accumulation or frame jitter.
    float jitter = frac(52.9829189 * frac(dot(floor(position.xy), float2(0.06711056, 0.00583715))));
    const float pi = 3.141592654;
    int slices = quality >= 3 ? 4 : 3;
    float visible = 0, total = 0;
    [loop] for (int i = 0; i < slices; ++i)
    {
        float2 dir;
        sincos((i + jitter) * (pi / slices), dir.y, dir.x);
        float3 axis = float3(dir, 0);
        float3 tangent = normalize(axis - eye * dot(axis, eye));
        float along = dot(normal, tangent);
        float facing = max(dot(normal, eye), 0);
        float projected = sqrt(along * along + facing * facing);
        if (projected <= 1e-5) continue;
        float sinGamma = clamp(along / projected, -1, 1);
        float gamma = asin(sinGamma);
        float2 stride = dir * float2(1, -1) * dimensions.zw * radiusPixels * (focal / max(focal.y, 1));
        float plus = GtaoHorizon(center, stride, origin, eye, -sinGamma, radius * radius, jitter);
        float minus = GtaoHorizon(center, -stride, origin, eye, sinGamma, radius * radius, 1 - jitter);
        visible += GtaoArc(plus, facing, along) + GtaoArc(minus, facing, -along);
        // Exact integral with no blockers. Normalize for a finite set of slices.
        total += facing + along * gamma;
    }
    return total > 1e-5 ? saturate(visible / total) : 1;
}
