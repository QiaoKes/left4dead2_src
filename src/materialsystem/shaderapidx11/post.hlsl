// All sampling and compositing is linear. Do not gamma-correct the output:
// the flip-chain's sRGB view performs that conversion, including for PostCopyPS.
#include "effect_filters.hlsli"
Texture2D<float4> source : register(t0);
Texture2D<float> exposure : register(t1);
Texture2D<float4> bloom : register(t2);
Texture2D<float4> vomitMap : register(t5);
Texture2D<float4> grainMap : register(t6);
Texture2D<float4> vignetteMap : register(t7);
SamplerState grainSampler : register(s6);
Texture3D<float4> correction0 : register(t8);
Texture3D<float4> correction1 : register(t9);
Texture3D<float4> correction2 : register(t10);
Texture3D<float4> correction3 : register(t11);
SamplerState linearClamp : register(s0);

cbuffer PostSettings : register(b0)
{
    float2 blurStep;
    float deltaTime;
    float bloomScale;
    float exposureScale;
    float desaturation, fadeModulate, fadeBlack;
    float4 lookupWeights, fadeColor;
    float4 contrast;
    float blurredVignette, topVignette, grain, noiseTime;
    float4 motion, motionViewport;
    float motionLimit, motionSamples;
    uint filteredEffects;
    float4 vomitColor1, vomitColor2;
};

struct PostVertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

