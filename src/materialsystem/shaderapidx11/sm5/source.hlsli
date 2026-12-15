// PC constant register layout from 491f7e1 common_{vs,ps}_fxc.h.
// VS and PS have independent bindings. cN are already in shader order.
cbuffer SourceConstants : register(b0) { float4 c[256]; };

float RadialFog(float2 world, float2 eye, float4 fog)
{
    // common_fxc.h CalcRadialFogFactorNonFixedFunction uses XY, not XYZ.
    return min(fog.z, saturate(fog.x + distance(eye, world) * fog.w));
}

#ifdef VERTEX_STAGE
cbuffer Viewport : register(b2) { float4 pixelCenter; };
cbuffer MatrixClipPlanes : register(b3)
{
    float4 planes[6];
    uint clipMask;
    uint3 unusedPadding;
};

struct VertexInput
{
    float3 position : POSITION0;
#if SOURCE_FLEX
    float4 flexPosition : POSITION1;
#if DYNAMIC_LIGHT || MODEL_BUMP || MODEL_REFLECT
    float3 flexNormal : NORMAL1;
#endif
#endif
#if SHADOW_PASS
    float3 uv : TEXCOORD0;
    float3 falloff : TEXCOORD1;
#else
    float2 uv : TEXCOORD0;
#endif
#if SKINNING
#if COMPRESSED_VERTS
    int2 weights : BLENDWEIGHT0;
#else
    float2 weights : BLENDWEIGHT0;
#endif
    uint4 indices : BLENDINDICES0;
#endif
#if DYNAMIC_LIGHT || MODEL_BUMP || MODEL_REFLECT
#if COMPRESSED_VERTS
    uint4 normal : NORMAL0;
#else
    float3 normal : NORMAL0;
#if MODEL_BUMP
    float4 tangent : TANGENT0;
#endif
#endif
#endif
#if STATICLIGHT || STATICLIGHT3
    float3 staticLight : COLOR1;
#endif
#if STATICLIGHT3
    float3 staticLight2 : COLOR2;
    float3 staticLight3 : COLOR3;
#endif
#if VERTEXCOLOR || VERTEXALPHATEXBLENDFACTOR
    float4 color : COLOR0;
#endif
#if LIGHTMAPPED || SEPARATE_DETAIL_UVS
    float2 uv1 : TEXCOORD1;
#if LIGHTMAPPED && DIFFUSEBUMPMAP
    float2 pageOffset : TEXCOORD2;
#endif
#endif
#if LIGHTMAPPED && TANGENTSPACE
    float3 normal : NORMAL0;
    float3 tangentS : TANGENT0;
    float3 tangentT : BINORMAL0;
#endif
};
#endif

struct Varyings
{
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;
    float4 worldAndFog : TEXCOORD1;
    float4 color : TEXCOORD2;
#if DUALSEQUENCE
    float4 sequenceUV : TEXCOORD3;
#endif
#if MODEL_BUMP
    float3 worldNormal : TEXCOORD3;
    float4 worldTangent : TEXCOORD4;
    float4 attenuation : TEXCOORD5;
#elif MODEL_INFECTED
    float3 worldNormal : TEXCOORD3;
    float4 woundUV : TEXCOORD4;
    float4 attenuation : TEXCOORD5;
#endif
#if MODEL_PHONG
    float4 binormalWrinkle : TEXCOORD6;
#endif
#if MODEL_REFLECT
    float3 worldNormal : TEXCOORD3;
    float3 eyeVector : TEXCOORD4;
#endif
#if GENERIC_FLASH || WORLD_FLASH
    float4 flashPosition : TEXCOORD5;
#endif
#if WORLD_FLASH
    float3 toLight : TEXCOORD3;
    float3 surfaceNormal : TEXCOORD4;
#endif
#if STATICLIGHT3
    float3 baked0 : TEXCOORD6;
    float3 baked1 : TEXCOORD7;
    float3 baked2 : TEXCOORD8;
#endif
#if BLUR_CROSS
    float4 middle : TEXCOORD3;
#endif
#if SHADOW_PASS
    float4 jitter0 : TEXCOORD3;
    float4 jitter1 : TEXCOORD4;
#endif
#if LIGHTMAPPED
    float4 blendAndBump : TEXCOORD3;
    float4 lightmap23 : TEXCOORD4;
    float2 maskUV : TEXCOORD5;
    float2 detailUV : TEXCOORD6;
#if TANGENTSPACE || CUBEMAP
    float3 tangentS : TEXCOORD7;
    float3 tangentT : TEXCOORD8;
    float3 worldNormal : TEXCOORD9;
#endif
#endif
#ifdef VERTEX_STAGE
    float4 clip0 : SV_ClipDistance0;
    float2 clip1 : SV_ClipDistance1;
#endif
};

