// VertexLitGeneric and Infected. The engine supplies the animated pose and
// per-strip hardware palette, and applies flex deformation before submission.
#include "flashlight.hlsli"
#include "fog.hlsli"
#include "lighting_split.hlsli"
struct WoundProjection
{
    float4 center, side, up, forward, uvScaleBias, atlas;
};
struct ModelLight
{
    float4 colorType;
    float4 positionRange;
    float4 directionFalloff;
    float4 attenuation;
    float4 cone; // xy: spot cone, z: verified scene dlight point source
};

cbuffer ModelConstants : register(b0)
{
    row_major float4x4 model;
    row_major float4x4 viewProjection;
    float4 tint;
    float4 ambientCube[6];
    ModelLight lights[4];
    uint lightCount;
    uint skinned;
    uint halfLambert;
    float alphaRef;
    float4 sheetGradient;
    float4 bloodColor;
    float4 maskDetail;
    ProjectorData projector;
    float4 phong, exponents, fresnel, options;
    WoundProjection wounds[2];
    float probeScale, probeLastMip;
    uint linearMasks, enhanced;
    float4 irisU, irisV;
    float3 eyeOrigin;
    uint eyeMode;
    float dilation, parallax, corneaBump, gloss;
    float3 socketColor;
    uint eyeMaps;
    float4 glintU, glintV;
    float eyeRadius;
    uint clipSphere;
    float2 eyePadding;
};

cbuffer ModelPalette : register(b1)
{
    row_major float3x4 poseToWorld[128];
};

Texture2D baseTexture : register(t0);
SamplerState baseSampler : register(s0);
Texture2D irisTexture : register(t1);
SamplerState irisSampler : register(s1);
Texture2D corneaTexture : register(t2);
SamplerState corneaSampler : register(s2);
Texture2D socketTexture : register(t3);
SamplerState socketSampler : register(s3);
Texture2D detailTexture : register(t4);
SamplerState detailSampler : register(s4);
Texture2D gradientTexture : register(t5);
SamplerState gradientSampler : register(s5);
Texture2D normalTexture : register(t7);
SamplerState normalSampler : register(s7);
Texture2D woundTexture : register(t8);
SamplerState woundSampler : register(s8);
Texture2D burnTexture : register(t9);
SamplerState burnSampler : register(s9);
Texture2D exponentTexture : register(t10);
SamplerState exponentSampler : register(s10);

struct ModelInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float2 weights : BLENDWEIGHT;
    uint4 bones : BLENDINDICES;
    float4 color : COLOR0;
    float4 baked0 : COLOR1;
    float4 baked1 : COLOR2;
    float4 baked2 : COLOR3;
    float4 tangent : TANGENT;
};

