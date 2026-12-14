// LightmappedGeneric and WorldVertexTransition share Source's packed BSP pages.
#include "flashlight.hlsli"
#include "fog.hlsli"
#include "lighting_split.hlsli"
#include "world_channels.hlsli"
cbuffer WorldConstants : register(b0)
{
    row_major float4x4 modelViewProjection;
    float4 tint;
    float4 baseU;
    float4 baseV;
    float lightmapScale;
    float alphaReference;
    uint flags;
    float ssBumpScale;
    row_major float4x4 model;
    ProjectorData projector;
    float4 bumpU, bumpV;
    float3 envTint;
    float fresnel;
    float4 detailTintBlend;
    float detailScale;
    float3 reflectionTint;
    float4 blendU, blendV;
    float4 maskU, maskV;
};

Texture2D baseTexture : register(t0);
Texture2D lightmapTexture : register(t1);
Texture2D dynamicLightmap : register(t2);
SamplerState baseSampler : register(s0);
SamplerState lightmapSampler : register(s1);
TextureCube environment : register(t8);
Texture2D secondBase : register(t9);
Texture2D bump : register(t10);
Texture2D secondBump : register(t11);
Texture2D blendModulation : register(t12);
Texture2D envMask : register(t13);
SamplerState envSampler : register(s8);
SamplerState secondSampler : register(s9);
SamplerState bumpSampler : register(s10);
SamplerState secondBumpSampler : register(s11);
SamplerState blendSampler : register(s12);
SamplerState maskSampler : register(s13);
Texture2D detailTexture : register(t15);
SamplerState detailSampler : register(s15);

float3 WorldDetail(float2 uv)
{
    if (detailTintBlend.w <= 0)
        return 1.0.xxx;
    float3 detail = detailTexture.Sample(detailSampler, uv * detailScale).rgb;
    return lerp(1.0.xxx, 2 * detail * detailTintBlend.rgb, detailTintBlend.w);
}

struct WorldInterpolants
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 lightmapUV : TEXCOORD1;
    float4 color : COLOR0;
    float3 worldPosition : TEXCOORD2;
    float4 bumpBlend : TEXCOORD3;
    float4 maskUV : TEXCOORD4;
};

WorldInterpolants WorldVS(float3 position : POSITION, float2 uv : TEXCOORD0,
                          float2 lightmapUV : TEXCOORD1, float2 bumpOffset : TEXCOORD2, float4 color : COLOR0)
{
    WorldInterpolants output;
    output.position = mul(float4(position, 1), modelViewProjection);
    float4 coord = float4(uv, 0, 1);
    output.uv = float2(dot(coord, baseU), dot(coord, baseV));
    output.lightmapUV = lightmapUV;
    output.bumpBlend = float4(dot(coord, bumpU), dot(coord, bumpV), bumpOffset.x, color.a);
    output.maskUV = (flags & WorldEnhanced)
        ? float4(dot(coord, blendU), dot(coord, blendV), dot(coord, maskU), dot(coord, maskV))
        : output.uv.xyxy;
    output.color = float4(color.rgb, (flags & 2048) ? color.a : 1.0) * tint;
    output.worldPosition = mul(float4(position, 1), model).xyz;
    return output;
}

float3 Unit(float3 v)
{
    return v * rsqrt(max(dot(v, v), 1e-12));
}

static const float3x3 basis = float3x3(0.8164966, 0, 0.5773503,
                                    -0.4082483,  0.7071068, 0.5773503,
                                    -0.4082483, -0.7071068, 0.5773503);

float3 DirectionalLightmap(float2 page, float2 stepUV, float3 weights)
{
    return lightmapTexture.SampleLevel(lightmapSampler, page + stepUV, 0).rgb * weights.x
               + lightmapTexture.SampleLevel(lightmapSampler, page + 2 * stepUV, 0).rgb * weights.y
               + lightmapTexture.SampleLevel(lightmapSampler, page + 3 * stepUV, 0).rgb * weights.z;
}

// Use the native flat-page dlight increment only. Directional lobes are
// normalized against the combined page, so their difference is not linear.
float3 WorldDynamicSource(float2 uv, float3 response, float3 total)
{
    float3 dynamic = 0;
    [branch] if (flags & (1u << 24))
    {
        float3 incident = dynamicLightmap.SampleLevel(lightmapSampler, uv, 0).rgb * 16;
        dynamic = min(incident, max(total, 0)) * max(response, 0);
    }
    return dynamic;
}

