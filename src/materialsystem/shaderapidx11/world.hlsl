// LightmappedGeneric: diffuse base and a single non-bumped lightmap page.
// Both LDR SRVs decode sRGB. The destination RTV encodes linear output.
#include "flashlight.hlsli"
cbuffer WorldConstants : register(b0)
{
    row_major float4x4 modelViewProjection;
    float4 tint;
    float4 baseU;
    float4 baseV;
    float lightmapScale;
    float alphaReference;
    float2 padding;
    row_major float4x4 model;
    ProjectorData projector;
};

Texture2D baseTexture : register(t0);
Texture2D lightmapTexture : register(t1);
SamplerState baseSampler : register(s0);
SamplerState lightmapSampler : register(s1);

struct WorldInterpolants
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 lightmapUV : TEXCOORD1;
    float4 color : COLOR0;
    float3 worldPosition : TEXCOORD2;
};

WorldInterpolants WorldVS(float3 position : POSITION, float2 uv : TEXCOORD0,
                          float2 lightmapUV : TEXCOORD1, float4 color : COLOR0)
{
    WorldInterpolants output;
    output.position = mul(float4(position, 1), modelViewProjection);
    float4 coord = float4(uv, 0, 1);
    output.uv = float2(dot(coord, baseU), dot(coord, baseV));
    output.lightmapUV = lightmapUV;
    output.color = color * tint;
    output.worldPosition = mul(float4(position, 1), model).xyz;
    return output;
}

float4 WorldPS(WorldInterpolants input) : SV_Target
{
    float4 albedo = baseTexture.Sample(baseSampler, input.uv) * input.color;
    float3 irradiance = lightmapTexture.Sample(lightmapSampler, input.lightmapUV).rgb;
    clip(albedo.a - alphaReference);
    if (projector.colorEnabled.w)
    {
        // BSP's compact stream has no normal. Reconstruct the face normal
        // from the two screen derivatives, oriented towards the viewer.
        float3 n = cross(ddy(input.worldPosition), ddx(input.worldPosition));
        n *= rsqrt(max(dot(n, n), 1e-12));
        return float4(albedo.rgb * ProjectedLight(projector, input.worldPosition, n), input.color.a);
    }
    return float4(albedo.rgb * irradiance * lightmapScale, albedo.a);
}
