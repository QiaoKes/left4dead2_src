// Opaque PBR v1. All lighting and probe samples are linear HDR.
#include "pbr_channels.hlsli"
cbuffer PbrMaterial : register(b2)
{
    float pbrRoughness;
    float pbrMetallic;
    uint pbrFlags;
    float pbrEnvScale;
};
Texture2D<float4> pbrOrm : register(t11);
SamplerState pbrOrmSampler : register(s11);
TextureCube<float4> pbrEnvironment : register(t12);
SamplerState pbrEnvironmentSampler : register(s12);
Texture2D<float2> pbrBrdf : register(t13);
SamplerState pbrBrdfSampler : register(s13);

struct PbrSurface
{
    float3 N, V, diffuse, F0;
    float NoV, roughness, alpha2, ao;
};

float3 PbrUnit(float3 value)
{
    return value * rsqrt(max(dot(value, value), 1e-12));
}

PbrSurface ReadPbrSurface(float3 normal, float2 uv, float3 color, float3 worldPosition)
{
    PbrSurface s;
    s.N = normal;
    float3 data = 0;
    if (pbrFlags & (2 | 8))
        data = pbrOrm.Sample(pbrOrmSampler, uv).rgb;
    float3 orm = PbrDecodeOrm(data, pbrFlags, pbrRoughness, pbrMetallic);
    s.ao = orm.r;
    s.roughness = orm.g;
    // Limit the direct specular spike at zero roughness, without shifting LUT UVs.
    float alpha = max(orm.g * orm.g, 0.002);
    s.alpha2 = alpha * alpha;
    float3 base = saturate(baseTexture.Sample(baseSampler, uv).rgb * color);
    s.diffuse = base * (1 - orm.b);
    s.F0 = lerp(0.04.xxx, base, orm.b);
    s.V = PbrUnit(sceneEye.xyz - worldPosition);
    s.NoV = max(saturate(dot(s.N, s.V)), 1e-4);
    return s;
}

// Returns pi * BRDF. Source lights are scaled for albedo * light * N.L,
// so this preserves their diffuse units and scales the GGX term consistently.
float3 PbrResponse(PbrSurface s, float3 L)
{
    float NoL = saturate(dot(s.N, L));
    if (NoL <= 0) return 0;
    float3 H = PbrUnit(L + s.V);
    float NoH = saturate(dot(s.N, H));
    float VoH = saturate(dot(s.V, H));
    float3 F = s.F0 + (1 - s.F0) * pow(1 - VoH, 5);
    float d = 1 - NoH * NoH + NoH * NoH * s.alpha2;
    float piD = s.alpha2 / max(d * d, 1e-12);
    // Height-correlated Smith visibility, including the 1 / (4 NoL NoV) factor.
    float gv = NoL * sqrt(s.NoV * s.NoV * (1 - s.alpha2) + s.alpha2);
    float gl = s.NoV * sqrt(NoL * NoL * (1 - s.alpha2) + s.alpha2);
    float visibility = 0.5 / max(gv + gl, 1e-6);
    return (1 - F) * s.diffuse + F * (piD * visibility);
}

float3 PbrIndirect(PbrSurface s, float3 baked, float3 ambient, out IndirectLighting terms)
{
    float3 specularWeight = s.F0;
    float3 specular = 0;
    float3 probe = 0;
    if (pbrFlags & 4)
    {
        // Existing Source probes have conventional mips, not offline GGX mips.
        uint width, height, levels;
        pbrEnvironment.GetDimensions(0, width, height, levels);
        float lod = s.roughness * (max(levels, 1u) - 1);
        probe = pbrEnvironment.SampleLevel(pbrEnvironmentSampler, reflect(-s.V, s.N), lod).rgb;
        float2 ab = pbrBrdf.SampleLevel(pbrBrdfSampler, float2(s.NoV, s.roughness), 0);
        specularWeight = saturate(s.F0 * ab.x + ab.y);
        specular = probe * pbrEnvScale * specularWeight;
    }
    terms = SplitIndirectLighting(s.diffuse, ambient, specularWeight, probe, (pbrFlags & 4) ? pbrEnvScale : 0);
    return ((1 - specularWeight) * s.diffuse * (baked + ambient) + specular) * s.ao;
}

SceneLightingOutput PbrProjected(PbrSurface s, float3 worldPosition)
{
    // ProjectedLight includes N.L, cookie, attenuation and the PCF shadow.
    float3 L = PbrUnit(projector.originRange.xyz - worldPosition);
    float3 light = ProjectedLight(projector, worldPosition, s.N);
    float3 direct = light * PbrResponse(s, L);
    // The base pass already supplied the fog color. Attenuate only this light.
    float3 transmission = SceneFog(1.0.xxx, worldPosition) - SceneFog(0.0.xxx, worldPosition);
    // Mirror-like highlights may exceed the finite range of the FP16 scene.
    float4 scene = float4(min(direct * transmission, 65504.0), 1);
    float3 diffuse = PbrDirectDiffuseResponse(s.diffuse, s.F0, dot(s.V, PbrUnit(L + s.V)));
    return PackProjectedLighting(scene, DynamicDiffuseSource(diffuse, light, 1));
}
