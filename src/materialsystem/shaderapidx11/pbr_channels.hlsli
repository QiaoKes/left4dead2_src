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

float3 PbrDecodeOrm(float3 data, uint flags, float roughness, float metallic)
{
    if (flags & 2)
        return saturate(data);
    return saturate(float3(1, (flags & 8) ? data.r : roughness, metallic));
}
