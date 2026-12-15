// PC sky_vs20, sky_ps2x and sky_hdr_compressed_rgbs_ps2x from 491f7e1.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    SetPosition(result, Project(float4(input.position, 1), 4), 0.0f);
    float2 uv = TransformUV(input.uv, 49);
    float2 stepUV = c[48].xy;
    result.uv = uv.xyxy + float4(-stepUV, stepUV.x, -stepUV.y);
    result.worldAndFog = uv.xyxy + float4(-stepUV.x, stepUV.y, stepUV);
    result.color.xy = result.uv.xy * c[48].zw;
    return result;
}
#else
float4 main(Varyings input) : SV_Target0
{
    float4 value = baseTexture.Sample(baseSampler, input.uv.xy);
#if RGBS
    // RGBS must be decoded before bilinear filtering.
    float4 s10 = baseTexture.Sample(baseSampler, input.uv.zw);
    float4 s01 = baseTexture.Sample(baseSampler, input.worldAndFog.xy);
    float4 s11 = baseTexture.Sample(baseSampler, input.worldAndFog.zw);
    float2 f = frac(input.color.xy);
    float3 top = lerp(value.rgb * value.a, s10.rgb * s10.a, f.x);
    float3 bottom = lerp(s01.rgb * s01.a, s11.rgb * s11.a, f.x);
    value = float4(lerp(top, bottom, f.y), 1);
#endif
    TestAlpha(value.a);
    value.rgb = lerp(value.rgb * c[0].rgb * c[30].x, c[29].rgb, c[3].x);
    return value;
}
#endif
