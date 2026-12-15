// 491f7e1 lpreview1_vs20, lpreview1_ps2x and lpreview_output_ps2x.
#define DOPIXELFOG 1
#include "source.hlsli"

struct Preview
{
    float4 position : SV_Position;
    float4 colorInner : TEXCOORD1;
    float4 dirOuter : TEXCOORD2;
    float3 origin : TEXCOORD3;
    float4 attenuation : TEXCOORD4;
    float3 sampleXYW : TEXCOORD5;
#ifdef VERTEX_STAGE
    float4 clip0 : SV_ClipDistance0;
    float2 clip1 : SV_ClipDistance1;
#endif
};

#ifdef VERTEX_STAGE
Preview main(float3 position : POSITION0, float4 colorInner : TEXCOORD1,
             float4 dirOuter : TEXCOORD2, float3 origin : TEXCOORD3, float4 attenuation : TEXCOORD4)
{
    Varyings projected = (Varyings)0;
    SetPosition(projected, float4(position, 1), 0);
    Preview result;
    result.position = projected.position;
    result.clip0 = projected.clip0;
    result.clip1 = projected.clip1;
    result.colorInner = colorInner;
    result.dirOuter = dirOuter;
    result.origin = origin;
    result.attenuation = attenuation;
    result.sampleXYW = float3(position.xy * float2(0.5f, -0.5f) + 0.5f, 1);
    return result;
}
#else
Texture2D<float4> second : register(t1);
Texture2D<float4> third : register(t2);
SamplerState secondSampler : register(s1);
SamplerState thirdSampler : register(s2);

#if OUTPUT_PREVIEW
float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
    float3 normal = third.Sample(thirdSampler, uv).rgb;
    float3 albedo = second.Sample(secondSampler, uv).rgb;
    float3 lit = baseTexture.Sample(baseSampler, uv).rgb;
    TestAlpha(1);
    return float4(dot(normal, normal) > 0.9f ? lit : albedo, 1);
}
#else
float4 main(Preview input) : SV_Target0
{
    float2 uv = input.sampleXYW.xy / input.sampleXYW.z;
    float3 albedo = baseTexture.Sample(baseSampler, uv).rgb;
    float3 normal = second.Sample(secondSampler, uv).xyz;
    float3 delta = input.origin - third.Sample(thirdSampler, uv).xyz;
    float d = length(delta);
    float3 direction = normalize(delta);
    float cosine = dot(direction, -input.dirOuter.xyz);
    float falloff = input.attenuation.w / dot(input.attenuation.xyz, float3(d*d, d, 1));
    float diffuse = 0.09f;
    if (cosine > input.dirOuter.w)
    {
        float spot = cosine < input.colorInner.w
                   ? (cosine - input.dirOuter.w) / (input.colorInner.w - input.dirOuter.w) : 1;
        diffuse += max(0, dot(direction, normal)) * spot;
    }
    else falloff = min(1, falloff);
    TestAlpha(1);
    return float4(input.colorInner.rgb * albedo * diffuse * falloff, 1);
}
#endif
#endif
