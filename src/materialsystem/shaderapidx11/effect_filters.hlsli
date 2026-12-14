#ifndef DX11_EFFECT_FILTERS
#define DX11_EFFECT_FILTERS

// Keep the original threshold and high-end slope. The quadratic transition
// has matching value and derivative at both ends of the knee.
float3 BloomContribution(float3 color)
{
    float luma = dot(color, float3(0.2126, 0.7152, 0.0722));
    float knee = clamp(luma - 0.6, 0, 0.4);
    return color * (max(luma - 0.8, 1.25 * knee * knee) / max(luma, 1e-5));
}

// Average log luminance, not the log of a box containing a specular peak.
float MeterLog(float3 color)
{
    return log2(clamp(dot(color, float3(0.2126, 0.7152, 0.0722)), 0.001, 65504.0));
}

float ParticleIntersection(float fraction, bool smoothEdge, bool inverse)
{
    float t = saturate(fraction);
    if (smoothEdge) t = t * t * (3 - 2 * t);
    return inverse ? 1 - t : t;
}

// Fade distortion towards its undistorted pixel at the screen boundary.
// Sample centers, not the outside of the last texel, delimit valid reads.
float2 ScreenDistortion(float2 center, float2 offset, float2 size)
{
    float2 available = max(min(center, 1 - center) - 0.5 / size, 0);
    float2 limit = abs(offset) < 1e-7 ? 1.0.xx : available / max(abs(offset), 1e-7);
    return center + offset * saturate(min(limit.x, limit.y));
}

float4 RefractionWeights(float2 fraction, float4 gaps, float minGap)
{
    float4 wx = float4(1-fraction.x, fraction.x, 1-fraction.x, fraction.x);
    float4 wy = float4(1-fraction.y, 1-fraction.y, fraction.y, fraction.y);
    // Reject foreground taps independently. The missing coverage comes
    // from the original pixel, never from an unrelated surviving tap.
    return wx * wy * step(minGap.xxxx, gaps);
}
#endif
