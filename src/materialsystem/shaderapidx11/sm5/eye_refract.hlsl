// 491f7e1 eye_refract_vs20.fxc / eye_refract_ps2x.fxc, PC shader model 3.
// eye_refract_helper.cpp supplies separate VS and PS origin/projection pairs.
#define SOURCE_FLEX 1
#ifndef VERTEX_STAGE
#define DOPIXELFOG 1
#endif
#include "source.hlsli"

struct EyeVaryings
{
    float4 position : SV_Position;
    float2 socketUV : TEXCOORD0;
    float3 diffuse : TEXCOORD1;
    float3 viewTS : TEXCOORD2;
    float3 world : TEXCOORD3;
    float3 normal : TEXCOORD4;
    float3 tangent : TEXCOORD5;
    float3 binormal : TEXCOORD6;
#if FLASHLIGHT
    float4 cookiePosition : TEXCOORD7;
#else
    float4 attenuation : TEXCOORD7;
#endif
#ifdef VERTEX_STAGE
    float4 clip0 : SV_ClipDistance0;
    float2 clip1 : SV_ClipDistance1;
#endif
};

float3 TangentSpace(EyeVaryings basis, float3 vectorWS)
{
    return float3(dot(vectorWS, basis.tangent), dot(vectorWS, basis.binormal), dot(vectorWS, basis.normal));
}

#ifdef VERTEX_STAGE
#include "vertex_lighting.hlsli"

EyeVaryings main(VertexInput input)
{
    EyeVaryings result = (EyeVaryings)0;
    result.socketUV = input.uv;
    result.world = SkinnedPosition(input, ModelRows(input));
    Varyings projection = (Varyings)0;
    SetPosition(projection, Project(float4(result.world, 1), 8), result.world);
    result.position = projection.position;
    result.clip0 = projection.clip0;
    result.clip1 = projection.clip1;

    // The iris projection determines the socket axes. The tangent frame
    // follows the spherical eye even when the original mesh has flat normals.
    result.normal = normalize(result.world - c[48].xyz);
    result.tangent = normalize(cross(normalize(-c[51].xyz), result.normal));
    result.binormal = normalize(cross(result.normal, result.tangent));
    result.viewTS = normalize(TangentSpace(result, normalize(result.world - c[2].xyz)));
#if DYNAMIC_LIGHT || FLASHLIGHT
    float3 left = normalize(-c[50].xyz);
    float3 bent = normalize(result.normal - 0.5f * dot(result.normal, left) * left);
#endif
#if FLASHLIGHT
    // The original evaluates Lambert at the vertices using the bent normal.
    result.cookiePosition = Project(float4(result.world, 1), 54);
    result.diffuse = saturate(dot(bent, normalize(c[52].xyz - result.world)));
#elif DYNAMIC_LIGHT
    [unroll] for (int j = 0; j < 4; ++j)
    {
        if (c[3].x >= j + 1)
        {
            result.diffuse += LocalLight(j, result.world, bent);
            result.attenuation[j] = VertexAttenuation(j, result.world);
        }
    }
    float3 squared = bent * bent;
    result.diffuse += squared.x * c[bent.x < 0 ? 22 : 21].rgb +
                      squared.y * c[bent.y < 0 ? 24 : 23].rgb +
                      squared.z * c[bent.z < 0 ? 26 : 25].rgb;
#endif
    return result;
}
#else
#if FLASHLIGHT
#define FLASH_COOKIE t5
#define FLASH_SAMPLER s5
#define FLASH_EYE 1
#define FLASH_DEPTH t6
#define FLASH_DEPTH_SAMPLER s6
#define FLASH_NOISE t7
#define FLASH_NOISE_SAMPLER s7
#include "flashlight.hlsli"
#define EYE_LIGHT_COUNT 1
#else
#define EYE_LIGHT_COUNT NUM_LIGHTS
#endif
// t0/s0 in source.hlsli are the packed cornea map (normal, height, mask).
Texture2D<float4> iris : register(t1);
SamplerState irisSampler : register(s1);
TextureCube<float4> reflectionMap : register(t2);
SamplerState reflectionSampler : register(s2);
Texture2D<float4> socketAO : register(t3);
SamplerState socketSampler : register(s3);
Texture2D<float4> screenAO : register(t8);
SamplerState screenSampler : register(s8);

