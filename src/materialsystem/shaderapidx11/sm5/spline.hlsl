// PC spline_fxc.h, splinecard_vsxx.fxc and splinerope_vsxx/ps2x from 491f7e1.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
struct SplineVertex
{
    float3 params : POSITION0; // spline t, texture v, side
    float4 tint : COLOR0;
    float4 a : TEXCOORD0;
    float4 b : TEXCOORD1;
    float4 p : TEXCOORD2;
    float4 d : TEXCOORD3;
#if !ROPE
    float4 uvRange : TEXCOORD4;
#if ORIENTATION == 3
    float3 normal0 : TEXCOORD5;
    float3 normal1 : TEXCOORD6;
#endif
#endif
};

Varyings main(SplineVertex v)
{
    Varyings result = (Varyings)0;
    float t = v.params.x;
    float4 first = v.p - v.a;
    float4 second = 2.0f * v.a - 5.0f * v.b + 4.0f * v.p - v.d;
    float4 third = 3.0f * (v.b - v.p) + v.d - v.a;
    float4 pos = v.b + 0.5f * t * (first + t * (second + t * third));
    float3 tangent = 0.5f * (first.xyz + t * (2.0f * second.xyz + 3.0f * t * third.xyz));
#if ROPE
    float4 center = float4(pos.xyz, 1);
    float3 view = float3(dot(center, c[48]), dot(center, c[49]), dot(center, c[50]));
    float4 start = Project(float4(view, 1), 51);
    float4 endPos = Project(float4(view + float3(pos.w, 0, 0), 1), 51);
    float diameter = abs(start.x / start.w - endPos.x / endPos.w);
    if (diameter < c[55].x && diameter > 0) pos.w *= c[55].x / diameter;
#else
    pos.w *= lerp(1.0f, c[57].w, t);
#endif
#if ROPE || ORIENTATION == 0
    float3 facing = pos.xyz - c[2].xyz;
#elif ORIENTATION == 3
    float3 facing = lerp(v.normal0, v.normal1, t);
#else
    float3 facing = float3(0, 0, 1);
#endif
    pos.xyz += normalize(cross(facing, normalize(tangent))) * (pos.w * (v.params.z - 0.5f));
    SetPosition(result, Project(float4(pos.xyz, 1), 8), pos.xyz);
#if ROPE
    result.uv.xy = float2(1.0f - v.params.z, v.params.y);
    result.color = v.tint;
#else
    result.uv.xy = lerp(v.uvRange.zy, v.uvRange.xw, v.params.zy);
    result.uv.zw = result.uv.xy;
    result.color = float4(pow(abs(v.tint.rgb), 2.2f), v.tint.a * lerp(1.0f, c[57].z, t));
#if VERTEXFOG
    result.color.a *= 1.0f - c[55].z * RadialFog(pos.xy, c[2].xy, c[16]);
#endif
#endif
    return result;
}
#else
Texture2D<float4> normalMap : register(t1);
SamplerState normalSampler : register(s1);
float4 main(Varyings input) : SV_Target0
{
#if SHADOWDEPTH
    TestAlpha(1);
    return float4(0, 0, 0, 1);
#else
    float4 value = baseTexture.Sample(baseSampler, input.uv.xy) * input.color;
    // Half Lambert against (0,0,1) undoes normal-map unpacking on Z.
    float z = normalMap.Sample(normalSampler, input.uv.xy).z;
    return FinalOutput(value.rgb * z * z, value.a, FogFactor(input, c[1].xy, c[0]));
#endif
}
#endif
