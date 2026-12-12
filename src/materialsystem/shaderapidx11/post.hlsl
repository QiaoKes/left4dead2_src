// All sampling and compositing is linear. Do not gamma-correct the output:
// the flip-chain's sRGB view performs that conversion, including for PostCopyPS.
Texture2D<float4> source : register(t0);
Texture2D<float> exposure : register(t1);
Texture2D<float4> bloom : register(t2);
SamplerState linearClamp : register(s0);

cbuffer PostSettings : register(b0)
{
    float2 blurStep;
    float deltaTime;
    float bloomScale;
    float exposureScale;
    float3 padding;
};

struct PostVertex
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

PostVertex PostVS(uint id : SV_VertexID)
{
    PostVertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

float4 PostCopyPS(PostVertex v) : SV_Target
{
    return source.Load(int3(v.position.xy, 0));
}

static const float3 luminanceWeights = float3(0.2126, 0.7152, 0.0722);

// Four bilinear samples per destination pixel. Quarter-resolution bloom uses
// the same footprint as a 4x4 box. Metering samples the entire picture.
float3 Downsample(float2 uv, float2 offset)
{
    return 0.25 * (source.SampleLevel(linearClamp, uv + offset, 0).rgb
                 + source.SampleLevel(linearClamp, uv - offset, 0).rgb
                 + source.SampleLevel(linearClamp, uv + float2(-offset.x, offset.y), 0).rgb
                 + source.SampleLevel(linearClamp, uv + float2(offset.x, -offset.y), 0).rgb);
}

float PostReducePS(PostVertex v) : SV_Target
{
    float3 rgb = Downsample(v.uv, 0.25 * float2(ddx(v.uv.x), ddy(v.uv.y)));
    // Mip filtering averages the logarithms, giving the geometric mean.
    return log2(clamp(dot(rgb, luminanceWeights), 0.001, 65504.0));
}

float PostExposurePS() : SV_Target
{
    uint w, h, levels;
    source.GetDimensions(0, w, h, levels);
    float average = exp2(source.Load(int3(0, 0, levels - 1)).r);
    float target = clamp(0.18 / average, 0.5, 2.0);
    float previous = exposure.Load(int3(0, 0, 0));
    float rate = target < previous ? 3.0 : 1.5;
    return lerp(previous, target, 1.0 - exp(-deltaTime * rate));
}

float4 PostBloomPS(PostVertex v) : SV_Target
{
    float3 rgb = Downsample(v.uv, 0.25 * float2(ddx(v.uv.x), ddy(v.uv.y)));
    rgb *= exposure.Load(int3(0, 0, 0)) * exposureScale;
    float luminance = dot(rgb, luminanceWeights);
    return float4(rgb * saturate(1.0 - 0.8 / max(luminance, 0.001)), 0);
}

float4 PostBlurPS(PostVertex v) : SV_Target
{
    // Nine-tap separable Gaussian, pairing neighboring taps with linear filtering.
    float3 color = source.SampleLevel(linearClamp, v.uv, 0).rgb * 0.22702703;
    color += 0.31621622 * (source.SampleLevel(linearClamp, v.uv + blurStep * 1.38461538, 0).rgb
                         + source.SampleLevel(linearClamp, v.uv - blurStep * 1.38461538, 0).rgb);
    color += 0.07027027 * (source.SampleLevel(linearClamp, v.uv + blurStep * 3.23076923, 0).rgb
                         + source.SampleLevel(linearClamp, v.uv - blurStep * 3.23076923, 0).rgb);
    return float4(color, 0);
}

float4 PostCompositePS(PostVertex v) : SV_Target
{
    float4 scene = source.Load(int3(v.position.xy, 0));
    float3 rgb = max(scene.rgb, 0) * (exposure.Load(int3(0, 0, 0)) * exposureScale);
    if (bloomScale > 0)
        rgb += bloom.SampleLevel(linearClamp, v.uv, 0).rgb * bloomScale;

    // Unit slope through the midtones. Compress only the high end using the
    // same factor in every channel to keep the hue of bright lights.
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    float excess = max(peak - 0.65, 0);
    float compressed = 0.65 + excess / (1.0 + excess / 0.35);
    return float4(rgb * min(1.0, compressed / max(peak, 0.0001)), scene.a);
}
