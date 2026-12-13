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
    float4 cone;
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
};

cbuffer ModelPalette : register(b1)
{
    row_major float3x4 poseToWorld[128];
};

Texture2D baseTexture : register(t0);
SamplerState baseSampler : register(s0);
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

float3 ModelLighting(ModelLight light, float3 worldPosition, float3 normal, float3 eye,
                     float exponent, inout float3 specular)
{
    float3 direction;
    float attenuation;
    if (!ModelLightSample(light, worldPosition, direction, attenuation)) return 0;
    float cosineTerm = dot(normal, direction);
    if (phong.w > 0)
    {
        float lobe = pow(saturate(dot(reflect(-eye, normal), direction)), max(exponent, 1.0));
        specular += light.colorType.rgb * (lobe * attenuation * saturate(cosineTerm));
    }
    float remapped = 0.5 * cosineTerm + 0.5;
    return light.colorType.rgb * attenuation * (halfLambert ? remapped * remapped : saturate(cosineTerm));
}

ModelVaryings ModelVS(ModelInput input, uint instanceID : SV_InstanceID)
{
    float3 worldPosition, normal, tangent;
    // Rigid batches reuse the otherwise idle skinning palette.
    if (skinned == 2)
    {
        float3x4 transform = poseToWorld[instanceID];
        worldPosition = mul(transform, float4(input.position, 1));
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
        normal = mul((float3x3)skin, input.normal);
        tangent = mul((float3x3)skin, input.tangent.xyz);
    }
    else
    {
        worldPosition = mul(float4(input.position, 1), model).xyz;
        normal = mul(input.normal, (float3x3)model);
        tangent = mul(input.tangent.xyz, (float3x3)model);
    }
    normal *= rsqrt(max(dot(normal, normal), 1e-8));
    // PC VHV uses D3DCOLOR (BGRA). A single component aliases all three
    // inputs. An unbound slot supplies zero, leaving dynamic lighting intact.
    float3 baked = (input.baked0.bgr + input.baked1.bgr + input.baked2.bgr) / 3.0;
    ModelVaryings output;
    output.baked = pow(2.0 * saturate(baked), 2.2);
    output.tangent = float4(tangent, input.tangent.w);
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
        splatter = MaskValues(mask.xxx).r;
        clip(min(options.w - splatter, input.cullDistance - 1));
    }
    return splatter;
}

SceneLightingOutput ShadeModel(ModelVaryings input, float splatter)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    float4 color = baseTexture.Sample(baseSampler, input.uv);
    float3 normal = input.normal * rsqrt(max(dot(input.normal, input.normal), 1e-8));
    float specMask = options.y ? color.a : 1;
    float exponent = exponents.x;
    float3 specTint = phong.rgb;
    if (!bloodColor.a && phong.w > 0)
    {
        float2 values = 1;
        if (exponents.y)
            values = MaskValues(exponentTexture.Sample(exponentSampler, input.uv).rgb).rg;
        if (exponent <= 0)
            exponent = 1 + 149 * values.r;
        if (!any(specTint))
            specTint = exponents.z ? lerp(1.0, color.rgb, values.g) : 1.0;
    }
    if (options.x > 0 && abs(input.tangent.w) > 0.5)
    {
        float4 sampled = normalTexture.Sample(normalSampler, input.uv);
        float2 xy = (options.x == 2 ? sampled.xy : MaskValues(sampled.rgb).xy) * 2 - 1;
        float3 tangent = input.tangent.xyz - normal * dot(normal, input.tangent.xyz);
        tangent *= rsqrt(max(dot(tangent, tangent), 1e-8));
        float3 bitangent = cross(normal, tangent) * input.tangent.w;
        float3 mapped = tangent * xy.x + bitangent * xy.y + normal * sqrt(saturate(1 - dot(xy, xy)));
        normal = mapped * rsqrt(max(dot(mapped, mapped), 1e-8));
        if (!options.y)
            specMask = sampled.a;
    }
    if (bloodColor.a)
    {
        float3 sheet = baseTexture.Sample(baseSampler, input.uv * 0.5 + sheetGradient.xy).rgb;
        float3 masks = MaskValues(float3(sheet.rg, color.b)) * 2 - 1;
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
            diffuse = lerp(diffuse, lum * MaskValues(detail.rgb) * 2, detailMask);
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
        for (uint i = 0; i < lightCount; ++i)
            lighting += ModelLighting(lights[i], input.worldPosition, normal, eye, exponent, specular);
        float f = 1.0 - saturate(dot(eye, normal));
        f = 2 * f * f;
        // Infected's FresnelHack also masks the normal-incidence endpoint.
        float low = bloodColor.a ? specMask * fresnel.x : fresnel.x;
        float rim = lerp(lerp(low, fresnel.y, saturate(f)), fresnel.z, saturate(f - 1));
        color.rgb = SceneFog(color.rgb * lighting + specular * specTint * (phong.w * specMask * rim),
                             input.worldPosition);
        float transmission = SceneTransmission(input.worldPosition);
        output = PackSceneLighting(color, PackSceneSurface(normal, 1, 2), 0, terms, 1, transmission, false);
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

// Separate SM5 entry point. No PBR resource is referenced by the legacy shaders.
#include "pbr.hlsli"
