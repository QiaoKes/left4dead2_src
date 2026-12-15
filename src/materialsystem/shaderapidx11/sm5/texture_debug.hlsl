// 491f7e1 DebugTextureView, ShowZ and HDRSelectRange PC pixel shaders.
#include "source.hlsli"

#if HDR_SELECT_RANGE
Texture2D<float4> highTexture : register(t1);
SamplerState highSampler : register(s1);

void main(Varyings input, out float4 low : SV_Target0, out float4 high : SV_Target1)
{
    // The PC shader forces blendFactor to 1 after computing the threshold.
    float3 color = highTexture.Sample(highSampler, input.uv.xy).rgb;
    low = float4(0, 0, 0, 1);
    high = float4(pow(pow(abs(color), 2.2f), 1.0f / 2.2f), 1);
    TestAlpha(low.a);
}
#else
#if ISCUBEMAP
TextureCube<float4> cubeTexture : register(t0);
#endif
float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
#if SHOW_DEPTH
    float4 texel = baseTexture.Sample(baseSampler, uv);
    float depth = DEPTH_IN_ALPHA ? texel.a : texel.r;
    float3 color = pow(abs(depth), c[0].x).xxx;
#elif ISCUBEMAP
    float2 p = frac(uv * float2(3, 4)) * 2 - 1;
    float3 dir = float3(0, 0, 1);
    bool visible = true;
    if (uv.x >= 0.3333f && uv.x <= 0.6666f)
    {
        if (uv.y >= 0.75f) dir = float3(p.x, 1, p.y);
        else if (uv.y >= 0.5f) dir = float3(p.x, p.y, -1);
        else if (uv.y >= 0.25f) dir = float3(p.x, -1, -p.y);
        else dir = float3(p.x, -p.y, 1);
    }
    else if (uv.y >= 0.25f && uv.y <= 0.5f)
        dir = uv.x <= 0.3333f ? float3(-1, -p.x, -p.y) : float3(1, p.x, -p.y);
    else visible = false;
    float4 texel = cubeTexture.Sample(baseSampler, dir);
    float3 color = SHOWALPHA ? texel.aaa : texel.rgb;
    if (c[0].x != 0) color *= c[30].z;
    if (!visible) color = float3(0.9f, 0.4f, 0.15f);
#else
    float4 texel = baseTexture.Sample(baseSampler, uv);
    float3 color = SHOWALPHA ? texel.aaa : texel.rgb;
    if (c[0].y != 0) color *= 16;
#endif
    TestAlpha(1);
    return float4(color, 1);
}
#endif
