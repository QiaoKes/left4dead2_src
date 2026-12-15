// 491f7e1 Water_vs20, water_ps2x, WaterCheap_vs20, WaterCheap_ps2x.
// The foreground and distance passes share the same flow animation but
// intentionally use different normal amplitudes, UVs and sampler slots.
#define DOPIXELFOG 1
#include "source.hlsli"

struct WaterData
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float3 world : TEXCOORD1;
    float3 eye : TEXCOORD2;
    float4 projected : TEXCOORD3;
#if CHEAP || MULTITEXTURE
    float4 scroll : TEXCOORD4;
#endif
#if FLASHLIGHT
    float4 cookie : TEXCOORD5;
#endif
#if BASETEXTURE || LIGHTMAPWATERFOG
    float4 light : TEXCOORD6;
#endif
#if CHEAP
    float3 axisS : TEXCOORD7;
    float3 axisT : TEXCOORD8;
    float3 normal : TEXCOORD9;
#endif
#ifdef VERTEX_STAGE
    float4 clip0 : SV_ClipDistance0;
    float2 clip1 : SV_ClipDistance1;
#endif
};

#ifdef VERTEX_STAGE
struct WaterVertex
{
    float3 position : POSITION0;
    float4 uv : TEXCOORD0;
#if BASETEXTURE || LIGHTMAPWATERFOG
    float2 light : TEXCOORD1;
#endif
#if BASETEXTURE
    float2 stepUV : TEXCOORD2;
#endif
#if CHEAP
    float3 normal : NORMAL0;
    float3 tangent : TANGENT0;
    float3 bitangent : BINORMAL0;
#endif
};

WaterData main(WaterVertex v)
{
    WaterData o = (WaterData)0;
    float4 p = float4(v.position, 1);
    o.world = ModelToWorld(p);
    o.eye = c[2].xyz - o.world;
    o.projected = Project(p, 4);
    Varyings clipData = (Varyings)0;
    SetPosition(clipData, o.projected, o.world);
    o.position = clipData.position;
    o.clip0 = clipData.clip0;
    o.clip1 = clipData.clip1;
#if CHEAP
    o.uv = v.uv.xy;
    float3x3 model = float3x3(c[58].xyz, c[59].xyz, c[60].xyz);
    o.axisS = mul(model, v.tangent);
    o.axisT = mul(model, v.bitangent);
    o.normal = mul(model, v.normal);
#else
    o.uv = float2(dot(v.uv, c[49]), dot(v.uv, c[50]));
#endif
#if CHEAP || MULTITEXTURE
    o.scroll = float4(float2(v.uv.x + v.uv.y, v.uv.y - v.uv.x) * 0.1f, v.uv.yx * 0.45f) + c[51];
#endif
#if FLASHLIGHT
    o.cookie = Project(float4(o.world, 1), 52);
#endif
#if BASETEXTURE || LIGHTMAPWATERFOG
    o.light.xy = v.light;
#endif
#if BASETEXTURE
    o.light.zw = v.stepUV;
#endif
    return o;
}
#else
#if CHEAP
TextureCube<float4> environment : register(t0);
Texture2D<float4> waterNormal : register(t1);
SamplerState normalSampler : register(s1);
Texture2D<float4> refractedScene : register(t2);
SamplerState refractSampler : register(s2);
Texture2D<float4> flowTexture : register(t3);
SamplerState flowSampler : register(s3);
Texture2D<float4> flowNoise : register(t4);
SamplerState noiseSampler : register(s4);
TextureCube<float4> normalization : register(t6);
SamplerState normalizationSampler : register(s6);
#else
Texture2D<float4> reflection : register(t1);
SamplerState reflectionSampler : register(s1);
Texture2D<float4> waterNormal : register(t2);
SamplerState normalSampler : register(s2);
Texture2D<float4> lightmap : register(t3);
SamplerState lightSampler : register(s3);
Texture2D<float4> flowTexture : register(t4);
SamplerState flowSampler : register(s4);
Texture2D<float4> flowNoise : register(t5);
SamplerState noiseSampler : register(s5);
#if FLASHLIGHT
#define FLASH_WATER 1
#define FLASH_COOKIE t6
#define FLASH_SAMPLER s6
#define FLASH_DEPTH t7
#define FLASH_DEPTH_SAMPLER s7
#define FLASH_NOISE t8
#define FLASH_NOISE_SAMPLER s8
#define FLASHLIGHTDEPTHFILTERMODE 0
#include "flashlight.hlsli"
#endif
#endif

