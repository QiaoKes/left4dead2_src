// PC lighting from 491f7e1 common_vs_fxc.h, common_vertexlitgeneric_dx9.h
// and common_shinyblood_fxc.h. The last light occupies six spare W channels.
#ifdef VERTEX_STAGE
#include "vertex_lighting.hlsli"
float4 ModelAttenuation(float3 world)
{
    float4 attenuation = 0;
    [unroll] for (int j = 0; j < 4; ++j)
    {
#if SOURCE_VS30 || USE_STATIC_CONTROL_FLOW
        if (packedB[0][j] != 0)
#else
        if (j < NUM_LIGHTS)
#endif
            attenuation[j] = VertexAttenuation(j, world);
    }
    return attenuation;
}
#else
#if FLASHLIGHT
#if MODEL_INFECTED
#define FLASH_DEPTH t1
#define FLASH_DEPTH_SAMPLER s1
#define FLASH_NOISE t2
#define FLASH_NOISE_SAMPLER s2
#define FLASH_COOKIE t3
#define FLASH_SAMPLER s3
#else
#define FLASH_DEPTH t4
#define FLASH_DEPTH_SAMPLER s4
#define FLASH_NOISE t5
#define FLASH_NOISE_SAMPLER s5
#define FLASH_COOKIE t6
#define FLASH_SAMPLER s6
#endif
#include "flashlight.hlsli"
#endif
#if LIGHTWARPTEXTURE
Texture2D<float4> diffuseWarp : register(t2);
SamplerState diffuseWarpSampler : register(s2);
#endif

float ModelFresnel(float3 n, float3 eye, float mask)
{
    float f = 1.0f - saturate(dot(n, eye));
    f *= f;
    return f > 0.5f ? lerp(c[19].y, c[19].z, 2.0f * f - 1.0f)
                    : lerp(c[19].x * mask, c[19].y, 2.0f * f);
}

void ModelLights(Varyings input, float3 n, float3 eye, float exponent,
                 out float3 diffuse, out float3 specular)
{
    specular = 0;
#if FLASHLIGHT
    // 491f7e1 common_flashlight_fxc.h DoSpecularFlashlight, PC additive
    // pass. Diffuse warp is disabled in the original flashlight path.
    float3 world = input.worldAndFog.xyz;
    diffuse = FlashDiffuse(world, n, FlashProject(world, 15), c[14].xyz, c[13], true, input.position.xy);
    specular = diffuse * FlashSpecular(world, n, eye, c[14].xyz, exponent);
#elif MODEL_INFECTED
    diffuse = input.color.rgb;
#else
    float3 squared = n * n;
    diffuse = squared.x * c[n.x < 0 ? 5 : 4].rgb +
              squared.y * c[n.y < 0 ? 7 : 6].rgb +
              squared.z * c[n.z < 0 ? 9 : 8].rgb;
#endif
#if MODEL_PHONG && defined(OFFLINE_COMBOS)
#define PHONG_DYNAMIC_LIGHTS 1
#else
#define PHONG_DYNAMIC_LIGHTS 0
#endif
#if PHONG_DYNAMIC_LIGHTS
#if !FLASHLIGHT
#define PHONG_LIGHT_LOOP 1
#endif
#elif NUM_LIGHTS > 0
#define PHONG_LIGHT_LOOP 1
#endif
#if PHONG_LIGHT_LOOP
    float3 reflected = reflect(-eye, n);
#if PHONG_DYNAMIC_LIGHTS
    [unroll] for (int j = 0; j < 4; ++j)
    {
        if (uint(j) >= PHONG_LIGHT_COUNT) break;
#else
    [unroll] for (int j = 0; j < NUM_LIGHTS; ++j)
    {
#endif
        float3 position = j == 3 ? float3(c[23].w, c[24].w, c[25].w) : c[21 + 2*j].xyz;
        float3 color = j == 3 ? float3(c[20].w, c[21].w, c[22].w) : c[20 + 2*j].rgb;
        float3 direction = normalize(position - input.worldAndFog.xyz);
        float ndotl = dot(n, direction);
        color *= input.attenuation[j];
        specular += pow(saturate(dot(reflected, direction)), exponent) * saturate(ndotl) * color;
#if !MODEL_INFECTED
#if PHONG_DYNAMIC_LIGHTS
        float term = pow(saturate(ndotl), c[27].z);
        if (HALFLAMBERT != 0)
        {
            term = saturate(ndotl * 0.5f + 0.5f);
#if !LIGHTWARPTEXTURE
            term *= term;
#endif
        }
#elif HALFLAMBERT
        float term = saturate(ndotl * 0.5f + 0.5f);
#if !LIGHTWARPTEXTURE
        term *= term;
#endif
#else
        float term = pow(saturate(ndotl), c[27].z);
#endif
#if LIGHTWARPTEXTURE
        diffuse += 2.0f * diffuseWarp.Sample(diffuseWarpSampler, float2(term, 0.5f)).rgb * color;
#else
        diffuse += term * color;
#endif
#endif
    }
#endif
}

float2 ModelScreenUV(float2 position)
{
    // Source ComputeScreenPos receives integer VPOS, SV_Position has +0.5.
    return (position - 0.5f) * c[32].xy + c[32].zw;
}
#endif
