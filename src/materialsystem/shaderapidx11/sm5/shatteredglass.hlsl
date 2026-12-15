// 491f7e1 ShatteredGlass_vs20.fxc and ShatteredGlass_ps2x.fxc, PC masked cubemap.
#define LIGHTMAPPED 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(float3 position : POSITION0, float3 normal : NORMAL0,
              float2 uv : TEXCOORD0, float2 page : TEXCOORD1, float2 detail : TEXCOORD2)
{
    Varyings result = (Varyings)0;
    float4 model = float4(position, 1);
    SetPosition(result, Project(model, 4), ModelToWorld(model));
    result.uv = float4(TransformUV(uv, 48), TransformUV(detail, 50));
    result.blendAndBump.xyz = float3(dot(normal, c[58].xyz), dot(normal, c[59].xyz), dot(normal, c[60].xyz));
    result.lightmap23.xy = page;
    return result;
}
#else
Texture2D<float4> page : register(t1);
TextureCube<float4> environment : register(t2);
Texture2D<float4> detail : register(t3);
Texture2D<float4> mask : register(t5);
TextureCube<float4> normalization : register(t6);
SamplerState pageSampler : register(s1);
SamplerState environmentSampler : register(s2);
SamplerState detailSampler : register(s3);
SamplerState maskSampler : register(s5);
SamplerState normalSampler : register(s6);

float4 main(Varyings input) : SV_Target0
{
    float3 worldNormal = input.blendAndBump.xyz;
    float2 lightmapUV = input.lightmap23.xy;
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy) * detail.Sample(detailSampler, input.uv.zw);
    float3 diffuse = page.Sample(pageSampler, lightmapUV).rgb * c[1].rgb * c[30].y;
    float3 eye = normalization.Sample(normalSampler, c[5].xyz - input.worldAndFog.xyz).xyz;
    float3 n = normalization.Sample(normalSampler, worldNormal).xyz;
    float3 reflected = 2 * dot(worldNormal, eye) * worldNormal - dot(worldNormal, worldNormal) * eye;
    float3 specular = environment.Sample(environmentSampler, reflected).rgb
                    * mask.Sample(maskSampler, input.uv.zw).rgb * c[0].rgb;
#if HDRTYPE == 0
    specular = lerp(specular, specular * specular, c[2].rgb);
    float grey = dot(specular, float3(.299f, .587f, .114f));
    specular = lerp(grey.xxx, specular, c[3].rgb);
#endif
    float f = 1 - dot(n, eye);
    float3 rgb = base.rgb * (c[6].z * diffuse + c[6].y) + specular * (f*f*f*f*f * c[4].b + c[4].a);
    return FinalOutput(rgb, base.a, RadialFog(input.worldAndFog.xy, c[5].xy, c[12]));
}
#endif