#ifdef VERTEX_STAGE
// common_vs_fxc.h SkinPositionAndNormal. DX9 applies D3DCOLORtoUBYTE4
// after reading D3DCOLOR. A UINT input already gives the original byte order.
struct BoneRows
{
    float4 x;
    float4 y;
    float4 z;
};

BoneRows ModelRows(VertexInput input)
{
    BoneRows rows;
#if SKINNING
#if COMPRESSED_VERTS
    float2 weights = (float2(input.weights) + 1.0f) / 32768.0f;
#else
    float2 weights = input.weights;
#endif
    float last = 1.0f - (weights.x + weights.y);
    uint3 start = 58u + 3u * input.indices.xyz;
    rows.x = c[start.x] * weights.x + c[start.y] * weights.y + c[start.z] * last;
    rows.y = c[start.x+1] * weights.x + c[start.y+1] * weights.y + c[start.z+1] * last;
    rows.z = c[start.x+2] * weights.x + c[start.y+2] * weights.y + c[start.z+2] * last;
#else
    rows.x = c[58];
    rows.y = c[59];
    rows.z = c[60];
#endif
    return rows;
}

float3 SkinnedPosition(VertexInput input, BoneRows rows)
{
    float4 p = float4(input.position, 1);
#if SOURCE_FLEX
    p.xyz += input.flexPosition.xyz * c[13].x;
#endif
    return float3(dot(p, rows.x), dot(p, rows.y), dot(p, rows.z));
}
float3 ModelToWorld(float4 p)
{
    return float3(dot(p, c[58]), dot(p, c[59]), dot(p, c[60]));
}

float4 Project(float4 p, int first)
{
    return float4(dot(p, c[first]), dot(p, c[first+1]), dot(p, c[first+2]), dot(p, c[first+3]));
}

float2 TransformUV(float2 uv, int first)
{
    float4 source = float4(uv, 0, 1);
    return float2(dot(source, c[first]), dot(source, c[first+1]));
}

void SetPosition(inout Varyings result, float4 projected, float3 world)
{
    result.worldAndFog.xyz = world;
#if !DOPIXELFOG
    result.worldAndFog.w = RadialFog(world.xy, c[2].xy, c[16]);
#endif
    // The DX9 plane equations are in original clip space. Only after
    // evaluating them move the raster sample grid to D3D11 pixel centers.
    [unroll] for (int j = 0; j < 4; ++j)
        result.clip0[j] = (clipMask & (1u << j)) ? dot(projected, planes[j]) : 1;
    [unroll] for (int k = 0; k < 2; ++k)
        result.clip1[k] = (clipMask & (16u << k)) ? dot(projected, planes[4+k]) : 1;
    result.position = projected;
    result.position.xy += pixelCenter.xy * projected.w;
}
#else
cbuffer PixelState : register(b2) { float4 alphaRefFuncEnabledSrgb; };
Texture2D<float4> baseTexture : register(t0);
SamplerState baseSampler : register(s0);

float FogFactor(Varyings input, float2 eye, float4 params)
{
#if DOPIXELFOG
    return RadialFog(input.worldAndFog.xy, eye, params);
#else
    return input.worldAndFog.w;
#endif
}

float WaterAlpha(float height, float z, float inverseRange)
{
    return saturate((height - z - 2.0f) * inverseRange);
}

float3 SrgbLinearToGamma(float3 value)
{
    float3 lo = value * 12.92f;
    float3 hi = 1.055f * pow(abs(value), 1.0f / 2.4f) - 0.055f;
    return float3(value.r <= 0.0031308f ? lo.r : hi.r,
                  value.g <= 0.0031308f ? lo.g : hi.g,
                  value.b <= 0.0031308f ? lo.b : hi.b);
}

void TestAlpha(float alpha)
{
    // ShaderAlphaFunc_t. The selected RTV handles the sRGB write.
    if (alphaRefFuncEnabledSrgb.z != 0)
    {
        float reference = alphaRefFuncEnabledSrgb.x;
        int comparison = (int)alphaRefFuncEnabledSrgb.y;
        bool accepted = comparison == 7 ||
            (comparison == 1 && alpha < reference) || (comparison == 2 && alpha == reference) ||
            (comparison == 3 && alpha <= reference) || (comparison == 4 && alpha > reference) ||
            (comparison == 5 && alpha != reference) || (comparison == 6 && alpha >= reference);
        if (!accepted) discard;
    }
}

float4 FinalOutput(float3 rgb, float alpha, float fog)
{
    TestAlpha(alpha);
    return float4(lerp(rgb * c[30].x, c[29].rgb, fog * fog), alpha);
}
#endif
