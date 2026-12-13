// iryoku/smaa 71c806a. The post triangle supplies UVs, so compute affine
// offsets here and share PostVS across all three passes.
// Keep SV_Position first even when unused: PostVS writes UVs to register 1.
#define SMAA_HLSL_4
cbuffer Metrics : register(b0) { float4 SMAA_RT_METRICS; }
#include "thirdparty/smaa/SMAA.hlsl"

Texture2D inputTex : register(t0);
Texture2D areaOrWeights : register(t1);
Texture2D searchTex1x : register(t2);

float2 PostSmaaEdgePS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 offsets[3];
    SMAAEdgeDetectionVS(uv, offsets);
    return SMAALumaEdgeDetectionPS(uv, offsets, inputTex);
}

float4 PostSmaaWeightPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float2 pixel;
    float4 offsets[3];
    SMAABlendingWeightCalculationVS(uv, pixel, offsets);
    return SMAABlendingWeightCalculationPS(uv, pixel, offsets, inputTex, areaOrWeights, searchTex1x, 0.0.xxxx);
}

float4 PostSmaaBlendPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float4 offset;
    SMAANeighborhoodBlendingVS(uv, offset);
    return SMAANeighborhoodBlendingPS(uv, offset, inputTex, areaOrWeights);
}
