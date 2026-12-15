// PC screenspaceeffect_vs20, downsample_vs20 and corresponding PS2x
// programs from 491f7e1. Coordinates are already in projection space
// unless TRANSFORMVERTS is selected by the original helper.
#define DOPIXELFOG 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    float4 position = float4(input.position, 1);
#if TRANSFORMVERTS
    position = Project(position, 4);
#endif
    SetPosition(result, position, 0.0f);
#if DOWNSAMPLE
    result.uv = input.uv.xyxy + float4(c[48].xy, c[49].xy);
    result.worldAndFog = input.uv.xyxy + float4(c[50].xy, c[51].xy);
#else
    result.uv.xy = input.uv;
#if VERTEXCOLOR
    result.worldAndFog = input.color;
#endif
#endif
    return result;
}
#else
#if BLOOM || AUTOEXPOSE
Texture2D<float4> blurredTexture : register(t1);
SamplerState blurredSampler : register(s1);
#endif
#if AUTOEXPOSE
Texture2D<float4> exposureTexture : register(t2);
SamplerState exposureSampler : register(s2);
#endif
float4 main(Varyings input) : SV_Target0
{
    float4 result = baseTexture.Sample(baseSampler, input.uv.xy);
#if DOWNSAMPLE
    result = (result + baseTexture.Sample(baseSampler, input.uv.zw)
                     + baseTexture.Sample(baseSampler, input.worldAndFog.xy)
                     + baseTexture.Sample(baseSampler, input.worldAndFog.zw)) * 0.25f;
#elif BLOOM
    float4 blurred = blurredTexture.Sample(blurredSampler, input.uv.xy);
    result = float4(result.rgb + blurred.rgb * blurred.a * 16.0f, 1);
#elif COPY_FP_RT
    result.a = 1;
#elif AUTOEXPOSE
    float4 bloom = blurredTexture.Sample(blurredSampler, input.uv.xy);
    float average = exposureTexture.Sample(exposureSampler, float2(0, 0)).r;
    float scale = min(max(0.18f / max(average, 0.0001f), c[2].x), c[2].y);
    float2 offset = 2.0f * input.uv.xy - 1.0f;
    float vignette = pow(abs(1.0f - 0.5f * dot(offset, offset)), c[1].z);
    result = lerp(result, bloom, (1.0f - vignette) * c[1].w);
    result = lerp(bloom, result, c[0].x + c[0].w * result.a * c[1].w);
    bloom.rgb = min(bloom.rgb, 1.0f);
    float lum = min(1.0f, dot(bloom.rgb, float3(0.3f, 0.59f, 0.11f)));
    result += c[0].z * pow(abs(lum), c[1].x) * bloom;
    result.rgb *= scale;
#elif !FLOAT_TO_SCREEN
#error Missing screen pixel program
#endif
    TestAlpha(result.a);
    return result;
}
#endif
