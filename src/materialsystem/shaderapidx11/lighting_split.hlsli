#ifndef DX11_LIGHTING_SPLIT_HLSLI
#define DX11_LIGHTING_SPLIT_HLSLI

// Preserve the negative pole when either folded coordinate is exactly zero.
float2 SceneOctFold(float2 xy)
{
    return (1 - abs(xy.yx)) * (xy >= 0 ? 1.0 : -1.0);
}

// The low bits keep the material family for spatial filtering and SSR.
// Bit 7 marks a brush whose vertex or model transform may change. Keep it
// in the previous surface too: history is invalid in either direction.
static const uint SceneUntrackedBrush = 128u;
uint SceneWorldClass(uint worldFlags, bool pbr)
{
    return (pbr ? 4u : 1u) | ((worldFlags & (1u << 16)) ? SceneUntrackedBrush : 0u);
}

bool SceneStaticReceiver(uint materialClass)
{
    return materialClass == 1 || materialClass == 4;
}

float4 PackSceneSurface(float3 normal, float roughness, uint materialClass)
{
    float norm = dot(abs(normal), 1.0.xxx);
    if (norm <= 1e-8) return 0;
    float2 xy = normal.xy / norm;
    if (normal.z < 0) xy = SceneOctFold(xy);
    return float4(xy * 0.5 + 0.5, saturate(roughness), materialClass / 255.0);
}

float3 DecodeSceneNormal(float2 packed)
{
    float2 xy = packed * 2 - 1;
    float3 n = float3(xy, 1 - abs(xy.x) - abs(xy.y));
    if (n.z < 0) n.xy = SceneOctFold(xy);
    return normalize(n);
}

// Linear, pre-fog terms. Keep MRT packing and the choice of eligible passes
// outside these functions. Legacy materials use albedo as their diffuse response.
float3 PbrDirectDiffuseResponse(float3 diffuse, float3 F0, float VoH)
{
    float3 F = F0 + (1 - F0) * pow(1 - saturate(VoH), 5);
    return (1 - F) * diffuse; // diffuse already includes (1 - metallic)
}

// ProjectedLight already includes N.L, shadow, cookie and attenuation. Pass 1
// for opaque additive draws. Never feed a lightmap or unclassified model light.
float3 DynamicDiffuseSource(float3 diffuseResponse, float3 projectedLight, float coverage)
{
    return max(diffuseResponse * projectedLight, 0) * saturate(coverage);
}

struct IndirectLighting
{
    float3 receiver;
    float3 ambient;
    float3 reflectionWeight;
    float3 reflection;
};

// For legacy diffuse, use zero specularWeight and zero probeScale. If the
// lightmap mixes direct and ambient lighting, leave ambientIrradiance zero
// and keep the baked term in scene color. With no probe, PBR still uses F0
// for diffuse energy conservation but sets probeScale to zero.
IndirectLighting SplitIndirectLighting(float3 diffuse, float3 ambientIrradiance,
                                       float3 specularWeight, float3 probe, float probeScale)
{
    IndirectLighting terms;
    terms.receiver = (1 - specularWeight) * diffuse;
    terms.ambient = terms.receiver * ambientIrradiance;
    // Source's RGBA16 probe scale decodes that texture only. SSR radiance is
    // already linear HDR, so the normalized RT6 weight must exclude this scale.
    terms.reflectionWeight = specularWeight;
    terms.reflection = probe * probeScale * specularWeight;
    return terms;
}

struct SceneLightingOutput
{
    float4 scene : SV_Target0;
    float4 surface : SV_Target1; // octahedral world normal, roughness, material class
    float3 dynamicDiffuse : SV_Target2;
    float3 ambient : SV_Target3;
    float4 receiver : SV_Target4;
    float3 reflection : SV_Target5;
    float4 reflectionWeight : SV_Target6;
};

SceneLightingOutput PackSceneLighting(float4 scene, float4 surface, float3 dynamicDiffuse,
                                      IndirectLighting terms, float materialAO,
                                      float transmission, bool hasProbe)
{
    SceneLightingOutput result;
    result.scene = scene;
    result.surface = surface;
    result.dynamicDiffuse = dynamicDiffuse;
    float attenuation = materialAO * transmission;
    result.ambient = terms.ambient * attenuation;
    result.receiver = float4(terms.receiver * materialAO, transmission);
    result.reflection = hasProbe ? terms.reflection * attenuation : 0;
    result.reflectionWeight = float4(hasProbe ? terms.reflectionWeight * attenuation : 0, materialAO);
    return result;
}

// Independent blending must disable writes to all targets except 0 and 2.
SceneLightingOutput PackProjectedLighting(float4 scene, float3 dynamicDiffuse, float transmission)
{
    SceneLightingOutput result = (SceneLightingOutput)0;
    // The base pass supplied the fog color. Only the eye-facing contribution
    // travels through this fog. RT2 is incident radiance for other receivers.
    result.scene = float4(min(scene.rgb * transmission, 65504.0), scene.a);
    result.dynamicDiffuse = dynamicDiffuse;
    return result;
}

// Add this signed RGB delta to the fogged scene before transparency. Both
// RT3 and RT4.rgb already include ORM AO, so apply only extra occlusion.
// SSR replaces the existing probe contribution and preserves it on a miss.
float3 IndirectLightingDelta(float3 ambient, float4 receiver, float3 reflection,
                             float4 reflectionWeight, float visibility, float3 bounce,
                             float3 ssr, float confidence)
{
    float ao = reflectionWeight.a;
    float relativeAO = ao > 0 ? saturate(visibility / ao) : 1;
    float3 delta = ambient * (relativeAO - 1) + receiver.rgb * receiver.a * bounce * relativeAO;
    return delta + (ssr * reflectionWeight.rgb - reflection) * saturate(confidence);
}

#endif
