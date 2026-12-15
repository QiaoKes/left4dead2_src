// 491f7e1 non-flashlight vertexlit_and_unlit_generic_bump, PC PS20b/30.
#define MODEL_BUMP 1
#define SOURCE_FLEX 1
#include "source.hlsli"
#ifdef VERTEX_STAGE
#include "vertex_lighting.hlsli"
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
    float3 world = SkinnedPosition(input, rows);
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv.xy = TransformUV(input.uv, 48);
    result.worldNormal = WorldNormal(input, rows);
#if COMPRESSED_VERTS
    float3 tangent = DecodeDirection(float2(input.normal.zw));
    float handedness = input.normal.w < 128u ? -1.0f : 1.0f;
#else
    float3 tangent = input.tangent.xyz;
    float handedness = input.tangent.w;
#endif
    tangent += input.flexNormal * c[13].x;
    result.worldTangent = float4(TransformDirection(tangent, rows), handedness);
    [unroll] for (int j = 0; j < 4; ++j)
    {
#if SOURCE_VS30 || USE_STATIC_CONTROL_FLOW
        if (packedB[0][j] != 0)
#else
        if (j < NUM_LIGHTS)
#endif
            result.attenuation[j] = VertexAttenuation(j, world);
    }
    return result;
}
#else
Texture2D<float4> normalMap : register(t3);
SamplerState normalSampler : register(s3);

float3 Diffuse(float3 n, float3 world, float3 position, float3 color, float attenuation)
{
    float ndotl = dot(n, normalize(position - world));
#if HALFLAMBERT
    ndotl = saturate(ndotl * 0.5f + 0.5f);
    ndotl *= ndotl;
#else
    ndotl = saturate(ndotl);
#endif
    return color * attenuation * ndotl;
}

float4 main(Varyings input) : SV_Target0
{
    float4 base = baseTexture.Sample(baseSampler, input.uv.xy);
    float3 local = normalMap.Sample(normalSampler, input.uv.xy).xyz * 2.0f - 1.0f;
    float3 tangent = input.worldTangent.xyz;
    float3 binormal = cross(input.worldNormal, tangent) * input.worldTangent.w;
    float3 n = normalize(local.x * tangent + local.y * binormal + local.z * input.worldNormal);
    float3 world = input.worldAndFog.xyz;
    float3 lighting = 0;
#if AMBIENT_LIGHT
    float3 sq = n * n;
    lighting += sq.x * c[n.x < 0 ? 6 : 5].rgb +
                sq.y * c[n.y < 0 ? 8 : 7].rgb +
                sq.z * c[n.z < 0 ? 10 : 9].rgb;
#endif
    // common_vertexlitgeneric_dx9.h packs the fourth light into .w.
#if NUM_LIGHTS > 0
    lighting += Diffuse(n, world, c[14].xyz, c[13].rgb, input.attenuation.x);
#endif
#if NUM_LIGHTS > 1
    lighting += Diffuse(n, world, c[16].xyz, c[15].rgb, input.attenuation.y);
#endif
#if NUM_LIGHTS > 2
    lighting += Diffuse(n, world, c[18].xyz, c[17].rgb, input.attenuation.z);
#endif
#if NUM_LIGHTS > 3
    lighting += Diffuse(n, world, float3(c[16].w, c[17].w, c[18].w),
                         float3(c[13].w, c[14].w, c[15].w), input.attenuation.w);
#endif
    lighting *= c[1].rgb;
    float alpha = lerp(1.0f, base.a, c[20].w) * c[1].a;
    float4 params = c[21];
    params.z *= c[19].x;
    float fog = FogFactor(input, c[20].xy, params);
#if WRITEWATERFOGTODESTALPHA
    alpha = WaterAlpha(c[21].y, world.z, c[19].y);
#endif
    return FinalOutput(base.rgb * lighting, alpha, fog);
}
#endif
