// 491f7e1 common_flashlight_fxc.h, PC additive light without a depth texture.
// The caller selects cookie bindings and the light's constant registers.
#if FLASHLIGHTSHADOWS
#error Depth-filtered flashlight variants require the matching PC shadow filter
#endif
Texture2D<float4> flashCookie : register(FLASH_COOKIE);
SamplerState flashSampler : register(FLASH_SAMPLER);

float4 FlashProject(float3 world, int first)
{
    float4 p = float4(world, 1);
    return float4(dot(p, c[first]), dot(p, c[first+1]), dot(p, c[first+2]), dot(p, c[first+3]));
}

float3 FlashDiffuse(float3 world, float3 normal, float4 projected, float3 origin, float4 attenuation, bool hasNormal)
{
    float3 spot = flashCookie.Sample(flashSampler, projected.xy / projected.w).rgb;
    spot *= projected.w > 0 ? c[28].rgb : 0.0f;
    float3 delta = origin - world;
    float d2 = dot(delta, delta);
    float d = sqrt(d2);
    float fade = saturate((attenuation.w - d) / (0.4f * attenuation.w));
    float scale = saturate(dot(attenuation.xyz, float3(1, 1.0f / d, 1.0f / d2)));
    float lambert = hasNormal ? saturate(dot(normalize(delta), normal) + c[28].w) : 1.0f;
    return spot * scale * lambert * fade;
}

float FlashSpecular(float3 world, float3 normal, float3 eye, float3 origin, float exponent)
{
    float3 reflected = reflect(-eye, normal);
    return pow(saturate(dot(reflected, normalize(origin - world))), exponent);
}
