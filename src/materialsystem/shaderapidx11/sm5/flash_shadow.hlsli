// Frozen 491f7e1 common_flashlight_fxc.h, DoShadowPoisson16Sample.
// Each family binds its own depth / rotation pair and shadow tweaks.
#if FLASHLIGHTSHADOWS
Texture2D<float> flashDepth : register(FLASH_DEPTH);
#if FLASHLIGHTDEPTHFILTERMODE == 0
SamplerComparisonState depthFilter : register(FLASH_DEPTH_SAMPLER);
#else
SamplerState depthFilter : register(FLASH_DEPTH_SAMPLER);
#endif
Texture2D<float4> randomRotation : register(FLASH_NOISE);
SamplerState rotationSampler : register(FLASH_NOISE_SAMPLER);

// Same data as VS b2. Recover original clip XY/W from the pixel center,
// including nonzero viewport origins and the DX9 raster offset.
cbuffer FlashViewport : register(b4) { float4 flashViewport; };

float FilterShadow(float4 projected, float2 pixel, float attenuation)
{
    static const float2 disk[8] = {
        float2(0.3475, 0.0042), float2(0.8806, 0.3430), float2(-0.0041, -0.6197), float2(0.0472, 0.4964),
        float2(-0.3730, 0.0874), float2(-0.9217, -0.3177), float2(-0.6289, 0.7388), float2(0.5744, -0.7741)
    };
#if FLASH_EYE
    float2 screen = 0.5f; // eye_refract_ps2x passes zero clip XY
    float4 tweaks = c[9];
#else
    float2 screen = (pixel - 0.5f - flashViewport.zw) * flashViewport.xy + float2(0, 1);
#if FLASH_WATER
    float4 tweaks = c[21];
#else
    float4 tweaks = c[2];
#endif
#endif
    float2 rotation = randomRotation.Sample(rotationSampler, c[31].xy * screen + tweaks.zw).xy * 2 - 1;
    rotation *= 2 * tweaks.x;
    float3 coord = projected.xyz / projected.w;
    float depth = min(coord.z, 0.99999f);
    float shadow = 0;
    [unroll] for (int i = 0; i < 8; ++i)
    {
        float2 uv = coord.xy + float2(dot(rotation, disk[i]), dot(float2(-rotation.y, rotation.x), disk[i]));
#if FLASHLIGHTDEPTHFILTERMODE == 0
        shadow += flashDepth.SampleCmpLevelZero(depthFilter, uv, depth);
#elif FLASHLIGHTDEPTHFILTERMODE == 1
        shadow += flashDepth.SampleLevel(depthFilter, uv, 0) > depth ? 1 : 0;
#elif FLASHLIGHTDEPTHFILTERMODE == 2
        float4 samples = flashDepth.GatherRed(depthFilter, uv);
        float4 lit = samples > depth;
        shadow += dot(lit, float4(0.25, 0.25, 0.25, 0.25));
#else
#error Unknown PC shadow filter
#endif
    }
    shadow *= 0.125f;
    return saturate(lerp(lerp(shadow, 1, tweaks.y), shadow, attenuation));
}
#endif
