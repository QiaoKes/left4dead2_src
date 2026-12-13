// Source tangent space. BC5_UNORM stores X and Y in red and green.
// Quantization can move a grazing normal outside the unit disk. Both callers
// normalize after checking for invalid RGB normals and degenerate tangents.
float3 PbrDecodeNormal(float3 encoded, uint flags)
{
    float3 n = encoded * 2 - 1;
    if (flags & 16)
        n.z = sqrt(saturate(1 - dot(n.xy, n.xy)));
    return n;
}

// SSBump stores three directional lightmap weights, not an encoded XYZ normal.
float3 PbrBakedWeights(float3 lobes, bool ssBump, float scale)
{
    if (ssBump) return lobes * scale;
    float3 weights = saturate(lobes);
    weights *= weights;
    return weights / max(dot(weights, 1.0.xxx), 1e-6);
}

float3 PbrReflectionMask(float3 tint, float alpha)
{
    return saturate(tint * alpha);
}

float3 PbrDecodeOrm(float3 data, uint flags, float roughness, float metallic)
{
    if (flags & 2)
        return saturate(data);
    return saturate(float3(1, (flags & 8) ? data.r : roughness, metallic));
}

// Screen Y increases downwards. Mirroring either UV axis also changes
// handedness. Keep the decoded tangent normal for directional lightmaps.
float3 PbrWorldNormal(float3 n, float3 dx, float3 dy, float2 du, float2 dv,
                      float3 map, out float3 local)
{
    local = float3(0, 0, 1);
    float det = du.x * dv.y - du.y * dv.x;
    float3 tangent = dx * dv.y - dy * du.y;
    if (abs(det) > 1e-12 && dot(tangent, tangent) > 1e-12 && dot(map, map) > 1e-6)
    {
        float3 t = normalize(tangent) * sign(det);
        float3 b = cross(t, n) * sign(det);
        local = normalize(map);
        float3 world = t * local.x + b * local.y + n * local.z;
        n = world * rsqrt(max(dot(world, world), 1e-12));
    }
    return n;
}
