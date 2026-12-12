// VertexLitGeneric diffuse path. The engine supplies the animated pose and
// per-strip hardware palette, and applies flex deformation before submission.
#include "flashlight.hlsli"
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
};

struct ModelVaryings
{
    float3 worldPosition : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};

float3 DiffuseLight(ModelLight light, float3 worldPosition, float3 normal)
{
    float3 direction = -light.directionFalloff.xyz;
    float attenuation = 1;
    if (light.colorType.w != 2) // MATERIAL_LIGHT_DIRECTIONAL
    {
        float3 delta = light.positionRange.xyz - worldPosition;
        float distanceSquared = max(dot(delta, delta), 1e-8);
        float distanceToLight = sqrt(distanceSquared);
        if (light.positionRange.w > 0 && distanceToLight > light.positionRange.w)
            return 0;
        direction = delta / distanceToLight;
        attenuation = rcp(max(dot(light.attenuation.xyz, float3(1, distanceToLight, distanceSquared)), 1e-6));
        if (light.colorType.w == 3) // MATERIAL_LIGHT_SPOT
        {
            float cosine = dot(-direction, light.directionFalloff.xyz);
            float cone = saturate((cosine - light.cone.y) / max(light.cone.x - light.cone.y, 1e-6));
            attenuation *= cosine <= light.cone.y ? 0 : pow(max(cone, 1e-6), light.directionFalloff.w);
        }
    }
    float cosineTerm = dot(normal, direction);
    float remapped = 0.5 * cosineTerm + 0.5;
    return light.colorType.rgb * attenuation * (halfLambert ? remapped * remapped : saturate(cosineTerm));
}

ModelVaryings ModelVS(ModelInput input)
{
    float3 worldPosition, normal;
    if (skinned)
    {
        float3 weights = float3(input.weights, 1.0 - input.weights.x - input.weights.y);
        // Unused slots in a strip may contain the 0xff sentinel.
        uint3 ids = min(input.bones.xyz, 127u);
        float3x4 skin = poseToWorld[ids.x] * weights.x + poseToWorld[ids.y] * weights.y +
                        poseToWorld[ids.z] * weights.z;
        worldPosition = mul(skin, float4(input.position, 1));
        normal = mul((float3x3)skin, input.normal);
    }
    else
    {
        worldPosition = mul(float4(input.position, 1), model).xyz;
        normal = mul(input.normal, (float3x3)model);
    }
    normal *= rsqrt(max(dot(normal, normal), 1e-8));
    float3 n2 = normal * normal;
    float3 lighting = n2.x * ambientCube[normal.x < 0 ? 1 : 0].rgb +
                      n2.y * ambientCube[normal.y < 0 ? 3 : 2].rgb +
                      n2.z * ambientCube[normal.z < 0 ? 5 : 4].rgb;
    for (uint i = 0; i < lightCount; ++i)
        lighting += DiffuseLight(lights[i], worldPosition, normal);
    // PC VHV uses D3DCOLOR (BGRA). A single component aliases all three
    // inputs. An unbound slot supplies zero, leaving dynamic lighting intact.
    float3 baked = (input.baked0.bgr + input.baked1.bgr + input.baked2.bgr) / 3.0;
    lighting += pow(2.0 * saturate(baked), 2.2);

    ModelVaryings output;
    output.position = mul(float4(worldPosition, 1), viewProjection);
    output.uv = input.uv;
    output.worldPosition = worldPosition;
    output.normal = normal;
    if (projector.colorEnabled.w)
        lighting = 1;
    output.color = input.color * tint * float4(lighting, 1);
    return output;
}

// Infected uses encoded masks in RGB and gamma luminance in alpha.
// The common color SRV decodes sRGB, so restore mask values before use.
float3 MaskValues(float3 linearRGB)
{
    return linearRGB <= 0.0031308 ? linearRGB * 12.92 :
           1.055 * pow(saturate(linearRGB), 1.0 / 2.4) - 0.055;
}

float4 ModelPS(ModelVaryings input) : SV_Target
{
    float4 color = baseTexture.Sample(baseSampler, input.uv);
    if (bloodColor.a)
    {
        float3 sheet = baseTexture.Sample(baseSampler, input.uv * 0.5 + sheetGradient.xy).rgb;
        float3 masks = MaskValues(float3(sheet.rg, color.b)) * 2 - 1;
        float lum = color.a * color.a;
        float3 skin = gradientTexture.SampleLevel(gradientSampler, float2(color.a, sheetGradient.z), 0).rgb;
        float3 cloth = gradientTexture.SampleLevel(gradientSampler, float2(color.a, sheetGradient.w), 0).rgb;
        float3 diffuse = lerp(lerp(lum.xxx, skin, saturate(masks.b)), cloth, saturate(-masks.b));
        if (maskDetail.w)
        {
            float3 detail = MaskValues(detailTexture.Sample(detailSampler, input.uv.yx * maskDetail.z).rgb);
            diffuse = lerp(diffuse, lum * detail * 2, saturate(masks.r));
        }
        float stain = smoothstep(maskDetail.x, max(maskDetail.y, maskDetail.x + 1e-5), saturate(masks.g));
        color = float4(diffuse * lerp(1.0, bloodColor.rgb, stain), 1);
    }
    color *= input.color;
    if (projector.colorEnabled.w)
        color.rgb *= ProjectedLight(projector, input.worldPosition, normalize(input.normal));
    clip(color.a - alphaRef);
    return color;
}