float4 main(WaterData input) : SV_Target0
{
    float4 normal;
#if FLOWMAP
    float2 worldUV = input.world.xy * float2(1, -1);
    float noise = flowNoise.Sample(noiseSampler, worldUV * c[14].z).g;
    float3 flow = flowTexture.Sample(flowSampler, input.uv * c[13].x).rgb;
#if FLOW_DEBUG == 1
    return float4(flow, 1);
#elif FLOW_DEBUG == 2
    return float4(noise.xxx, 1);
#endif
    float2 velocity = flow.rg * 2 - 1;
#if CHEAP
    float time = c[10].x;
    float bias = 0.05f;
#else
    float time = c[8].x;
    float bias = 0.1f;
#endif
    float phase = (time * c[13].w + noise) / (2 * c[14].x);
    float2 offset = velocity * c[14].y;
    float2 uv = worldUV * c[13].y;
    float2 uv1 = uv + floor(phase) * 0.311f + frac(phase) * offset;
    float2 uv2 = uv + floor(phase + 0.5f) * 0.311f + 0.5f + frac(phase + 0.5f) * offset;
    float2 sample1 = waterNormal.Sample(normalSampler, uv1).xy;
    float2 sample2 = waterNormal.Sample(normalSampler, uv2).xy;
    normal.xy = (2 * lerp(sample1, sample2, abs(2 * frac(phase) - 1)) - 1) *
                ((dot(velocity, velocity) + bias) * c[13].z);
    normal.zw = float2(sqrt(saturate(1 - dot(normal.xy, normal.xy))), 1);
#elif MULTITEXTURE
    float3 sum = waterNormal.Sample(normalSampler, input.uv).rgb +
                 waterNormal.Sample(normalSampler, input.scroll.xy).rgb +
                 waterNormal.Sample(normalSampler, input.scroll.zw).rgb;
    normal = float4(0.66f * sum - 1, 1);
#else
    normal = waterNormal.Sample(normalSampler, input.uv);
    normal.xyz = normal.xyz * 2 - 1;
#endif
    float2 ndc = input.projected.xy / input.projected.w;
    float2 refractUV = ndc * float2(0.5f, -0.5f) + 0.5f;
    float fog = RadialFog(input.world.xy, c[11].xy, c[12]);
#if CHEAP
    float3 n = normal.x * input.axisS + normal.y * input.axisT + normal.z * input.normal;
#if BLEND
    float3 eye = normalize(input.eye);
#else
    float3 eye = normalization.Sample(normalizationSampler, input.eye).xyz * 2 - 1;
#endif
    float3 ray = 2 * n * dot(n, eye) - dot(n, n) * eye;
    float3 rgb = environment.Sample(baseSampler, ray).rgb * c[30].z * c[2].rgb;
#if FRESNEL
    float f = 1 - max(0, dot(eye, n));
    float fresnel = f*f*f*f*f;
#else
    float fresnel = c[2].a;
#endif
#if BLEND
    float alpha = saturate(fresnel + saturate(length(input.eye) * c[1].z - c[1].w));
#if REFRACTALPHA
    alpha *= saturate((refractedScene.Sample(refractSampler, refractUV).a - 0.05f) * 20);
#endif
#else
    float alpha = 1;
    float3 fogColor = c[0].rgb;
#if HDRTYPE && HDRENABLED
    fogColor = pow(abs(fogColor), 2.2f);
#endif
    rgb = lerp(fogColor, rgb, fresnel);
#endif
    return FinalOutput(rgb, alpha, fog);
#else
    float depth = 1;
#if ABOVEWATER && REFRACT
    float4 original = baseTexture.Sample(baseSampler, c[24].zw + refractUV * c[24].xy);
    depth = original.a;
#endif
    float2 warp = normal.a * float2(dot(c[22].xyz, normal.xyz), dot(c[23].xyz, normal.xyz));
#if !BASETEXTURE
    warp *= depth;
#endif
    float3 waterFog = c[6].rgb;
#if LIGHTMAPWATERFOG
    waterFog *= lightmap.Sample(lightSampler, input.light.xy).rgb * c[30].y * c[30].x;
#endif
#if REFRACT
    float2 warped = refractUV + warp * c[5].wz;
    float4 transmitted = baseTexture.Sample(baseSampler, c[24].zw + warped * c[24].xy);
#if ABOVEWATER
    if (transmitted.a < 0.05f) transmitted = original;
    depth = transmitted.a;
    float edge = saturate(3.5f * depth);
    transmitted.rgb *= lerp(1, c[1].rgb, edge);
    transmitted.rgb = lerp(transmitted.rgb, waterFog, depth);
#else
    transmitted.rgb = lerp(transmitted.rgb, waterFog, saturate((input.projected.z - c[7].x) / c[7].y));
#endif
#endif
    float3 rgb = 0;
#if REFRACT
    rgb = transmitted.rgb;
#endif
#if REFLECT
    float3 reflected = reflection.Sample(reflectionSampler, ndc * 0.5f + 0.5f + warp * c[5].xy).rgb * c[4].rgb;
#if ABOVEWATER
    reflected *= saturate(2 * depth);
#endif
    float f = 1 - saturate(dot(normalize(input.eye), normal.xyz));
    float fresnel = f*f*f*f;
#if REFRACT
#if !BASETEXTURE
    fresnel *= saturate((depth - 0.05f) * 20);
#endif
    rgb += reflected * fresnel;
#elif BASETEXTURE
    float4 base = flowTexture.Sample(flowSampler, input.uv);
    float3 weights = saturate(float3(dot(normal.xyz, float3(0.8164966, 0, 0.5773503)),
                                     dot(normal.xyz, float3(-0.4082483, 0.7071068, 0.5773503)),
                                     dot(normal.xyz, float3(-0.4082483, -0.7071068, 0.5773503))));
    weights *= weights;
    float3 lit = 0;
    [unroll] for (int i = 0; i < 3; ++i)
        lit += weights[i] * lightmap.Sample(lightSampler, input.light.xy + (i + 1) * input.light.zw).rgb;
    rgb = base.rgb * lit * c[30].y / (weights.x + weights.y + weights.z) + reflected * fresnel * base.a;
#else
    rgb = lerp(waterFog, reflected, fresnel);
#endif
#endif
#if FLASHLIGHT
    float3 flash = FlashDiffuse(input.world, normal.xyz, input.cookie, c[16].xyz, c[15], true, input.position.xy);
#if ABOVEWATER && REFRACT
    flash *= edge;
#endif
    rgb += c[10].rgb * c[6].rgb * flash * c[30].x;
#endif
    TestAlpha(1);
    return float4(lerp(rgb, c[29].rgb, fog * fog), 1);
#endif
}
#endif
