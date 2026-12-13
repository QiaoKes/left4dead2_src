// LightmappedGeneric and WorldVertexTransition share Source's packed BSP pages.
#include "flashlight.hlsli"
#include "fog.hlsli"
#include "lighting_split.hlsli"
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
};

Texture2D baseTexture : register(t0);
Texture2D lightmapTexture : register(t1);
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

struct WorldInterpolants
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 lightmapUV : TEXCOORD1;
    float4 color : COLOR0;
    float3 worldPosition : TEXCOORD2;
    float4 bumpBlend : TEXCOORD3;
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
    output.color = float4(color.rgb, (flags & 2048) ? color.a : 1.0) * tint;
    output.worldPosition = mul(float4(position, 1), model).xyz;
    return output;
}

float3 Unit(float3 v)
{
    return v * rsqrt(max(dot(v, v), 1e-12));
}

// Eight-bit material textures currently have sRGB views. Restore encoded
// data channels before interpreting masks and tangent-space normals.
float3 RawWorldChannels(float3 v)
{
    return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(saturate(v), 1.0 / 2.4) - 0.055;
}

float4 DecodeBump(float4 v, bool bc5)
{
    if (bc5)
    {
        float2 xy = 2 * v.xy - 1;
        return float4(xy, sqrt(saturate(1 - dot(xy, xy))), 1);
    }
    float3 data = RawWorldChannels(v.rgb);
    return float4((flags & 64) ? data : data * 2 - 1, v.a);
}

SceneLightingOutput ShadeWorld(WorldInterpolants input)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    float4 base = baseTexture.Sample(baseSampler, input.uv);
    float weight = input.bumpBlend.w;
    if (flags & 2)
    {
        if (flags & 16)
        {
            float2 rg = RawWorldChannels(blendModulation.Sample(blendSampler, input.uv).rgb).rg;
            float lo = saturate(rg.y - rg.x);
            weight = smoothstep(lo, max(lo + 1e-5, saturate(rg.y + rg.x)), weight);
        }
        base = lerp(base, secondBase.Sample(secondSampler, input.uv), weight);
    }
    float4 albedo = base * input.color;
    clip(albedo.a - alphaReference);
    float3 dx = ddx(input.worldPosition), dy = ddy(input.worldPosition);
    float3 n = Unit(cross(dy, dx));
    float4 normalMap = float4(0, 0, 1, 1);
    float2 uv = input.bumpBlend.xy;
    float2 stepUV = float2(input.bumpBlend.z, 0);
    static const float3x3 basis = float3x3(0.8164966, 0, 0.5773503,
                                        -0.4082483,  0.7071068, 0.5773503,
                                        -0.4082483, -0.7071068, 0.5773503);
    if (flags & 4)
    {
        normalMap = DecodeBump(bump.Sample(bumpSampler, uv), (flags & 128) != 0);
        if (flags & 8)
            normalMap = lerp(normalMap, DecodeBump(secondBump.Sample(secondBumpSampler, uv), (flags & 256) != 0), weight);
        float3 local = (flags & 64) ? mul(normalMap.xyz, basis) : normalMap.xyz;
        float2 du = ddx(uv), dv = ddy(uv);
        float handedness = du.x * dv.y < du.y * dv.x ? -1 : 1;
        float3 t = Unit(dx * dv.y - dy * du.y) * handedness;
        float3 b = Unit(dy * du.x - dx * dv.x) * handedness;
        n = Unit(t * local.x + b * local.y + n * local.z);
    }
    if (projector.colorEnabled.w)
    {
        float3 light = ProjectedLight(projector, input.worldPosition, n);
        float4 scene = float4(albedo.rgb * light, input.color.a);
        output = PackProjectedLighting(scene, DynamicDiffuseSource(albedo.rgb, light, 1));
    }
    else
    {
        float3 irradiance;
        if ((flags & 4) && stepUV.x > 0)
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
            irradiance = lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV + stepUV, 0).rgb * weights.x
                       + lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV + 2 * stepUV, 0).rgb * weights.y
                       + lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV + 3 * stepUV, 0).rgb * weights.z;
        }
        else
            irradiance = lightmapTexture.SampleLevel(lightmapSampler, input.lightmapUV, 0).rgb;
        float3 rgb = albedo.rgb * irradiance * lightmapScale;
        if (flags & 1)
        {
            float3 eye = Unit(sceneEye.xyz - input.worldPosition);
            float3 mask = envTint;
            if (flags & 32) mask *= RawWorldChannels(envMask.Sample(maskSampler, input.uv).rgb);
            if (flags & 512) mask *= 1 - base.a;
            if (flags & 1024) mask *= normalMap.a;
            float edge = 1 - saturate(dot(n, eye));
            mask *= lerp(fresnel, 1, edge * edge * edge * edge * edge);
            rgb += environment.Sample(envSampler, reflect(-eye, n)).rgb * mask;
        }
        float4 scene = float4(SceneFog(rgb, input.worldPosition), albedo.a);
        // BSP pages mix direct and indirect light. They stay entirely in scene color.
        IndirectLighting terms = SplitIndirectLighting(albedo.rgb, 0, 0, 0, 0);
        float transmission = SceneFog(1, input.worldPosition).r - SceneFog(0, input.worldPosition).r;
        output = PackSceneLighting(scene, PackSceneSurface(n, 1, 1), 0, terms, 1, transmission, false);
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
