// 491f7e1 common_fxc.h and vertexlit_and_unlit_generic[_bump]_ps2x.fxc.
TextureCube<float4> environment : register(t1);
SamplerState environmentSampler : register(s1);

float3 ModelReflection(float3 n, float3 eye, float3 mask)
{
    float3 direction = 2.0f * dot(n, eye) * n - dot(n, n) * eye;
    float3 specular = c[30].z * environment.Sample(environmentSampler, direction).rgb * mask * c[0].rgb;
#if defined(OPT_ENVMAPFRESNEL)
    if (OPT_ENVMAPFRESNEL) return specular;
#elif ENVMAPFRESNEL
    return specular;
#endif
    specular = lerp(specular, specular * specular, c[2].rgb);
    float grey = dot(specular, float3(0.299f, 0.587f, 0.114f));
    return lerp(grey.xxx, specular, c[3].rgb);
}
