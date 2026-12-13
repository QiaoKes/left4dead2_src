// The game owns the full-frame silhouette, two quarter-size targets and stencil mask.
Texture2D source : register(t0);
SamplerState linearSampler : register(s0);
cbuffer GlowParams : register(b0) { float stage, strength, exponent, padding; };
float4 GlowPS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    uint width, height;
    source.GetDimensions(width, height);
    float2 texel = rcp(float2(width, height));
    float3 rgb;
    if (stage == 0)
    {
        float2 d = texel * float2(1, -1);
        rgb = (source.Sample(linearSampler, uv + texel).rgb + source.Sample(linearSampler, uv - texel).rgb +
               source.Sample(linearSampler, uv + d).rgb + source.Sample(linearSampler, uv - d).rgb) * 0.25;
    }
    else if (stage < 3)
    {
        float2 d = stage == 1 ? float2(texel.x, 0) : float2(0, texel.y);
        rgb = source.Sample(linearSampler, uv).rgb * 0.227027;
        rgb += (source.Sample(linearSampler, uv + 1.384615*d).rgb + source.Sample(linearSampler, uv - 1.384615*d).rgb) * 0.316216;
        rgb += (source.Sample(linearSampler, uv + 3.230769*d).rgb + source.Sample(linearSampler, uv - 3.230769*d).rgb) * 0.070270;
        return float4(rgb * strength, 1);
    }
    else rgb = source.Sample(linearSampler, uv).rgb;
    return float4(pow(max(rgb, 0), max(exponent, 0.01)) * strength, 1);
}
