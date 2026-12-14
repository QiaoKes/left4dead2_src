#include "fog.hlsli"
#include "effect_filters.hlsli"
cbuffer DrawConstants : register(b0)
{
    row_major float4x4 modelViewProjection;
    float4 linearTint;
    float alphaReference;
    uint effect;
    float refractAmount;
    float featherDistance;
    float4 baseU, baseV;
    float4 secondaryU, secondaryV;
    float4 reflection;
    float2 projectionZ;
    uint linearNormal;
    uint inverseFade;
    float4 waterFog;
    float waterFogStart, reflectBlend;
    uint noFresnel, secondaryKind;
    float waterLightScale;
    float4 flow, flowScroll;
    float addBaseTexture2, addSelf, particleFog;
    uint blendFrames;
    uint particleFlags, filterEdges, linearFlow, linearNoise;
    row_major float4x4 decalModel;
};

Texture2D baseTexture : register(t0);
SamplerState baseSampler : register(s0);
Texture2D secondaryTexture : register(t1);
SamplerState secondarySampler : register(s1);
Texture2D sceneColor : register(t2);
SamplerState sceneSampler : register(s2);
Texture2D<float> sceneDepth : register(t3);
Texture2D flowMap : register(t6);
SamplerState flowSampler : register(s6);
Texture2D flowNoise : register(t7);
SamplerState noiseSampler : register(s7);
Texture2D waterLightmap : register(t5);
SamplerState waterLightSampler : register(s5);
TextureCube waterCube : register(t4);
SamplerState waterCubeSampler : register(s4);

struct Interpolants
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 uv2 : TEXCOORD1;
    float3 worldPosition : TEXCOORD2;
    float4 particle : TEXCOORD3; // emissive UV, both animation frame fractions
    float4 sequence : TEXCOORD4; // second sequence, current and next UVs
    float4 color : COLOR0;
};

Interpolants UnlitVS(float3 position : POSITION, float4 uv : TEXCOORD0, float4 color : COLOR0,
                     float4 particle : TEXCOORD1, float4 sequence : TEXCOORD2)
{
    Interpolants output;
    output.position = mul(float4(position, 1.0), modelViewProjection);
    output.worldPosition = effect == 11 ? mul(float4(position, 1), decalModel).xyz : position;
    output.particle = particle;
    output.sequence = sequence;
    float4 coord = float4(uv.xy, 0, 1);
    output.uv = float2(dot(baseU, coord), dot(baseV, coord));
    output.uv2 = (effect == 6 || effect == 2) ? uv.zw : float2(dot(secondaryU, coord), dot(secondaryV, coord));
    // VGUI supplies display-encoded Color4ub values. Decode before
    // interpolation and leave glyph coverage and vertex alpha linear.
    float3 rgb = color.rgb <= 0.04045 ? color.rgb / 12.92 : pow(saturate((color.rgb + 0.055) / 1.055), 2.4);
    output.color = float4(effect == 9 ? color.rgb : rgb, color.a) * linearTint;
    if (effect == 2)
    {
        // SpriteCard uses GammaToLinear(tint), not the VGUI sRGB curve.
        output.color.rgb = pow(saturate(color.rgb), 2.2) * linearTint.rgb;
        // DX9 applies unsquared radial fog to coverage, never to emitted RGB.
        float radial = distance(position.xy, sceneEye.xy);
        float fog = min(fogColorDensity.a, saturate((radial - fogRange.x) * fogRange.y));
        output.color.a *= 1 - fog * particleFog;
    }
    return output;
}

float4 UnlitPS(Interpolants input) : SV_Target
{
    // The SRV and RTV handle the sRGB transfer. Keep alpha unpremultiplied.
    return baseTexture.Sample(baseSampler, input.uv) * input.color;
}

float4 UnlitAlphaTestPS(Interpolants input) : SV_Target
{
    float4 color = UnlitPS(input);
    clip(color.a - alphaReference);
    return color;
}