float2 CorneaUV(EyeVaryings input, float3 ray)
{
    float3 world = input.world;
#if RAYTRACESPHERE
    float3 delta = c[4].xyz - c[1].xyz;
    float radius = c[6].y;
    float b = dot(delta, ray);
    float discriminant = b * b - (dot(delta, delta) - radius * radius);
    float t = discriminant > 0.0f ? -b - sqrt(max(discriminant, 0.0f)) : 0.0f;
#if SPHERETEXKILLCOMBO
    if (t == 0.0f) discard;
#endif
    world = t == 0.0f ? c[1].xyz + input.normal * radius : c[4].xyz + ray * t;
#endif
    float4 p = float4(world, 1);
    return float2(dot(c[2], p), dot(c[3], p));
}

float4 main(EyeVaryings input) : SV_Target
{
    float3 ray = normalize(input.world - c[4].xyz);
    float2 corneaUV = CorneaUV(input, ray);
    float4 cornea = baseTexture.Sample(baseSampler, corneaUV);
    float2 sphereUV = corneaUV * 0.5f + 0.25f;
    float2 parallax = input.viewTS.xy * cornea.b * c[6].w / (1.0f - input.viewTS.z);
    parallax.x = -parallax.x;
    float noise = iris.Sample(irisSampler, sphereUV + 0.5f * parallax).a * 0.1f;
    float3 corneaTS = normalize(float3((cornea.rg - 0.5f) * c[0].w + noise, 1));
    float3 corneaWS = normalize(corneaTS.x * input.tangent + corneaTS.y * input.binormal + corneaTS.z * input.normal);
    float3 reflected = reflect(ray, corneaWS);

    float2 pupil = sphereUV - parallax - 0.5f;
    pupil *= lerp(1.0f, saturate(length(pupil) / 0.2f), saturate(c[0].x) * 2.5f - 1.25f);
    float3 albedo = iris.Sample(irisSampler, pupil + 0.5f).rgb + noise;

    // Frozen PS deliberately leaves this inverted iris normal unnormalized.
    float3 irisTS = float3(-2.5f * corneaTS.xy, corneaTS.z);
    float3 irisLight = 0;
    float3 highlights = 0;
#if FLASHLIGHT
    // Both iris and specular highlights use the projected light without
    // the diffuse Lambert term. The additive pass keeps half the reflection.
    float3 cookie = FlashDiffuse(input.world, input.normal, input.cookiePosition, c[8].xyz, c[7], false, input.position.xy);
#endif
#if EYE_LIGHT_COUNT > 0
    [unroll] for (int j = 0; j < EYE_LIGHT_COUNT; ++j)
    {
#if FLASHLIGHT
        float3 light = normalize(c[8].xyz - input.world);
        float3 color = cookie;
#else
        // The fourth light is packed into the W components of PS c20..25.
        float3 position = j == 3 ? float3(c[23].w, c[24].w, c[25].w) : c[21 + 2*j].xyz;
        float3 color = j == 3 ? float3(c[20].w, c[21].w, c[22].w) : c[20 + 2*j].rgb;
        float3 light = normalize(position - input.world);
        color *= input.attenuation[j];
#endif
        float3 local = TangentSpace(input, light);
        float3 flattened = normalize(float3(0.5f * local.xy, max(-local.z, 0.5f)));
        float facing = pow(abs(dot(irisTS, flattened)), 6.0f) * 0.5f;
        float cone = 1.0f - saturate((-local.z - 0.25f) / 0.75f);
        cone *= cone;
        cone *= cone;
        irisLight += facing * cornea.a * cone * color;
        highlights += pow(saturate(dot(reflected, light)), 128.0f) * color;
    }
#endif
    irisLight += saturate(dot(irisTS, -input.viewTS)) * c[10].x * cornea.a * 0.5f;
    float3 occlusion = socketAO.Sample(socketSampler, input.socketUV).rgb;
    float3 diffuse = input.diffuse * lerp(c[5].rgb, float3(1, 1, 1), occlusion);
    float3 reflection = c[0].y * reflectionMap.Sample(reflectionSampler, reflected).rgb;
#if FLASHLIGHT
    diffuse *= cookie;
    reflection *= 0.5f;
#endif
    float3 result = albedo * (diffuse + irisLight) + reflection * diffuse + highlights;
    float2 screenUV = (input.position.xy - 0.5f) * c[32].xy + c[32].zw;
    result *= lerp(1.0f, screenAO.Sample(screenSampler, screenUV).r, c[5].w);
    return FinalOutput(result, 1.0f, RadialFog(input.world.xy, c[4].xy, c[12]));
}
#endif