struct ModelVaryings
{
    float3 worldPosition : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 tangent : TEXCOORD3;
    float4 woundUV : TEXCOORD4;
    float cullDistance : TEXCOORD5;
    float3 baked : TEXCOORD6;
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

// Range, distance falloff and spot cones are shared by both material paths.
bool ModelLightSample(ModelLight light, float3 worldPosition, out float3 direction, out float attenuation)
{
    direction = -light.directionFalloff.xyz;
    attenuation = 1;
    if (light.colorType.w != 2) // MATERIAL_LIGHT_DIRECTIONAL
    {
        float3 delta = light.positionRange.xyz - worldPosition;
        float distanceSquared = max(dot(delta, delta), 1e-8);
        float distanceToLight = sqrt(distanceSquared);
        if (light.positionRange.w > 0 && distanceToLight > light.positionRange.w)
            return false;
        direction = delta / distanceToLight;
        attenuation = rcp(max(dot(light.attenuation.xyz, float3(1, distanceToLight, distanceSquared)), 1e-6));
        if (light.colorType.w == 3) // MATERIAL_LIGHT_SPOT
        {
            float cosine = dot(-direction, light.directionFalloff.xyz);
            float cone = saturate((cosine - light.cone.y) / max(light.cone.x - light.cone.y, 1e-6));
            attenuation *= cosine <= light.cone.y ? 0 : pow(max(cone, 1e-6), light.directionFalloff.w);
        }
    }
    return true;
}

// Only front-facing diffuse irradiance can bounce. In particular the legacy
// half-Lambert wrap, specular lobe and VHV/ambient cube are not light sources.
float3 ModelPointIrradiance(ModelLight light, float attenuation, float cosineTerm)
{
    return light.cone.z > 0 ? light.colorType.rgb * (attenuation * saturate(cosineTerm)) : 0;
}

float3 ModelLighting(ModelLight light, float3 worldPosition, float3 normal, float3 eye,
                     float exponent, inout float3 specular, inout float3 dynamicLight)
{
    float3 direction;
    float attenuation;
    if (!ModelLightSample(light, worldPosition, direction, attenuation)) return 0;
    float cosineTerm = dot(normal, direction);
    dynamicLight += ModelPointIrradiance(light, attenuation, cosineTerm);
    if (phong.w > 0)
    {
        float lobe = pow(saturate(dot(reflect(-eye, normal), direction)), max(exponent, 1.0));
        specular += light.colorType.rgb * (lobe * attenuation * saturate(cosineTerm));
    }
    float remapped = 0.5 * cosineTerm + 0.5;
    return light.colorType.rgb * attenuation * (halfLambert ? remapped * remapped : saturate(cosineTerm));
}

// Blending even rigid bones introduces nonuniform scale. The cofactor
// matrix is the inverse transpose up to determinant and normalization.
// Keep the original direction when a joint collapses to a singular matrix.
float3 SkinNormal(float3x3 skin, float3 normal, out float handedness)
{
    float3x3 cofactor = float3x3(cross(skin[1], skin[2]), cross(skin[2], skin[0]), cross(skin[0], skin[1]));
    float determinant = dot(skin[0], cofactor[0]);
    handedness = determinant < -1e-6 ? -1 : 1;
    float3 transformed = abs(determinant) > 1e-6 ? mul(cofactor, normal) * handedness : mul(skin, normal);
    return dot(transformed, transformed) > 1e-10 ? transformed : normal;
}

ModelVaryings ModelVS(ModelInput input, uint instanceID : SV_InstanceID)
{
    float3 worldPosition, normal, tangent;
    float handedness = 1;
    // Rigid batches reuse the otherwise idle skinning palette.
    if (skinned == 2)
    {
        float3x4 transform = poseToWorld[instanceID];
        worldPosition = mul(transform, float4(input.position, 1));
        if (enhanced)
            normal = SkinNormal((float3x3)transform, input.normal, handedness);
        else
            normal = mul((float3x3)transform, input.normal);
        tangent = mul((float3x3)transform, input.tangent.xyz);
    }
    else if (skinned == 1)
    {
        // Quantized weights can exceed one by a rounding unit. Discard
        // unused 0xff indices before normalizing the remaining influences.
        float3 weights = saturate(float3(input.weights, 1.0 - input.weights.x - input.weights.y));
        weights *= input.bones.xyz < 128u ? 1.0 : 0.0;
        float total = dot(weights, 1.0.xxx);
        weights = total > 1e-6 ? weights / total : float3(1, 0, 0);
        uint3 ids = input.bones.xyz < 128u ? input.bones.xyz : 0u;
        float3x4 skin = poseToWorld[ids.x] * weights.x + poseToWorld[ids.y] * weights.y +
                        poseToWorld[ids.z] * weights.z;
        worldPosition = mul(skin, float4(input.position, 1));
        if (enhanced)
            normal = SkinNormal((float3x3)skin, input.normal, handedness);
        else
            normal = mul((float3x3)skin, input.normal);
        tangent = mul((float3x3)skin, input.tangent.xyz);
    }
    else
    {
        worldPosition = mul(float4(input.position, 1), model).xyz;
        if (enhanced)
            normal = SkinNormal(transpose((float3x3)model), input.normal, handedness);
        else
            normal = mul(input.normal, (float3x3)model);
        tangent = mul(input.tangent.xyz, (float3x3)model);
    }
    normal *= rsqrt(max(dot(normal, normal), 1e-8));
    // PC VHV uses D3DCOLOR (BGRA). A single component aliases all three
    // inputs. An unbound slot supplies zero, leaving dynamic lighting intact.
    float3 baked = (input.baked0.bgr + input.baked1.bgr + input.baked2.bgr) / 3.0;
    ModelVaryings output;
    output.baked = pow(2.0 * saturate(baked), 2.2);
    output.tangent = float4(tangent, input.tangent.w * handedness);
    output.woundUV = 0;
    output.cullDistance = 1;
    if (options.w > 0)
    {
        [unroll] for (int j = 0; j < 2; ++j)
        {
            WoundProjection w = wounds[j];
            float3 local = input.position - w.center.xyz;
            float3 p = float3(dot(local, w.side.xyz), dot(local, w.up.xyz), dot(local, w.forward.xyz));
            float2 uv = p.xy * rsqrt(max(1.0 - p.z * p.z, 1e-7)) * w.atlas.xy + w.atlas.zw;
            if (j == 0)
                output.woundUV.xy = uv;
            else
            {
                output.woundUV.zw = uv;
                if (w.center.w > 0)
                    output.cullDistance = length(p);
            }
        }
    }
    output.position = mul(float4(worldPosition, 1), viewProjection);
    output.uv = input.uv;
    output.worldPosition = worldPosition;
    output.normal = normal;
    output.color = input.color * tint;
    return output;
}

// Infected uses encoded masks in RGB and gamma luminance in alpha.
// The common color SRV decodes sRGB, so restore mask values before use.
float3 MaskValues(float3 linearRGB)
{
    return linearRGB <= 0.0031308 ? linearRGB * 12.92 :
           1.055 * pow(saturate(linearRGB), 1.0 / 2.4) - 0.055;
}

float3 InfectedChannels(float3 values, uint flags, uint bit)
{
    return flags & bit ? values : MaskValues(values);
}

float ModelWoundClip(ModelVaryings input)
{
    // ci_shadowbuild uses the same bind-pose wound projection as the color
    // pass. Reject removed tissue before returning from the depth-only path.
    float splatter = 0;
    if (options.w > 0)
    {
        float2 uv0 = saturate(input.woundUV.xy) * wounds[0].uvScaleBias.xy + wounds[0].uvScaleBias.zw;
        float2 uv1 = saturate(input.woundUV.zw) * wounds[1].uvScaleBias.xy + wounds[1].uvScaleBias.zw;
        float mask = woundTexture.Sample(woundSampler, uv0).r;
        if (!wounds[1].center.w)
            mask = max(mask, woundTexture.Sample(woundSampler, uv1).r);
        splatter = InfectedChannels(mask.xxx, linearMasks, 4u).r;
        clip(min(options.w - splatter, input.cullDistance - 1));
    }
    return splatter;
}

// 1 means a legacy sRGB view. 2 means a linear SRV, including BC5.
// A linear data sample must not be encoded again after filtering.
float2 ModelDataChannels(float3 sampleRGB, float encoding)
{
    return encoding == 2 ? sampleRGB.xy : MaskValues(sampleRGB).xy;
}

#include "pbr_common.hlsli"

float PhongRoughness(float exponent)
{
    // Convert the lobe width to perceptual roughness (alpha = roughness^2).
    return sqrt(sqrt(2 / (max(exponent, 1.0) + 2)));
}

float3 PhongProbeWeight(float3 specTint, float mask, float rim, float boost)
{
    // Bound the added dielectric response to 4%. A direct-light boost must
    // never amplify the scene probe or the radiance traced in screen space.
    return 0.04 * saturate(specTint) * saturate(mask) * saturate(rim) * saturate(boost);
}

float3 ModelMappedNormal(float3 normal, float4 tangentFrame, float2 xy)
{
    float3 tangent = tangentFrame.xyz - normal * dot(normal, tangentFrame.xyz);
    float len2 = dot(tangent, tangent);
    if (len2 <= 1e-8 || abs(tangentFrame.w) <= 0.5) return normal;
    tangent *= rsqrt(len2);
    float3 bitangent = cross(normal, tangent) * sign(tangentFrame.w);
    float3 mapped = tangent * xy.x + bitangent * xy.y + normal * sqrt(saturate(1 - dot(xy, xy)));
    return PbrUnit(mapped);
}

float2 EyeProjection(float3 position, float4 u, float4 v)
{
    return float2(dot(float4(position, 1), u), dot(float4(position, 1), v));
}

// See stdshaders/eye_refract_ps2x.fxc. The cornea chart covers the
// central half of the iris chart. Dilation leaves the sclera unchanged.
float2 EyeIrisUV(float2 cornea, float2 offset, float pupil)
{
    float2 delta = cornea * .5 - .25 - offset;
    return .5 + delta * lerp(1, saturate(length(delta) * 5), saturate(pupil) * 2.5 - 1.25);
}

float3 EyeSurface(float3 pos, float3 fallback, float3 ray, float3 origin, float radius, out bool hit)
{
    // Compute the perpendicular distance locally to avoid subtracting two
    // squared camera distances for a tiny eye far away from the camera.
    float3 delta = pos - origin;
    float3 closest = delta - ray * dot(delta, ray);
    float discriminant = radius * radius - dot(closest, closest);
    hit = discriminant > 0;
    return origin + (hit ? closest - ray * sqrt(max(0, discriminant)) : fallback * radius);
}

void ShadeEye(ModelVaryings input, inout float4 color, inout float3 normal, out float3 reflection)
{
    reflection = 0;
    float3 pos = input.worldPosition;
    if (eyeMode == 1)
    {
        float4 iris = irisTexture.Sample(irisSampler, EyeProjection(pos, irisU, irisV));
        color.rgb = lerp(color.rgb, iris.rgb, iris.a);
        if ((eyeMaps & 8) && !projector.colorEnabled.w)
            reflection = detailTexture.Sample(detailSampler, EyeProjection(pos, glintU, glintV)).rgb;
        return;
    }
    float3 ray = PbrUnit(pos - sceneEye.xyz);
    if (eyeRadius > 0)
    {
        bool hit;
        pos = EyeSurface(pos, normal, ray, eyeOrigin, eyeRadius, hit);
        if (!hit && clipSphere) clip(-1);
    }
    float3 radial = pos - eyeOrigin;
    if (dot(radial, radial) > 1e-8) normal = PbrUnit(radial);
    float2 uv = EyeProjection(pos, irisU, irisV);
    float2 offset = 0;
    if (eyeMaps & 1)
    {
        float3 data = corneaTexture.Sample(corneaSampler, uv).rgb;
        float3 tangent = PbrUnit(cross(-irisV.xyz, normal));
        float3 bitangent = cross(normal, tangent);
        offset = float2(-dot(ray, tangent), dot(ray, bitangent)) * data.b * parallax /
                 max(1 - dot(ray, normal), 1e-4);
        normal = PbrUnit(normal + ((data.r - .5) * tangent + (data.g - .5) * bitangent) * corneaBump);
    }
    color = float4(irisTexture.Sample(irisSampler, EyeIrisUV(uv, offset, dilation)).rgb, 1);
    if (eyeMaps & 2)
        color.rgb *= lerp(socketColor, 1, socketTexture.Sample(socketSampler, input.uv).rgb);
    if ((eyeMaps & 4) && !projector.colorEnabled.w)
        reflection = pbrEnvironment.Sample(pbrEnvironmentSampler, reflect(ray, normal)).rgb * gloss;
}

SceneLightingOutput ShadeModel(ModelVaryings input, float splatter)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    float4 color = baseTexture.Sample(baseSampler, input.uv);
    float3 normal = input.normal * rsqrt(max(dot(input.normal, input.normal), 1e-8));
    float3 eyeReflection = 0;
    if (eyeMode) ShadeEye(input, color, normal, eyeReflection);
    float specMask = options.y ? color.a : 1;
    float exponent = exponents.x;
    float3 specTint = phong.rgb;
    if (!bloodColor.a && phong.w > 0)
    {
        float2 values = 1;
        if (exponents.y)
            values = ModelDataChannels(exponentTexture.Sample(exponentSampler, input.uv).rgb, exponents.y);
        if (exponent <= 0)
            exponent = 1 + 149 * values.r;
        if (!any(specTint))
            specTint = exponents.z ? lerp(1.0, color.rgb, values.g) : 1.0;
    }
    if (options.x > 0 && (enhanced || abs(input.tangent.w) > 0.5))
    {
        float4 sampled = normalTexture.Sample(normalSampler, input.uv);
        float2 xy = ModelDataChannels(sampled.rgb, options.x) * 2 - 1;
        normal = ModelMappedNormal(normal, input.tangent, xy);
        if (!options.y)
            specMask = sampled.a;
    }
    if (bloodColor.a)
    {
        float3 sheet = baseTexture.Sample(baseSampler, input.uv * 0.5 + sheetGradient.xy).rgb;
        float3 masks = InfectedChannels(float3(sheet.rg, color.b), linearMasks, 1u) * 2 - 1;
        float lum = color.a * color.a;
        float3 skin = gradientTexture.SampleLevel(gradientSampler, float2(color.a, sheetGradient.z), 0).rgb;
        float3 cloth = gradientTexture.SampleLevel(gradientSampler, float2(color.a, sheetGradient.w), 0).rgb;
        float3 diffuse = lerp(lerp(lum.xxx, skin, saturate(masks.b)), cloth, saturate(-masks.b));
        float detailMask = maskDetail.w * saturate(masks.r);
        float detailSpec = 0;
        if (maskDetail.w)
        {
            float4 detail = detailTexture.Sample(detailSampler, input.uv.yx * maskDetail.z);
            detailSpec = detail.a;
            diffuse = lerp(diffuse, lum * InfectedChannels(detail.rgb, linearMasks, 2u) * 2, detailMask);
        }
        float stain = smoothstep(maskDetail.x, max(maskDetail.y, maskDetail.x + 1e-5), saturate(masks.g) + splatter);
        specMask = lerp(lerp(saturate(-masks.r), detailSpec, detailMask), fresnel.w, stain * detailSpec);
        exponent = lerp(lerp(exponents.x, lerp(exponents.y, exponents.z, detailMask), saturate(masks.b)),
                        exponents.w, stain);
        color = float4(diffuse * lerp(1.0, bloodColor.rgb, stain), 1);
        if (options.z > 0)
        {
            float4 burn = burnTexture.Sample(burnSampler, input.uv * maskDetail.z);
            color.rgb = lerp(color.rgb, burn.rgb, saturate((2 - saturate(masks.b)) * options.z + burn.a - 1));
        }
    }
    color *= input.color;
    clip(color.a - alphaRef);
    if (projector.colorEnabled.w)
    {
        float3 light = ProjectedLight(projector, input.worldPosition, normal);
        float3 bounce = DynamicDiffuseSource(color.rgb, light, 1);
        color.rgb *= light;
        output = PackProjectedLighting(color, bounce, SceneTransmission(input.worldPosition));
    }
    else
    {
        float3 eye = sceneEye.xyz - input.worldPosition;
        eye *= rsqrt(max(dot(eye, eye), 1e-8));
        float3 n2 = normal * normal;
        float3 lighting = input.baked + n2.x * ambientCube[normal.x < 0 ? 1 : 0].rgb +
                          n2.y * ambientCube[normal.y < 0 ? 3 : 2].rgb +
                          n2.z * ambientCube[normal.z < 0 ? 5 : 4].rgb;
        // VHV mixes baked light sources. Only the ambient cube is eligible for AO.
        float3 ambient = n2.x * ambientCube[normal.x < 0 ? 1 : 0].rgb +
                         n2.y * ambientCube[normal.y < 0 ? 3 : 2].rgb +
                         n2.z * ambientCube[normal.z < 0 ? 5 : 4].rgb;
        IndirectLighting terms = SplitIndirectLighting(color.rgb, ambient, 0, 0, 0);
        float3 specular = 0;
        float3 dynamicLight = 0;
        for (uint i = 0; i < lightCount; ++i)
            lighting += ModelLighting(lights[i], input.worldPosition, normal, eye, exponent, specular, dynamicLight);
        float3 bounce = DynamicDiffuseSource(color.rgb, dynamicLight, 1);
        float f = 1.0 - saturate(dot(eye, normal));
        f = 2 * f * f;
        // Infected's FresnelHack also masks the normal-incidence endpoint.
        float low = bloodColor.a ? specMask * fresnel.x : fresnel.x;
        float rim = lerp(lerp(low, fresnel.y, saturate(f)), fresnel.z, saturate(f - 1));
        float roughness = 1;
        if (probeScale > 0)
        {
            roughness = PhongRoughness(exponent);
            terms.reflectionWeight = PhongProbeWeight(specTint, specMask, rim, phong.w);
            float3 probe = pbrEnvironment.SampleLevel(pbrEnvironmentSampler, reflect(-eye, normal),
                                                       roughness * probeLastMip).rgb;
            terms.reflection = probe * probeScale * terms.reflectionWeight;
        }
        color.rgb = SceneFog(color.rgb * lighting + specular * specTint * (phong.w * specMask * rim) +
                             terms.reflection + eyeReflection, input.worldPosition);
        float transmission = SceneTransmission(input.worldPosition);
        output = PackSceneLighting(color, PackSceneSurface(normal, roughness, 2), min(bounce, 65504.0),
                                   terms, 1, transmission, probeScale > 0);
    }
    return output;
}

float4 ModelPS(ModelVaryings input) : SV_Target
{
    if (halfLambert == 2) return tint; // Forced glow silhouette.
    float splatter = ModelWoundClip(input);
    if (options.x < 0)
    {
        if (alphaRef >= 0)
            clip(baseTexture.Sample(baseSampler, input.uv).a - alphaRef);
        return 0;
    }
    return ShadeModel(input, splatter).scene;
}

// MRT is selected only for scene geometry, never depth-only or forced glow.
SceneLightingOutput ModelScenePS(ModelVaryings input)
{
    return ShadeModel(input, ModelWoundClip(input));
}

// Separate SM5 entry point. Native Phong shares only the environment slot.
#include "pbr.hlsli"
