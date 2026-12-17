// 491f7e1 spritecard_vsxx.fxc and spritecard_ps2x.fxc.
// PC particles, no X360 instancing or depth blend.
#define DOPIXELFOG 1
#include "source.hlsli"

#ifdef VERTEX_STAGE
struct Card
{
    float3 position : POSITION0;
    float4 tint : COLOR0;
    float4 frame0 : TEXCOORD0;
    float4 frame1 : TEXCOORD1;
    float4 parameters : TEXCOORD2;
    float2 corner : TEXCOORD3;
#if ADDBASETEXTURE2 && !EXTRACTGREENALPHA
    float4 frame2 : TEXCOORD4;
#endif
#if ORIENTATION == 3
    float4 normal : TEXCOORD5;
#elif PERPARTICLEOUTLINE
    float4 outline : TEXCOORD5;
#elif DUALSEQUENCE
    float4 sequence0 : TEXCOORD5;
    float4 sequence1 : TEXCOORD6;
    float4 sequenceParams : TEXCOORD7;
#endif
};

Varyings main(Card input, out float4 outlineTint : TEXCOORD4
#if EXTRACTGREENALPHA
    , out float4 weightsGA : TEXCOORD5
#endif
    )
{
#if PERPARTICLEOUTLINE
    outlineTint = float4(pow(abs(input.outline.rgb), 2.2f), input.outline.a);
#else
    outlineTint = 1;
#endif
    Varyings result = (Varyings)0;
    float4 tint = float4(pow(abs(input.tint.rgb), 2.2f), input.tint.a);
    float2 yaw, rotation;
    sincos(input.parameters.w, yaw.y, yaw.x);
    sincos(input.parameters.y, rotation.y, rotation.x);
    float2 corner = input.corner;
    float2 offset = 2.0f * corner - 1.0f;
#if CROP
    offset *= c[15].xy;
    corner = corner * c[15].xy + c[15].zw;
#endif
    float x = dot(offset, rotation);
    float y = rotation.x * offset.y - rotation.y * offset.x;
    float4 p = float4(input.position, 1);
    float3 world = ModelToWorld(p);
    float3 delta = world - c[2].xyz;
    float d = length(delta);
    float radius = max(input.parameters.z, c[56].x * d);
    if (radius > c[56].z * d)
    {
        if (radius > c[56].w * d)
        {
            tint = 0;
            radius = 0;
        }
        else
            tint *= 1.0f - (radius - c[56].z * d) / (c[56].w * d - c[56].z * d);
    }
    tint *= 1.0f - saturate((d - c[57].x) * c[57].y);
#if SPRITECARDVERTEXFOG
#if HARDWAREFOGBLEND
    float fog = max(c[16].z, c[16].x - distance(world.xy, c[2].xy) * c[16].w);
    tint.a *= lerp(1.0f, fog, c[55].z);
#else
    tint.a *= 1.0f - c[55].z * RadialFog(world.xy, c[2].xy, c[16]);
#endif
#endif
    radius = tint.a < (1.0f / 255.0f) ? 0.0f : min(radius, c[56].y * d);
#if ORIENTATION == 0
    float3 view = float3(dot(p, c[48]), dot(p, c[49]), dot(p, c[50]));
    view += float3(-x * yaw.x, y, x * yaw.y) * radius;
    float4 projected = Project(float4(view, 1), 51);
#elif ORIENTATION == 2
    // In this mode c48..50 carry the control point orientation.
    float2 local = float2(y, x);
    float3 shift = float3(dot(local, c[48].xy), dot(local, c[49].xy), dot(local, c[50].xy));
    float4 projected = Project(float4(p.xyz + input.parameters.z * shift, 1), 4);
#else
    if (d > radius * 0.5f)
    {
#if ORIENTATION == 3
        float3 n = input.normal.xyz;
        float3 trial = abs(n.z) > 0.9f ? float3(1, 0, 0) : float3(0, 0, 1);
        float3 up = normalize(cross(n, trial));
        float3 right = cross(n, up);
#else
        float3 up = float3(0, 0, 1);
        float3 right = normalize(cross(up, delta));
        right.xy = float2(dot(right.xy, yaw), right.y * yaw.x - right.x * yaw.y);
#endif
        world += radius * (x * right + y * up);
        if (d < radius * 2.0f) tint *= smoothstep(radius * 0.5f, radius, d);
    }
    float4 projected = Project(float4(world, 1), 8);
#endif
    SetPosition(result, projected, world);
    result.worldAndFog.w = input.parameters.x;
#if EXTRACTGREENALPHA
    // Interpolate the original piecewise vertex weights across the triangle.
    float f = input.parameters.x * 2.0f;
    if (f < 0.5f) weightsGA = float4(0.5f - f, 0.5f + f, 0, 0);
    else if (f < 1.5f) weightsGA = float4(0, 1.5f - f, f - 0.5f, 0);
    else weightsGA = float4(0, 0, 2.5f - f, f - 1.5f);
#elif ADDBASETEXTURE2
    result.worldAndFog.xy = lerp(input.frame2.zw, input.frame2.xy, input.corner);
#endif
    result.uv.xy = lerp(input.frame0.zw, input.frame0.xy, corner);
    result.uv.zw = lerp(input.frame1.zw, input.frame1.xy, corner);
#if DUALSEQUENCE
    float blend = input.sequenceParams.x;
    float2 oldCorner = input.corner;
    float2 newCorner = input.corner;
#if ZOOM_ANIMATE_SEQ2
    oldCorner = 0.5f + (oldCorner - 0.5f) * lerp(c[55].x, c[55].y, blend);
    newCorner = 0.5f + (newCorner - 0.5f) * lerp(1.0f, c[55].x, blend);
#endif
    result.sequenceUV.xy = lerp(input.sequence0.zw, input.sequence0.xy, oldCorner);
    result.sequenceUV.zw = lerp(input.sequence1.zw, input.sequence1.xy, newCorner);
    result.worldAndFog.z = blend;
#endif
    result.color = tint;
    return result;
}
#else
#include "combo_index.hlsli"
#if COLORRAMP
Texture2D<float4> rampTexture : register(t1);
SamplerState rampSampler : register(s1);
#endif

