RWTexture2D<float2> result : register(u0);

#ifdef TEST_PROJECTOR
#include "flashlight.hlsli"
Texture2D<float4> cases : register(t0);

[numthreads(6, 6, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    float4 p = cases.Load(int3(id.xy, 0));
    uint width, height;
    projectorDepth.GetDimensions(width, height);
    float3 uvz = float3(p.xy / float2(width, height), 0.5);
    float4 shadow = float4(width, p.z, p.w, 0);
    result[id.xy] = float2(ProjectorVisibility(uvz, shadow, true),
                           ProjectorVisibility(uvz, shadow, false));
}
#elif defined(TEST_TRANSPORT)
#include "ssr.hlsl"
#include "ssgi.hlsl"

[numthreads(6, 6, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    float2 value = 0;
    if (id.y == 0)
    {
        value.x = SsrReceiver(id.x, 0.2, 0.2.xxx);
        value.y = SsrReceiver(id.x | SceneUntrackedBrush, 0.2, 0.2.xxx);
    }
    if (id.y == 1)
    {
        value.x = SsrReceiver(id.x, 0.2, 0.0.xxx);
        value.y = SsrReceiver(id.x, 0.65, 0.2.xxx);
    }
    if (id.y == 2)
    {
        float3 origin = float3(0, 0, -10);
        float3 z = float3(0, 0, 1);
        float3 diagonal = normalize(float3(1, 0, 1));
        float3 end = float3(1, 0, -11);
        if (id.x == 0) value = float2(ScenePlaneWeight(origin, end, diagonal, 1),
                                     ScenePlaneWeight(origin, end, z, 1));
        if (id.x == 1) value = float2(SsgiProjectedArea(origin, origin, z),
                                     SsgiProjectedArea(origin, origin * 0.5, z));
        if (id.x == 2) value = float2(SsgiProjectedArea(origin, origin, diagonal),
                                     SsgiProjectedArea(origin, origin * 2, float3(1, 0, 0)));
        if (id.x == 3) value = SsgiAccumulate(float3(1, 0, 0), float3(0.8, 0.1, 0)).rg;
        if (id.x == 4) value = SsgiAccumulate(float3(1, 0, 0), float3(0, 1, 0)).rg;
        if (id.x == 5) value = SsgiAccumulate(0, 2.0.xxx).rg;
    }
    if (id.y == 3)
    {
        float2 uv = float2(0.5, 1.5) * dimensions.zw;
        float2 end = float2(4.5, 1.5) * dimensions.zw;
        float t = id.x * 0.25;
        value.x = SsgiBlocked(uv, end, 4, 12, t);
        value.y = SsgiBlocked(uv, end, 2, 2, t);
    }
    if (id.y == 4)
    {
        float2 uv = float2(2, 2) * dimensions.zw;
        float4 hit = sceneSurface.Load(int3(2, 2, 0));
        value = SsrRadiance(uv, hit, 6, 0.5, 0.2).rg;
        if (id.x == 1) value = SsgiIrradiance(float4(5, 2.5, 0, 2.5)).rg;
        if (id.x == 2) value = SsgiIrradiance(float4(0.5, 0.25, 0, 0.25)).rg;
    }
    if (id.y == 5)
    {
        float2 uv = (float2(id.x, 0) + 0.5) * dimensions.zw;
        float2 previous;
        value.x = SceneHistory(uv, 0.5, 1, previous);
        value.y = SceneHistory(uv, 0.5, 1 | SceneUntrackedBrush, previous);
    }
    result[id.xy] = value;
}
#else
#include "gtao_resolve.hlsli"
#include "ssgi_resolve.hlsli"

[numthreads(6, 6, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= uint2(dimensions.xy))) return;
    float2 uv = (float2(id.xy) + 0.5) * dimensions.zw;
    result[id.xy] = float2(ResolveGtao(uv), ResolveSsgi(uv).r);
}
#endif
