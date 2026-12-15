// PC refract_vs20.fxc and refract_ps2x.fxc, 491f7e1.
#define DOPIXELFOG 1
#define MODEL_BUMP 1
#include "source.hlsli"

struct RefractOutput
{
    float3 projection : TEXCOORD6;
    float3 tangentEye : TEXCOORD7;
    Varyings basis;
};

#ifdef VERTEX_STAGE
#if MODEL
#include "vertex_lighting.hlsli"
RefractOutput main(VertexInput v)
#else
struct RefractVertex
{
    float3 position : POSITION0;
    float4 uv : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 tangent : TANGENT0;
    float3 binormal : BINORMAL0;
#if COLORMODULATE
    float4 color : COLOR0;
#endif
};

RefractOutput main(RefractVertex v)
#endif
{
    RefractOutput output;
    Varyings result = (Varyings)0;
    float3 rigid = ModelToWorld(float4(v.position, 1));
#if MODEL
    BoneRows rows = ModelRows(v);
    float3 world = SkinnedPosition(v, rows);
    float3 n = WorldNormal(v, rows);
#if COMPRESSED_VERTS
    float3 s = TransformDirection(DecodeDirection(float2(v.normal.zw)), rows);
    float signT = v.normal.w < 128u ? -1.0f : 1.0f;
#else
    float3 s = TransformDirection(v.tangent.xyz, rows);
    float signT = v.tangent.w;
#endif
    float3 t = cross(n, s) * signT;
    float4 uv = float4(v.uv, 0, 1);
#else
    float3 world = rigid;
    float3x3 rotation = float3x3(c[58].xyz, c[59].xyz, c[60].xyz);
    float3 n = mul(rotation, v.normal);
    float3 s = mul(rotation, v.tangent);
    float3 t = mul(rotation, v.binormal);
    float4 uv = v.uv;
#endif
    float3 eye = normalize(c[2].xyz - rigid);
    output.tangentEye = float3(dot(eye, s), dot(eye, t), dot(eye, n));
    result.worldNormal = normalize(n);
    result.worldTangent.xyz = s;
    result.attenuation.xyz = t;
    float4 projected = Project(float4(world, 1), 8);
    SetPosition(result, projected, world);
    // Build projected UVs before moving the raster sample center.
    float2 screen = (projected.xy * float2(1, -1) + projected.w) * 0.5f;
    output.projection = float3(screen * c[54].xy + projected.w * c[54].zw, projected.w);
    result.uv = float4(dot(uv, c[49]), dot(uv, c[50]), dot(uv, c[51]), dot(uv, c[52]));
#if COLORMODULATE
    result.color = v.color;
#else
    result.color = 1;
#endif
    output.basis = result;
    return output;
}
#else
Texture2D<float4> normal2Tex : register(t1);
SamplerState normal2Sampler : register(s1);
Texture2D<float4> sceneTex : register(t2);
SamplerState sceneSampler : register(s2);
Texture2D<float4> normalTex : register(t3);
SamplerState normalSampler : register(s3);
Texture2D<float4> tintTex : register(t5);
SamplerState tintSampler : register(s5);
TextureCube<float4> environment : register(t4);
SamplerState environmentSampler : register(s4);
Texture2D<float4> noise : register(t8);
SamplerState noiseSampler : register(s8);

float4 main(RefractOutput source) : SV_Target0
{
    Varyings input = source.basis;
    float4 normal = normalTex.Sample(normalSampler, input.uv.xy);
    normal.xyz = normal.xyz * 2 - 1;
#if SECONDARY_NORMAL
    normal.xyz = normalize(normal.xyz + normal2Tex.Sample(normal2Sampler, input.uv.zw).xyz * 2 - 1);
#endif
    float coverage = normal.a;
    float3 tint = c[1].rgb;
#if COLORMODULATE
    coverage *= input.color.a;
    tint *= input.color.rgb;
#endif
#if REFRACTTINTTEXTURE
    tint *= 2 * tintTex.Sample(tintSampler, input.uv.xy).rgb;
#endif
    float2 uv = source.projection.xy / source.projection.z + normal.xy * coverage * c[5].x;
#if BLUR
    // DX9's four bilinear samples reconstruct a 3x3 kernel in a 512-wide target.
    const float2 offset = float2(-0.5f, 1) / 512;
    float4 result = (4 * sceneTex.Sample(sceneSampler, uv + offset.xx)
                   + 2 * sceneTex.Sample(sceneSampler, uv + offset.yx)
                   + 2 * sceneTex.Sample(sceneSampler, uv + offset.xy)
                   + sceneTex.Sample(sceneSampler, uv + offset.yy)) / 9;
#else
    float4 result = sceneTex.Sample(sceneSampler, uv);
#endif
#if !MASKED
    result = float4(result.rgb * tint, coverage);
#if CUBEMAP
    float3 n = normal.x * input.worldTangent.xyz + normal.y * input.attenuation.xyz + normal.z * input.worldNormal;
    float3 eye = source.tangentEye;
    float3 reflected = 2 * dot(n, eye) * n - dot(n, n) * eye;
    float3 specular = environment.Sample(environmentSampler, reflected).rgb * normal.a * c[0].rgb;
    specular = lerp(specular, specular * specular, c[2].rgb);
    float grey = dot(specular, float3(.299f, .587f, .114f));
    result.rgb += lerp(grey.xxx, specular, c[3].rgb);
#endif
#if SPITTERNOISETEXTURE
    float lum = dot(result.rgb, float3(1, 1, 1) / 3);
    float scale = 3 * noise.Sample(noiseSampler, input.worldAndFog.xy * .005f).r;
    result.g = result.g * max(1, scale * lerp(4, 1, saturate(lum / .02f)))
             + scale * .0125f * (1 - saturate(lum / .2f));
#endif
#endif
    // The scene texture already contains tone-mapped color.
    float fog = RadialFog(input.worldAndFog.xy, c[11].xy, c[12]);
    result.rgb = lerp(result.rgb, c[29].rgb, fog * fog);
    TestAlpha(result.a);
    return result;
}
#endif