float4 main(Varyings input
#if OUTLINE || EXTRACTGREENALPHA
    // The VS exports clip planes before the extra outline interpolator.
    , float4 clip0 : SV_ClipDistance0, float2 clip1 : SV_ClipDistance1
    , float4 outlineTint : TEXCOORD4
#endif
#if EXTRACTGREENALPHA
    , float4 weightsGA : TEXCOORD5
#endif
    ) : SV_Target0
{
    // Generated PC spritecard_ps20{,b}.inc: DUALSEQUENCE has radix two,
    // then SEQUENCE_BLEND_MODE radix three, then the binary feature flags.
    uint flags = packedCombo / 6u;
    float4 tint = input.color;
    if (flags & 512u) tint.rgb = tint.rrr;
    if (flags & 256u) tint.rgb = lerp(c[5].rgb, c[6].rgb, saturate(tint.r));
    float4 value = baseTexture.Sample(baseSampler, input.uv.xy);
    float f = input.worldAndFog.w;
    float3 weights = float3(0.3f, 0.59f, 0.11f);
#if !EXTRACTGREENALPHA
    [branch] if (flags & 34u)
#endif
    {
        float4 other = baseTexture.Sample(baseSampler, input.uv.zw);
        if (flags & 2u)
        {
            if (dot(weights, value.rgb * (1.0f - f)) <= dot(weights, other.rgb * f)) value = other;
        }
#if EXTRACTGREENALPHA
        else
        {
            // The red and blue terms of blendfactor0 also survive the VS.
            value = dot(float4(value.ga, other.ga), weightsGA) + value.r * f
#if DUALSEQUENCE
                  + value.b * input.worldAndFog.z
#endif
                  ;
        }
#else
        else value = lerp(value, other, f);
#endif
    }
#if DISTANCEALPHA
    float original = value.a;
    if (flags & 2048u) value.a = smoothstep(c[9].y, c[9].x, original);
    else if (original < 0.5f) value = 0;
#if OUTLINE
    value.rgb *= tint.rgb;
    if (original >= c[8].x && original <= c[8].w)
    {
        float factor = original <= c[8].y ? smoothstep(c[8].x, c[8].y, original)
                                         : smoothstep(c[8].w, c[8].z, original);
        value = lerp(value, c[7] * outlineTint, factor);
    }
#endif
#endif
#if DUALSEQUENCE
    float4 a = baseTexture.Sample(baseSampler, input.sequenceUV.xy);
    float4 b = baseTexture.Sample(baseSampler, input.sequenceUV.zw);
    float4 sequence = lerp(a, b, input.worldAndFog.z);
    // spritecard_ps2x.fxc uses the first blend factor for both luminance tests.
    if (flags & 4u) sequence = dot(weights, a.rgb * (1 - f)) > dot(weights, b.rgb * f) ? a : b;
    uint mode = (packedCombo / 2u) % 3u;
    if (mode == 0) value = (value + sequence) * 0.5f;
    else if (mode == 1) value.rgb = sequence.rgb;
    else value.rgb = lerp(value.rgb, sequence.rgb, sequence.a);
#endif
#if COLORRAMP
    value.rgb = rampTexture.Sample(rampSampler, value.rg).rgb;
#endif
    value.rgb *= c[0].y;
#if ADDBASETEXTURE2
    value.a *= tint.a;
#if !COLORRAMP
    value.rgb *= value.a;
#endif
#if EXTRACTGREENALPHA
    value.rgb += c[0].x * tint.a * value.rgb;
#else
    value.rgb += c[0].y * c[0].x * tint.a * baseTexture.Sample(baseSampler, input.worldAndFog.xy).rgb;
#endif
    value.rgb *= tint.rgb;
#else
    if (flags & 64u)
    {
        value.a *= tint.a;
        value.rgb *= value.a * (1.0f + c[0].z) * tint.rgb;
    }
    else if (flags & 128u)
    {
        value.rgb = lerp(c[1].xxx, value.rgb, tint.rgb);
        value.a *= tint.a;
    }
#if OUTLINE
    else value.a *= tint.a;
#else
    else value *= tint;
#endif
#endif
    if (flags & 128u)
    {
        value.rgb = lerp(c[1].xxx, value.rgb, value.a);
        TestAlpha(value.a);
        return value;
    }
    return FinalOutput(value.rgb, value.a, 0.0f);
}
#endif