SceneLightingOutput ShadeWorld(WorldInterpolants input)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    float4 base = baseTexture.Sample(baseSampler, input.uv);
    float firstAlpha = base.a;
    float weight = input.bumpBlend.w;
    if (flags & 2)
    {
        float2 rg = 0;
        if (flags & 16)
            rg = WorldDataChannels(blendModulation.Sample(blendSampler, input.maskUV.xy).rgb,
                                   flags, WorldBlendLinear).rg;
        weight = WorldTransitionWeight(weight, rg, flags);
        base = lerp(base, secondBase.Sample(secondSampler, input.uv), weight);
    }
    base.rgb *= WorldDetail(input.uv);
    float4 albedo = float4(base.rgb, WorldCoverage(firstAlpha, base.a, flags)) * input.color;
    clip(albedo.a - alphaReference);
    float3 dx = ddx(input.worldPosition), dy = ddy(input.worldPosition);
    float3 n = Unit(cross(dy, dx));
    float4 normalMap = float4(0, 0, 1, 1);
    float2 uv = input.bumpBlend.xy;
    float2 stepUV = float2(input.bumpBlend.z, 0);
    bool directional = WorldDirectionalPages(stepUV.x, flags);
    if (flags & 4)
    {
        normalMap = DecodeWorldBump(bump.Sample(bumpSampler, uv), flags, false);
        if (flags & 8)
        {
            float4 other = DecodeWorldBump(secondBump.Sample(secondBumpSampler, uv), flags, true);
            normalMap.xyz = lerp(normalMap.xyz, other.xyz, weight);
            normalMap.a = WorldNormalMask(normalMap.a, other.a, weight, flags);
        }
        else if (flags & (WorldNoEnvFirst | WorldNoEnvSecond))
            normalMap.a = WorldNormalMask(normalMap.a, normalMap.a, weight, flags);
        float3 local = (flags & 64) ? mul(normalMap.xyz, basis) : normalMap.xyz;
        float2 du = ddx(uv), dv = ddy(uv);
        float handedness = du.x * dv.y < du.y * dv.x ? -1 : 1;
        float3 t = Unit(dx * dv.y - dy * du.y) * handedness;
        float3 b = Unit(dy * du.x - dx * dv.x) * handedness;
        float3 mapped = t * local.x + b * local.y + n * local.z;
        if ((flags & WorldEnhanced) && (!WorldValidNormal(mapped) || abs(du.x * dv.y - du.y * dv.x) <= 1e-12))
        {
            if (!(flags & 64)) directional = false;
        }
        else
            n = Unit(mapped);
    }
    if (projector.colorEnabled.w)
    {
        float3 light = ProjectedLight(projector, input.worldPosition, WorldProjectedNormal(n, normalMap.xyz, flags));
        float4 scene = float4(albedo.rgb * light, input.color.a);
        output = PackProjectedLighting(scene, DynamicDiffuseSource(albedo.rgb, light, 1),
                                       SceneTransmission(input.worldPosition));
    }
    else
    {
        float3 irradiance;
        if (directional)
        {
            // The flat page is followed by three directional lobes. SSBump
            // supplies direct weights rather than a conventional encoded normal.
            float3 weights = normalMap.xyz;
            if (!(flags & 64))
            {
                weights = saturate(mul(basis, weights));
                weights *= weights;
                weights /= max(dot(weights, float3(1, 1, 1)), 1e-6);
            }
            else
                weights *= ssBumpScale;
            irradiance = DirectionalLightmap(input.lightmapUV, stepUV, weights);
        }
        else
            irradiance = lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV, 0).rgb;
        float3 rgb = albedo.rgb * irradiance * lightmapScale;
        // Mixed BSP lighting stays entirely in scene color. The additive
        // legacy probe must not reduce the independent diffuse GI receiver.
        IndirectLighting terms = SplitIndirectLighting(albedo.rgb, 0, 0, 0, 0);
        float footprint = 1;
        if (flags & 1)
        {
            float3 eye = Unit(sceneEye.xyz - input.worldPosition);
            float3 mask = envTint;
            if (flags & 32) mask *= WorldDataChannels(envMask.Sample(maskSampler, input.maskUV.zw).rgb, flags, WorldMaskLinear);
            if (flags & 512) mask *= 1 - base.a;
            if (flags & 1024) mask *= normalMap.a;
            float edge = 1 - saturate(dot(n, eye));
            mask *= lerp(fresnel, 1, edge * edge * edge * edge * edge);
            float3 direction = reflect(-eye, n);
            float3 reflection = environment.Sample(envSampler, direction).rgb * mask;
            rgb += reflection;
            if (flags & WorldLegacyProbe)
            {
                uint width, height, levels;
                environment.GetDimensions(0, width, height, levels);
                float lod = environment.CalculateLevelOfDetail(envSampler, direction);
                float4 response = WorldProbeResponse(mask, lod, levels, flags);
                terms.reflectionWeight = response.rgb;
                terms.reflection = any(response.rgb > 0) ? reflection : 0;
                footprint = response.a;
            }
        }
        float4 scene = float4(SceneFog(rgb, input.worldPosition), albedo.a);
        float transmission = SceneTransmission(input.worldPosition);
        output = PackSceneLighting(scene, PackSceneSurface(n, footprint, SceneWorldClass(flags, false)),
                                   WorldDynamicSource(input.lightmapUV, albedo.rgb, irradiance * lightmapScale), terms, 1,
                                   transmission, (flags & WorldLegacyProbe) != 0);
    }
    return output;
}

