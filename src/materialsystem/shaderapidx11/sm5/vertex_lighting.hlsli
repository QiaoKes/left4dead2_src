// 491f7e1 common_vs_fxc.h:259,761-953. PC UBYTE4 stores a normal in
// the first two bytes, with a tangent in the last two bytes.
#if USE_STATIC_CONTROL_FLOW || (MODEL_BUMP && SOURCE_VS30) || defined(VS_CONTROL_FLOW)
cbuffer SourceIntegerConstants : register(b1)
{
    int4 ireg[16];
    int4 packedB[4];
};
#endif

float3 DecodeDirection(float2 packed)
{
    float2 ztSigns = 1.0f - step(128.0f, packed);
    float2 xyAbsolute = abs(packed - 128.0f) - ztSigns;
    float2 xySigns = 1.0f - step(64.0f, xyAbsolute);
    float2 xy = (abs(xyAbsolute - 64.0f) - xySigns) / 63.0f;
    float3 n = normalize(float3(xy, 1.0f - xy.x - xy.y));
    n *= 1.0f - 2.0f * float3(xySigns, ztSigns.x);
    return n;
}

float3 TransformDirection(float3 n, BoneRows rows)
{
    return normalize(float3(dot(n, rows.x.xyz), dot(n, rows.y.xyz), dot(n, rows.z.xyz)));
}

#if DYNAMIC_LIGHT || MODEL_BUMP || MODEL_REFLECT
float3 WorldNormal(VertexInput input, BoneRows rows)
{
#if COMPRESSED_VERTS
    float3 n = DecodeDirection(float2(input.normal.xy));
#else
    float3 n = input.normal;
#endif
#if SOURCE_FLEX
    n += input.flexNormal * c[13].x;
#endif
    return TransformDirection(n, rows);
}
float VertexAttenuation(int slot, float3 world)
{
    int first = 27 + 5 * slot;
    float4 color = c[first];
    float4 direction = c[first+1];
    float3 delta = c[first+2].xyz - world;
    float4 spot = c[first+3];
    float distSquared = dot(delta, delta);
    float inverseDistance = rsqrt(distSquared);
    float3 lightDir = delta * inverseDistance;
    float3 distanceTerms = float3(1, distSquared * inverseDistance, distSquared);
    float distanceAtten = 1.0f / dot(c[first+4].xyz, distanceTerms);
    float cosine = dot(direction.xyz, -lightDir);
    float spotAtten = saturate(pow(max(0.0001f, (cosine - spot.z) * spot.w), spot.x));
    float attenuation = lerp(distanceAtten, distanceAtten * spotAtten, direction.w);
    attenuation = lerp(attenuation, 1.0f, color.w);
    return attenuation;
}
#endif

#if !MODEL_BUMP && !DEPTHONLY
#if DYNAMIC_LIGHT
float3 LocalLight(int slot, float3 world, float3 normal)
{
    int first = 27 + 5 * slot;
    float4 color = c[first];
    float4 direction = c[first+1];
    float3 delta = c[first+2].xyz - world;
    float attenuation = VertexAttenuation(slot, world);
    float ndotl = dot(normal, lerp(normalize(delta), -direction.xyz, color.w));
#if defined(VS_HALF_LAMBERT)
    float halfLambert = ndotl * 0.5f + 0.5f;
    ndotl = VS_HALF_LAMBERT ? halfLambert * halfLambert : max(0.0f, ndotl);
#elif HALFLAMBERT
    ndotl = ndotl * 0.5f + 0.5f;
    ndotl *= ndotl;
#else
    ndotl = max(0.0f, ndotl);
#endif
    return color.rgb * ndotl * attenuation;
}
#endif

float3 VertexLighting(VertexInput input, BoneRows rows, float3 world)
{
    float3 value = 0;
#if STATICLIGHT
    value += pow(abs(input.staticLight * 2.0f), 2.2f);
#endif
#if DYNAMIC_LIGHT
    float3 n = WorldNormal(input, rows);
#if SOURCE_VS30
    float count = c[3].x;
#elif defined(VS_CONTROL_FLOW)
    int count = VS_CONTROL_FLOW ? ireg[0].x : int(VS_LIGHT_COUNT);
#elif USE_STATIC_CONTROL_FLOW
    int count = ireg[0].x;
#else
    int count = NUM_LIGHTS;
#endif
    [unroll] for (int j = 0; j < 4; ++j)
        if (count >= j + 1) value += LocalLight(j, world, n);
    float3 squared = n * n;
    value += squared.x * c[n.x < 0 ? 22 : 21].rgb +
             squared.y * c[n.y < 0 ? 24 : 23].rgb +
             squared.z * c[n.z < 0 ? 26 : 25].rgb;
#endif
    return value;
}
#endif
