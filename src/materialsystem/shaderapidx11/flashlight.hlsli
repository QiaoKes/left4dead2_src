struct ProjectorData
{
    row_major float4x4 worldToTexture;
    float4 originRange;
    float4 attenuation;
    float4 colorEnabled;
};

Texture2D projectedTexture : register(t6);
SamplerState projectedSampler : register(s6);

float3 ProjectedLight(ProjectorData light, float3 position, float3 normal)
{
    float4 coord = mul(light.worldToTexture, float4(position, 1));
    float3 uvz = coord.xyz / max(coord.w, 1e-6);
    clip(coord.w - 1e-6);
    clip(min(uvz, 1.0 - uvz));
    float3 delta = light.originRange.xyz - position;
    float d2 = max(dot(delta, delta), 1e-6);
    float invDistance = rsqrt(d2);
    float falloff = saturate(dot(light.attenuation.xyz, float3(1, invDistance, rcp(d2))));
    float fade = saturate((1.0 - sqrt(d2) / light.originRange.w) * 2.5);
    float diffuse = saturate(dot(normal, delta * invDistance));
    float3 color = projectedTexture.SampleLevel(projectedSampler, uvz.xy, 0).rgb;
    return color * light.colorEnabled.rgb * (falloff * fade * diffuse);
}