PostVertex PostVS(uint id : SV_VertexID)
{
    PostVertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

float4 PostCopyPS(PostVertex v) : SV_Target
{
    return source.Load(int3(v.position.xy, 0));
}

static const float3 luminanceWeights = float3(0.2126, 0.7152, 0.0722);

// Four bilinear samples per destination pixel. Quarter-resolution bloom uses
// the same footprint as a 4x4 box. Metering samples the entire picture.
float3 Downsample(float2 uv, float2 offset)
{
    return 0.25 * (source.SampleLevel(linearClamp, uv + offset, 0).rgb
                 + source.SampleLevel(linearClamp, uv - offset, 0).rgb
                 + source.SampleLevel(linearClamp, uv + float2(-offset.x, offset.y), 0).rgb
                 + source.SampleLevel(linearClamp, uv + float2(offset.x, -offset.y), 0).rgb);
}

// One histogram bucket is scheduled by the client each frame. The query
// counts survivors of this test without writing the scene or depth.
void PostLuminancePS(PostVertex v)
{
    clip(float2(deltaTime, bloomScale) - abs(v.uv * 2.0 - 1.0));
    float3 color = saturate(source.Load(int3(v.position.xy, 0)).rgb * exposureScale);
    float lum = dot(color, float3(0.2125, 0.7154, 0.0721));
    clip(float2(lum - blurStep.x, blurStep.y - lum));
}

float PostReducePS(PostVertex v) : SV_Target
{
    float2 offset = 0.25 * float2(ddx(v.uv.x), ddy(v.uv.y));
    [branch] if (filteredEffects)
    {
        float2 other = float2(-offset.x, offset.y);
        return 0.25 * (MeterLog(source.SampleLevel(linearClamp, v.uv + offset, 0).rgb)
                     + MeterLog(source.SampleLevel(linearClamp, v.uv - offset, 0).rgb)
                     + MeterLog(source.SampleLevel(linearClamp, v.uv + other, 0).rgb)
                     + MeterLog(source.SampleLevel(linearClamp, v.uv - other, 0).rgb));
    }
    float3 rgb = Downsample(v.uv, offset);
    // Mip filtering averages the logarithms, giving the geometric mean.
    return log2(clamp(dot(rgb, luminanceWeights), 0.001, 65504.0));
}

float PostExposurePS() : SV_Target
{
    uint w, h, levels;
    source.GetDimensions(0, w, h, levels);
    float average = exp2(source.Load(int3(0, 0, levels - 1)).r);
    float target = clamp(0.18 / average, 0.5, 2.0);
    float previous = exposure.Load(int3(0, 0, 0));
    float rate = target < previous ? 3.0 : 1.5;
    return lerp(previous, target, 1.0 - exp(-deltaTime * rate));
}

float3 ToDisplay(float3 rgb)
{
    rgb = saturate(rgb);
    return rgb <= 0.0031308 ? rgb * 12.92 : 1.055 * pow(rgb, 1.0 / 2.4) - 0.055;
}

float4 PostBloomPS(PostVertex v) : SV_Target
{
    float3 rgb = Downsample(v.uv, 0.25 * float2(ddx(v.uv.x), ddy(v.uv.y)));
    rgb *= exposure.Load(int3(0, 0, 0)) * exposureScale;
    float luminance = dot(rgb, luminanceWeights);
    // TERROR needs the blurred display luminance even when bloom is disabled.
    float3 contribution = rgb * saturate(1.0 - 0.8 / max(luminance, 0.001));
    [branch] if (filteredEffects && bloomScale > 0)
    {
        // Filter radiance before averaging the four quadrants. A small
        // emitter must not disappear when its 4x4 neighbourhood is dark.
        float2 offset = 0.25 * float2(ddx(v.uv.x), ddy(v.uv.y));
        float2 other = float2(-offset.x, offset.y);
        float gain = exposure.Load(int3(0, 0, 0)) * exposureScale;
        contribution = 0.25 * (BloomContribution(max(source.SampleLevel(linearClamp, v.uv + offset, 0).rgb, 0) * gain)
                            + BloomContribution(max(source.SampleLevel(linearClamp, v.uv - offset, 0).rgb, 0) * gain)
                            + BloomContribution(max(source.SampleLevel(linearClamp, v.uv + other, 0).rgb, 0) * gain)
                            + BloomContribution(max(source.SampleLevel(linearClamp, v.uv - other, 0).rgb, 0) * gain));
    }
    return float4(filteredEffects ? min(contribution, 65504.0) : contribution, dot(ToDisplay(rgb), float3(0.299, 0.587, 0.114)));
}

float4 PostBlurPS(PostVertex v) : SV_Target
{
    // Nine-tap separable Gaussian, pairing neighboring taps with linear filtering.
    float4 color = source.SampleLevel(linearClamp, v.uv, 0) * 0.22702703;
    color += 0.31621622 * (source.SampleLevel(linearClamp, v.uv + blurStep * 1.38461538, 0)
                         + source.SampleLevel(linearClamp, v.uv - blurStep * 1.38461538, 0));
    color += 0.07027027 * (source.SampleLevel(linearClamp, v.uv + blurStep * 3.23076923, 0)
                         + source.SampleLevel(linearClamp, v.uv - blurStep * 3.23076923, 0));
    return color;
}

float3 MotionColor(float2 uv, float3 color)
{
    if (motionSamples < 1)
        return color;
    float2 radial = uv * 2 - 1;
    float2 offset = motion.xy * float2(1, -1) - radial * dot(radial, radial) * abs(motion.z)
                  + float2(radial.y, -radial.x) * motion.w;
    offset *= min(1.0, motionLimit / max(length(offset), 1e-7));
    float2 low = motionViewport.xy, high = motionViewport.wz;
    if (filteredEffects && (any(low > 0) || any(high < 1)))
    {
        // Source supplies normalized texel indices (extent - 1). A bilinear
        // read must stay within the centers of the player's outermost texels.
        uint w, h;
        source.GetDimensions(w,h);
        float2 extent = float2(w,h);
        low = (saturate(low) * (extent - 1) + 0.5) / extent;
        high = (saturate(high) * (extent - 1) + 0.5) / extent;
    }
    if (any(uv < low) || any(uv > high)) return color;
    offset = (clamp(uv + offset, low, high) - uv) / motionSamples;
    [loop] for (int i = 1; i <= (int)motionSamples; ++i)
        color += source.SampleLevel(linearClamp, uv + offset * i, 0).rgb;
    return color / (motionSamples + 1);
}

float4 PostCompositePS(PostVertex v) : SV_Target
{
    float2 uv = v.uv;
    float vomit = 0;
    if (vomitColor2.a > 0)
    {
        float3 mask = vomitMap.SampleLevel(linearClamp, uv, 0).rgb;
        vomit = saturate(mask.b);
        if (vomit > 0)
            uv = saturate(uv + (mask.rg - 0.5) * vomitColor1.a);
    }
    float4 scene = vomit > 0 ? source.SampleLevel(linearClamp, uv, 0) : source.Load(int3(v.position.xy, 0));
    float3 rgb = max(MotionColor(uv, scene.rgb), 0) * (exposure.Load(int3(0, 0, 0)) * exposureScale);
    if (bloomScale > 0)
        rgb += bloom.SampleLevel(linearClamp, v.uv, 0).rgb * bloomScale;

    // Unit slope through the midtones. Compress only the high end using the
    // same factor in every channel to keep the hue of bright lights.
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    float excess = max(peak - 0.65, 0);
    float compressed = 0.65 + excess / (1.0 + excess / 0.35);
    rgb *= min(1.0, compressed / max(peak, 0.0001));
    // Source correction volumes store display-encoded values. Decode once
    // after grading so the sRGB output view performs the only final encode.
    bool localContrast = any(contrast.xy != 0) || blurredVignette != 0;
    if (any(lookupWeights > 0) || fadeColor.a > 0 || desaturation > 0 || fadeBlack > 0 ||
        localContrast || topVignette != 0 || grain > 0 || vomit > 0)
    {
        rgb = ToDisplay(rgb);
        if (vomit > 0)
        {
            float3 tint = lerp(vomitColor1.rgb, vomitColor2.rgb, vomit);
            rgb *= lerp(1.0.xxx, tint, vomit);
            rgb = lerp(rgb, tint * bloom.SampleLevel(linearClamp, v.uv, 0).a, vomit);
        }
        if (localContrast)
        {
            float blurred = bloom.SampleLevel(linearClamp, v.uv, 0).a;
            float radius = length(v.uv * 2 - 1);
            float edge = smoothstep(contrast.z, max(contrast.z + 1e-5, contrast.w), radius);
            float strength = lerp(contrast.x, contrast.y, edge);
            float delta = dot(rgb, float3(0.299, 0.587, 0.114)) - blurred;
            rgb += max(strength * delta, strength >= 0 ? 0.0 : -1.0);
            rgb = lerp(rgb, blurred.xxx, edge * blurredVignette);
        }
        rgb = lerp(rgb, lerp(fadeColor.rgb, rgb * fadeColor.rgb, fadeModulate), saturate(fadeColor.a));
        float3 coord = saturate(rgb) * (31.0 / 32.0) + 0.5 / 32.0;
        if (desaturation > 0)
            rgb = lerp(rgb, dot(rgb, float3(0.3, 0.59, 0.11)).xxx, saturate(desaturation));
        else
        {
            rgb *= saturate(1.0 - dot(lookupWeights, 1.0.xxxx));
            if (lookupWeights.x > 0) rgb += correction0.SampleLevel(linearClamp, coord, 0).rgb * lookupWeights.x;
            if (lookupWeights.y > 0) rgb += correction1.SampleLevel(linearClamp, coord, 0).rgb * lookupWeights.y;
            if (lookupWeights.z > 0) rgb += correction2.SampleLevel(linearClamp, coord, 0).rgb * lookupWeights.z;
            if (lookupWeights.w > 0) rgb += correction3.SampleLevel(linearClamp, coord, 0).rgb * lookupWeights.w;
        }
        if (topVignette != 0)
        {
            float mask = vignetteMap.SampleLevel(linearClamp, v.uv * (31.0 / 32.0) + 0.5 / 32.0, 0).r;
            rgb *= lerp(1, saturate(mask * 0.55 + 0.46), topVignette);
        }
        if (grain > 0)
        {
            float2 coordNoise = float2(grainMap.SampleLevel(grainSampler, v.uv * 10 + noiseTime, 0).g,
                                      grainMap.SampleLevel(grainSampler, v.uv.yx * 20 - noiseTime, 0).g);
            float noise = grainMap.SampleLevel(grainSampler, coordNoise, 0).g;
            float dark = 1 - saturate(dot(rgb, luminanceWeights));
            rgb += (noise * 0.3 - 0.15) * grain * (0.2 + 0.8 * pow(dark, 12));
        }
        rgb *= 1.0 - saturate(fadeBlack);
        rgb = rgb <= 0.04045 ? rgb / 12.92 : pow(saturate((rgb + 0.055) / 1.055), 2.4);
    }
    return float4(rgb, scene.a);
}
