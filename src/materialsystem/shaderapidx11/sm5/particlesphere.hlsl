// 491f7e1 particlesphere_vs20.fxc and particlesphere_ps2x.fxc, PC PS2b.
#define DOPIXELFOG 1
#include "source.hlsli"

struct Sphere
{
    float3 ambient : TEXCOORD3;
    float3 direction : TEXCOORD4;
    Varyings data;
};

#ifdef VERTEX_STAGE
Sphere main(float3 position : POSITION0, float2 uv : TEXCOORD0, float4 ambient : COLOR0)
{
    Sphere output = (Sphere)0;
    SetPosition(output.data, Project(float4(position, 1), 4), position);
    output.data.uv.xy = uv;
    output.ambient = ambient.rgb;
    // Both normalizations and intensity use the original four-component vectors.
    float4 forward = normalize(float4(position.xy, -position.z, 1));
    float4 up = normalize(float4(0, forward.z, -forward.y, forward.w));
    float4 right = float4(cross(up.xyz, forward.xyz), 0);
    float3 delta = c[48].xyz - position;
    float4 light = right * delta.x + up * delta.y + forward * delta.z;
    output.direction = normalize(light).xyz;
    output.data.color = float4(c[49].rgb * min(1, c[50].x / dot(light, light)), ambient.a);
    return output;
}
#else
float4 main(Sphere input) : SV_Target0
{
    float4 texel = baseTexture.Sample(baseSampler, input.data.uv.xy);
    float lighting = dot(texel.rgb - .5f, input.direction) + .5f;
    float fog = RadialFog(input.data.worldAndFog.xy, c[11].xy, c[12]);
    return FinalOutput(input.ambient + lighting * input.data.color.rgb, texel.a * input.data.color.a, fog);
}
#endif