// The current material loader uses sRGB views for all 8-bit RGBA textures.
// Restore raw normal/decal channels before interpreting the packed values.
float3 RawChannels(float3 rgb)
{
    return rgb <= 0.0031308 ? rgb * 12.92 : 1.055 * pow(saturate(rgb), 1.0 / 2.4) - 0.055;
}

float EyeDistance(float depth)
{
    return abs(projectionZ.y) / max(abs(depth + projectionZ.x), 1e-7);
}

float3 SkyTexel(int2 coord, int2 last)
{
    float4 packed = baseTexture.Load(int3(clamp(coord, int2(0, 0), last), 0));
    return RawChannels(packed.rgb) * packed.a;
}

float4 ParticleMaxLuminance(float4 a, float4 b, float fraction)
{
    float3 weights = float3(0.3, 0.59, 0.11);
    return dot(a.rgb, weights) * (1 - fraction) > dot(b.rgb, weights) * fraction ? a : b;
}

float4 EffectPS(Interpolants input) : SV_Target
{
    if (effect == 10) // dev/black_cheap seals the underwater fog far plane.
        return float4(SceneFog(0.0.xxx, input.worldPosition), 1);
    if (effect == 7) // Sky RGBScale must be decoded before bilinear filtering.
    {
        uint width, height;
        baseTexture.GetDimensions(width, height);
        int2 last = int2(width, height) - 1;
        float2 pixel = input.uv * float2(width, height) - 0.5;
        int2 p = int2(floor(pixel));
        float2 f = frac(pixel);
        float3 top = lerp(SkyTexel(p, last), SkyTexel(p + int2(1, 0), last), f.x);
        float3 bottom = lerp(SkyTexel(p + int2(0, 1), last), SkyTexel(p + int2(1, 1), last), f.x);
        return float4(lerp(top, bottom, f.y) * linearTint.rgb, 1);
    }
    float4 texel = baseTexture.Sample(baseSampler, input.uv);
    if (effect == 8)
        return float4(texel.rgb * linearTint.rgb, 1);
    float4 result = texel * input.color;
    if (effect == 1) // UnlitTwoTexture
        result *= secondaryTexture.Sample(secondarySampler, input.uv2);
    else if (effect == 2) // SpriteCard
    {
        if (blendFrames || (particleFlags & 2))
        {
            float4 next = baseTexture.Sample(baseSampler, input.uv2);
            texel = (particleFlags & 2) ? ParticleMaxLuminance(texel, next, input.particle.z)
                                        : lerp(texel, next, input.particle.z);
        }
        if (particleFlags & 1)
        {
            float4 a = baseTexture.Sample(baseSampler, input.sequence.xy);
            float4 b = baseTexture.Sample(baseSampler, input.sequence.zw);
            // DX9 selects max luminance with the first sequence's fraction,
            // but interpolates the second sequence with its own fraction.
            float4 other = (particleFlags & 4) ? ParticleMaxLuminance(a, b, input.particle.z)
                                               : lerp(a, b, input.particle.w);
            uint mode = (particleFlags >> 3) & 3;
            if (mode == 0) texel = 0.5 * (texel + other);
            else if (mode == 1) texel.rgb = other.rgb;
            else if (mode == 2) texel.rgb = lerp(texel.rgb, other.rgb, other.a);
        }
        if (secondaryKind == 1)
            texel.rgb = secondaryTexture.Sample(secondarySampler, texel.rg).rgb;
        float coverage = input.color.a;
        if (featherDistance > 0)
        {
            float depth = sceneDepth.Load(int3(input.position.xy, 0));
            float fade = saturate((EyeDistance(depth) - EyeDistance(input.position.z)) / featherDistance);
            coverage *= ParticleIntersection(fade, filterEdges != 0, inverseFade != 0);
        }
        result = float4(texel.rgb * input.color.rgb, texel.a * coverage);
        if (addBaseTexture2 != 0)
        {
            // Ramped cards supply their own base intensity instead of premultiplying.
            if (secondaryKind != 1) result.rgb *= result.a;
            float3 emission = baseTexture.Sample(baseSampler, input.particle.xy).rgb;
            result.rgb += emission * input.color.rgb * (addBaseTexture2 * coverage);
        }
        else if (addSelf != 0)
            result.rgb *= result.a * (1 + addSelf);
        else if (result.a <= 0)
            discard;
        // SpriteCard overrides the generic material alpha test. The emissive
        // layer can contribute even when the smoke layer has zero opacity.
        return result;
    }
    else if (effect == 3 || effect == 11) // Spritecard MOD2X or DecalModulate
    {
        clip(texel.a - 0.001);
        float opacity = input.color.a;
        if (effect == 11)
        {
            float radial = distance(input.worldPosition.xy, sceneEye.xy);
            float fog = min(fogColorDensity.a, saturate((radial - fogRange.x) * fogRange.y));
            if (fogRange.w > 0)
                fog = 1 - SceneTransmission(input.worldPosition);
            opacity *= DecalVisibility(fog);
        }
        return float4(lerp(0.5.xxx, RawChannels(texel.rgb), opacity), 1);
    }
    else if (effect == 4) // Projected non-deferred shadow. MOD2X supplies the factor 2.
    {
        float coverage = saturate(texel.a - input.color.a);
        return float4(0.5 * lerp(1.0.xxx, saturate(linearTint.rgb), coverage), 1);
    }
    else if (effect == 5 || effect == 6) // Refract and Water
    {
        uint w, h;
        sceneColor.GetDimensions(w, h);
        float2 screenUV = input.position.xy / float2(w, h);
        float2 normal = 2 * (linearNormal ? texel.rg : RawChannels(texel.rgb).rg) - 1;
        // Two half-cycle-offset samples keep the current continuous at each wrap.
        if (effect == 6 && flowScroll.x > 0)
        {
            float2 world = input.worldPosition.xy * float2(1, -1);
            float3 flowData = flowMap.Sample(flowSampler, input.uv * flow.x).rgb;
            float2 direction = 2 * (linearFlow ? flowData.rg : RawChannels(flowData).rg) - 1;
            float noise = 0;
            if (flowScroll.w)
            {
                float3 noiseData = flowNoise.Sample(noiseSampler, world * flowScroll.z).rgb;
                noise = linearNoise ? noiseData.g : RawChannels(noiseData).g;
            }
            float2 phase = (flow.w + noise) / (2 * flowScroll.x) + float2(0, 0.5);
            float2 shifts = floor(phase) * 0.311 + float2(0, 0.5);
            float2 offset = frac(phase) * flowScroll.y;
            float2 coord = world * flow.y;
            float3 a = baseTexture.Sample(baseSampler, coord + shifts.x + offset.x * direction).rgb;
            float3 b = baseTexture.Sample(baseSampler, coord + shifts.y + offset.y * direction).rgb;
            float2 n = lerp(linearNormal ? a.xy : RawChannels(a).xy, linearNormal ? b.xy : RawChannels(b).xy,
                            abs(2 * frac(phase.x) - 1));
            normal = (2 * n - 1) * ((dot(direction, direction) + 0.1) * flow.z);
            texel.a = 1;
        }
        float2 distortion = normal * texel.a;
        bool shoreline = effect == 6 && waterFog.a > 0 && projectionZ.y != 0;
        if (effect == 6)
        {
            distortion = float2(dot(secondaryU.xy, distortion), dot(secondaryV.xy, distortion));
            if (shoreline)
            {
                float distance = EyeDistance(sceneDepth.Load(int3(input.position.xy, 0))) - EyeDistance(input.position.z);
                distortion *= saturate((distance - waterFogStart) * waterFog.a);
            }
        }
        float2 uv = saturate(screenUV + distortion * refractAmount);
        if (filterEdges) uv = ScreenDistortion(screenUV, distortion * refractAmount, float2(w,h));
        float thickness = 0;
        float3 background;
        [branch] if (filterEdges && projectionZ.y != 0)
        {
            float2 samplePos = uv * float2(w, h) - 0.5;
            int2 corner = int2(floor(samplePos));
            int2 last = int2(w,h) - 1;
            float surface = EyeDistance(input.position.z);
            int2 taps[4];
            float4 gaps;
            [unroll] for (int i = 0; i < 4; ++i)
            {
                taps[i] = clamp(corner + int2(i & 1, i >> 1), 0, last);
                gaps[i] = EyeDistance(sceneDepth.Load(int3(taps[i], 0))) - surface;
            }
            float minGap = shoreline ? max(0, waterFogStart + 0.05 / max(waterFog.a, 1e-8)) : 0;
            float4 weights = RefractionWeights(frac(samplePos), gaps, minGap);
            float original = saturate(1 - dot(weights, 1.0.xxxx));
            int3 pixel = int3(input.position.xy, 0);
            background = original * sceneColor.Load(pixel).rgb;
            thickness = original * max(0, EyeDistance(sceneDepth.Load(pixel)) - surface) + dot(weights, gaps);
            [unroll] for (int j = 0; j < 4; ++j)
                background += weights[j] * sceneColor.Load(int3(taps[j], 0)).rgb;
        }
        else
        {
            if (projectionZ.y != 0)
            {
                int2 coord = min(int2(uv * float2(w,h)), int2(w-1,h-1));
                float surface = EyeDistance(input.position.z);
                thickness = EyeDistance(sceneDepth.Load(int3(coord, 0))) - surface;
                if (thickness < 0 || (shoreline && (thickness - waterFogStart) * waterFog.a < 0.05))
                {
                    uv = screenUV;
                    thickness = max(0, EyeDistance(sceneDepth.Load(int3(input.position.xy, 0))) - surface);
                }
            }
            background = sceneColor.SampleLevel(sceneSampler, uv, 0).rgb;
        }
        result = float4(background * input.color.rgb, input.color.a);
        if (effect == 6)
        {
            float3 fog = waterFog.rgb;
            if (waterLightScale > 0)
                fog *= waterLightmap.SampleLevel(waterLightSampler, input.uv2, 0).rgb * waterLightScale;
            float fogDepth = saturate((thickness - waterFogStart) * waterFog.a);
            if (shoreline)
                result.rgb = lerp(background, result.rgb, saturate(3.5 * fogDepth));
            result.rgb = lerp(result.rgb, fog, fogDepth);
            if (secondaryKind != 0)
            {
                float3 view = normalize(sceneEye.xyz - input.worldPosition);
                float3 N = normalize(float3(normal, sqrt(saturate(1 - dot(normal, normal)))));
                float fresnel = noFresnel ? 1 : pow(1 - saturate(abs(dot(view, N))), 4);
                float2 reflectedUV = saturate(float2(screenUV.x, 1 - screenUV.y) + distortion * reflection.a);
                float3 reflected;
                if (secondaryKind == 2)
                    reflected = waterCube.Sample(waterCubeSampler, reflect(-view, N)).rgb;
                else
                {
                    if (filterEdges)
                    {
                        uint rw, rh;
                        secondaryTexture.GetDimensions(rw, rh);
                        reflectedUV = ScreenDistortion(float2(screenUV.x, 1 - screenUV.y),
                                                       distortion * reflection.a, max(float2(rw,rh), 1));
                    }
                    reflected = secondaryTexture.Sample(secondarySampler, reflectedUV).rgb;
                }
                if (shoreline)
                    fresnel *= saturate(2 * fogDepth) * saturate((fogDepth - 0.05) * 20);
                result.rgb += reflected * reflection.rgb * saturate(fresnel * reflectBlend);
            }
            result.rgb = SceneFog(result.rgb, input.worldPosition);
        }
    }
    else if (effect == 9)
    {
        if (secondaryKind == 1)
        {
            float light = RawChannels(secondaryTexture.Sample(secondarySampler, input.uv).rgb).b;
            result.rgb *= light * light;
        }
        result.rgb = SceneFog(result.rgb, input.worldPosition);
    }
    clip(result.a - alphaReference);
    return result;
}
