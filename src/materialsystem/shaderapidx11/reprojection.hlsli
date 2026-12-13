#ifndef DX11_REPROJECTION_HLSLI
#define DX11_REPROJECTION_HLSLI

// Caller owns the cbuffer and textures. UV is relative to the full main view,
// top left (0,0). Point-load depth and static masks, never interpolate them.
struct TemporalReprojection
{
    row_major float4x4 clipToPrevious;
    float4 depth; // viewport min/max, A, B (NDC z = A - B / positive eye depth)
    float4 guard; // half texel xy, absolute and relative rejection thresholds
};

bool TemporalProject(TemporalReprojection r, float2 uv, float rawDepth,
                     out float2 historyUv, out float expectedEyeDepth)
{
    historyUv = 0;
    expectedEyeDepth = 0;
    if (!(rawDepth >= r.depth.x && rawDepth < r.depth.y)) return false;
    float z = (rawDepth - r.depth.x) / (r.depth.y - r.depth.x);
    float4 clip = float4(uv * float2(2, -2) + float2(-1, 1), z, 1);
    float4 prev = mul(clip, r.clipToPrevious);
    if (!(prev.w > 0 && prev.z >= 0 && prev.z < prev.w)) return false;
    float2 projected = prev.xy / prev.w * float2(0.5, -0.5) + 0.5;
    if (!all(projected >= r.guard.xy && projected <= 1 - r.guard.xy)) return false;
    historyUv = projected;
    // clip.w was normalized to 1, so prev.w is previous/current eye distance.
    expectedEyeDepth = prev.w * r.depth.w / (r.depth.z - z);
    return expectedEyeDepth > 0 && isfinite(expectedEyeDepth);
}

bool TemporalAcceptLinear(TemporalReprojection r, float expectedEyeDepth, float previousEyeDepth,
                          bool currentStatic, bool previousStatic)
{
    float tolerance = max(r.guard.z, r.guard.w * expectedEyeDepth);
    return currentStatic && previousStatic && r.depth.x < r.depth.y &&
           expectedEyeDepth > 0 && previousEyeDepth > 0 &&
           abs(previousEyeDepth - expectedEyeDepth) <= tolerance;
}

bool TemporalAccept(TemporalReprojection r, float expectedEyeDepth, float previousRawDepth,
                    bool currentStatic, bool previousStatic)
{
    if (!(previousRawDepth >= r.depth.x && previousRawDepth < r.depth.y)) return false;
    float z = (previousRawDepth - r.depth.x) / (r.depth.y - r.depth.x);
    return TemporalAcceptLinear(r, expectedEyeDepth, r.depth.w / (r.depth.z - z), currentStatic, previousStatic);
}
#endif
