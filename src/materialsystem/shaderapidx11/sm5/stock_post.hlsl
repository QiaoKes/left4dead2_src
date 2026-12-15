// 491f7e1 debugluxel, black_ps20 (writez), filmdust, filmgrain, hsv,
// monitorscreen and colorcorrection PC shaders. No tone mapping.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
Varyings main(float3 position : POSITION0, float2 lightmap : TEXCOORD1)
{
    Varyings output = (Varyings)0;
    SetPosition(output, Project(float4(position, 1), 4), 0.0f);
    output.uv.xy = TransformUV(lightmap, 48);
    return output;
}
#else
#if MONITOR_SCREEN && TEXTURE2
Texture2D<float4> secondary : register(t1);
SamplerState secondarySampler : register(s1);
#elif COLOR_CORRECTION && NUM_LOOKUPS > 0
Texture3D<float4> volumes[NUM_LOOKUPS] : register(t1);
SamplerState lookups[NUM_LOOKUPS] : register(s1);
#endif

float4 main(Varyings input) : SV_Target0
{
#if WRITE_BLACK
    float4 result = float4(0, 0, 0, 1);
#elif CONSTANT_COLOR
    // constant_color_ps2x.fxc returns green unconditionally, ignoring c0.
    float4 result = float4(0, 1, 0, 1);
#elif CLEAR_ALPHA
    float4 result = c[0];
#else
    float4 result = baseTexture.Sample(baseSampler, input.uv.xy);
#if FILM_DUST
    result = float4(dot(result, c[0]).xxx, 1);
#elif FADE_BLUR
    float luma = dot(result.rgb, float3(0.2125f, 0.7154f, 0.0721f));
    result = float4(lerp(result.rgb, luma.xxx, saturate(c[1].x)), c[0].x);
#elif BLOOM_ADD
    result = float4(result.rgb * c[0].x, 1);
#elif FILM_GRAIN
    result.a = lerp(result.r, 1, c[0].w);
    result.rgb *= c[0].rgb;
#elif HSV_VALUE
    result = float4(max(max(result.r, result.g), result.b).xxx, 1);
#elif MONITOR_SCREEN
    result *= input.color;
#if TEXTURE2
    result *= secondary.Sample(secondarySampler, input.uv.zw);
#endif
    result.rgb = lerp(result.rgb, result.rgb * result.rgb, c[1].rgb);
    float grey = dot(result.rgb, float3(0.33333f, 0.33333f, 0.33333f));
    result.rgb = lerp(grey.xxx, result.rgb, c[2].rgb) * c[3].rgb;
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
    result.rgb = lerp(result.rgb, c[29].rgb, fog * fog);
#elif COLOR_CORRECTION
    float3 coord = result.rgb * (31.0f / 32.0f) + (0.5f / 32.0f);
    result.rgb *= c[0].x;
#if NUM_LOOKUPS > 0
    [unroll] for (int i = 0; i < NUM_LOOKUPS; ++i)
        result.rgb += volumes[i].Sample(lookups[i], coord).rgb * c[1 + i].x;
#endif
#elif !DEBUG_LUXEL
#error Unknown stock post shader
#endif
#endif
    TestAlpha(result.a);
    return result;
}
#endif
