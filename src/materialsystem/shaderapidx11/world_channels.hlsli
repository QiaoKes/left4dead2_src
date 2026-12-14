// WorldConstants.flags bits 12..15 correspond to t10..t13. These describe
// the actual view, independently of BC5 encoding and PBR eligibility.
static const uint WorldBumpLinear = 1u << 12;
static const uint WorldBump2Linear = 1u << 13;
static const uint WorldBlendLinear = 1u << 14;
static const uint WorldMaskLinear = 1u << 15;
// Bit 16 marks untracked geometry in SceneWorldClass.
static const uint WorldEnhanced = 1u << 17;
static const uint WorldMaskedBlend = 1u << 18;
static const uint WorldFlatLightmap = 1u << 19;
static const uint WorldNoEnvFirst = 1u << 20;
static const uint WorldNoEnvSecond = 1u << 21;
static const uint WorldLegacyProbe = 1u << 22;
static const uint WorldScaledProbe = 1u << 23;

float WorldTransitionWeight(float vertexAlpha, float2 modulation, uint worldFlags)
{
    // Masked blending on non-displacements uses a fixed midpoint and the
    // unclipped range. Displacements use the actual interpolated vertex alpha.
    bool masked = (worldFlags & WorldMaskedBlend) != 0;
    float weight = masked ? 0.5 : vertexAlpha;
    if (!(worldFlags & 16u)) return weight;
    float2 bounds = modulation.y + float2(-modulation.x, modulation.x);
    if (!masked) bounds = saturate(bounds);
    return smoothstep(bounds.x, max(bounds.x + 1e-5, bounds.y), weight);
}

float WorldNormalMask(float first, float second, float weight, uint worldFlags)
{
    if (worldFlags & WorldNoEnvFirst) first = 0;
    if (worldFlags & WorldNoEnvSecond) second = 0;
    return lerp(first, second, weight);
}

bool WorldDirectionalPages(float stepU, uint worldFlags)
{
    return (worldFlags & 4u) && !(worldFlags & WorldFlatLightmap) && stepU > 0;
}

// SSBump's three lobe weights encode both direction and self-shadowing.
// Preserve their magnitude for projected diffuse only; the view reflection
// and the surface buffer still need a unit normal.
float3 WorldProjectedNormal(float3 normal, float3 lobes, uint worldFlags)
{
    if ((worldFlags & (WorldEnhanced | 64u)) == (WorldEnhanced | 64u))
        return normal * length(lobes);
    return normal;
}

// A legacy cube has no authored PBR roughness. Use the actual filtered mip
// footprint only to fade SSR for blurry samples. No mip chain means no SSR.
float4 WorldProbeResponse(float3 mask, float lod, uint levels, uint worldFlags)
{
    // CalculateLevelOfDetail is clamped to the sampled mip range.
    if (!(worldFlags & WorldLegacyProbe) || levels < 2 || lod < 0 ||
        (asuint(lod) & 0x7f800000u) == 0x7f800000u)
        return float4(0, 0, 0, 1);
    float3 response = mask * ((worldFlags & WorldScaledProbe) ? 1.0 / 16.0 : 1.0);
    // Overbright and negative artistic tints cannot round-trip through RT6.
    if (any((asuint(response) & 0x7f800000u) == 0x7f800000u) ||
        any(response < 0) || any(response > 1) || !any(response > 0))
        return float4(0, 0, 0, 1);
    return float4(response, saturate(lod / (levels - 1)));
}

// Source blends alpha for the environment mask but uses base 1 for coverage.
// Using the second layer's mask for clipping punches holes in displacements.
float WorldCoverage(float firstAlpha, float blendedAlpha, uint worldFlags)
{
    if (!(worldFlags & WorldEnhanced)) return blendedAlpha;
    return (worldFlags & 512u) ? 1 : firstAlpha;
}

// Opposing normals can cancel at a transition. Use the geometric normal and
// flat baked page there. Zero SSBump lobes instead represent full occlusion.
bool WorldValidNormal(float3 normal)
{
    return dot(normal, normal) > 1e-6;
}

float3 WorldDataChannels(float3 v, uint worldFlags, uint viewBit)
{
    // Prefer filtering in the authored data space. Only the legacy sRGB
    // fallback needs to recover encoded values after texture filtering.
    if (worldFlags & viewBit) return v;
    return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(saturate(v), 1.0 / 2.4) - 0.055;
}

float4 DecodeWorldBump(float4 v, uint worldFlags, bool second)
{
    if (worldFlags & (second ? 256u : 128u))
    {
        float2 xy = 2 * v.xy - 1;
        return float4(xy, sqrt(saturate(1 - dot(xy, xy))), 1);
    }
    float3 data = WorldDataChannels(v.rgb, worldFlags, second ? WorldBump2Linear : WorldBumpLinear);
    // SSBump stores direct lobe weights. Alpha is never sRGB decoded.
    return float4((worldFlags & 64) ? data : data * 2 - 1, v.a);
}