float4 WorldPS(WorldInterpolants input) : SV_Target
{
    return ShadeWorld(input).scene;
}

SceneLightingOutput WorldScenePS(WorldInterpolants input)
{
    return ShadeWorld(input);
}

#include "pbr_common.hlsli"
Texture2D normalTexture : register(t7);
SamplerState normalSampler : register(s7);

SceneLightingOutput ShadePbrWorld(WorldInterpolants input)
{
    float3 dx = ddx(input.worldPosition), dy = ddy(input.worldPosition);
    float3 n = Unit(cross(dy, dx));
    float3 local = float3(0, 0, 1);
    if (pbrFlags & 1)
    {
        float3 map = PbrDecodeNormal(normalTexture.Sample(normalSampler, input.uv).xyz, pbrFlags);
        float2 du = ddx(input.uv), dv = ddy(input.uv);
        n = PbrWorldNormal(n, dx, dy, du, dv, map, local);
    }
    // Modulate only albedo. Tangent normals and ORM use the unchanged base UV.
    PbrSurface s = ReadPbrSurface(n, input.uv, input.color.rgb * WorldDetail(input.uv), input.worldPosition);
    SceneLightingOutput output = (SceneLightingOutput)0;
    if (projector.colorEnabled.w)
        output = PbrProjected(s, input.worldPosition);
    else
    {
        // A new normal map cannot add directional pages to a flat BSP face.
        bool ssBump = (flags & 64) != 0;
        float4 source = float4(0, 0, 0, 1);
        if (ssBump) source = bump.Sample(bumpSampler, input.bumpBlend.xy);
        float3 baked;
        if ((pbrFlags & 1) && WorldDirectionalPages(input.bumpBlend.z, flags))
        {
            float3 lobes = ssBump ? WorldDataChannels(source.rgb, flags, WorldBumpLinear) : mul(basis, local);
            float3 weights = PbrBakedWeights(lobes, ssBump, ssBumpScale);
            baked = DirectionalLightmap(input.lightmapUV, float2(input.bumpBlend.z, 0), weights);
        }
        else
            baked = lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV, 0).rgb;
        IndirectLighting terms;
        float3 mask = ssBump ? PbrReflectionMask(reflectionTint, source.a) : 1.0.xxx;
        float3 rgb = PbrIndirect(s, baked * lightmapScale, 0, mask, terms);
        float4 scene = float4(min(SceneFog(rgb, input.worldPosition), 65504.0), 1);
        float transmission = SceneTransmission(input.worldPosition);
        output = PackSceneLighting(scene, PackSceneSurface(s.N, s.roughness, SceneWorldClass(flags, true)),
                                 WorldDynamicSource(input.lightmapUV, terms.receiver * s.ao, baked * lightmapScale), terms, s.ao,
                                 transmission, (pbrFlags & 4) != 0);
    }
    return output;
}

float4 WorldPbrPS(WorldInterpolants input) : SV_Target
{
    return ShadePbrWorld(input).scene;
}

SceneLightingOutput WorldPbrScenePS(WorldInterpolants input)
{
    return ShadePbrWorld(input);
}
