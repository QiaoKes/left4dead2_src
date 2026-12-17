// 491f7e1 phong_vs20.fxc and phong_ps20b.fxc, PC ordinary and additive passes.
// The PS includes common_fog_ps_fxc.h which forces pixel fog for PS20b/30.
#define MODEL_PHONG 1
#define MODEL_BUMP 1
#define SOURCE_FLEX 1
#ifndef VERTEX_STAGE
#define DOPIXELFOG 1
#if defined(OFFLINE_COMBOS)
// Mixed radix weights from the generated phong_ps20b.inc / phong_ps30.inc.
#include "combo_index.hlsli"
#undef NUM_LIGHTS
#undef HALFLAMBERT
#undef WRITEWATERFOGTODESTALPHA
#undef SELFILLUMFRESNEL
#undef DETAIL_BLEND_MODE
#undef BLENDTINTBYBASEALPHA
#undef SHINYBLOOD
#undef WORLD_NORMAL
#define PHONG_LIGHT_COUNT ((packedCombo / 2u) % 5u)
#define HALFLAMBERT ((packedCombo / 20u) & 1u)
#define WRITEWATERFOGTODESTALPHA (packedCombo & 1u)
#define SELFILLUMFRESNEL ((packedCombo / 160u) & 1u)
#define PHONG_DETAIL_MODE ((packedCombo / 2560u) % 7u)
#if SOURCE_PS30
#define BLENDTINTBYBASEALPHA ((packedCombo / 215040u) & 1u)
#define SHINYBLOOD ((packedCombo / 430080u) & 1u)
#define WORLD_NORMAL ((packedCombo / 860160u) & 1u)
#else
// PS20b omits the WOUNDED digit. Its three flashlight filter values
// start at 35840, so all following weights are half the PS30 values.
#undef WOUNDED
#define WOUNDED 0
#define BLENDTINTBYBASEALPHA ((packedCombo / 107520u) & 1u)
#define SHINYBLOOD ((packedCombo / 215040u) & 1u)
#define WORLD_NORMAL 0
#endif
#else
#ifndef NUM_LIGHTS
#define NUM_LIGHTS 0
#endif
#ifndef HALFLAMBERT
#define HALFLAMBERT 0
#endif
#ifndef WRITEWATERFOGTODESTALPHA
#define WRITEWATERFOGTODESTALPHA 0
#endif
#ifndef SELFILLUMFRESNEL
#define SELFILLUMFRESNEL 0
#endif
#define PHONG_DETAIL_MODE DETAIL_BLEND_MODE
#ifndef DETAIL_BLEND_MODE
#define DETAIL_BLEND_MODE 0
#endif
#ifndef BLENDTINTBYBASEALPHA
#define BLENDTINTBYBASEALPHA 0
#endif
#ifndef SHINYBLOOD
#define SHINYBLOOD 0
#endif
#ifndef WORLD_NORMAL
#define WORLD_NORMAL 0
#endif
#endif
#endif
#include "source.hlsli"
#include "model_light.hlsli"

#ifdef VERTEX_STAGE
Varyings main(VertexInput input)
{
    Varyings result = (Varyings)0;
    BoneRows rows = ModelRows(input);
    float3 world = SkinnedPosition(input, rows);
    SetPosition(result, Project(float4(world, 1), 8), world);
    result.uv = float4(TransformUV(input.uv, 48), TransformUV(input.uv, 52));
    result.worldNormal = WorldNormal(input, rows);
#if COMPRESSED_VERTS
    float3 tangent = DecodeDirection(float2(input.normal.zw));
    float signT = input.normal.w < 128u ? -1.0f : 1.0f;
#else
    float3 tangent = input.tangent.xyz;
    float signT = input.tangent.w;
#endif
    tangent = TransformDirection(tangent + input.flexNormal * c[13].x, rows);
    result.worldTangent = float4(tangent, signT);
    result.binormalWrinkle.xyz = normalize(cross(result.worldNormal, tangent) * signT);
    result.binormalWrinkle.w = input.flexPosition.w * c[13].y;
    result.attenuation = ModelAttenuation(world);
    result.color.x = dot(c[56].xyz, world - c[2].xyz);
    return result;
}
#else
#include "detail.hlsli"
Texture2D<float4> normalMap : register(t3);
SamplerState normalSampler : register(s3);
Texture2D<float4> exponentMap : register(t7);
SamplerState exponentSampler : register(s7);
TextureCube<float4> environment : register(t8);
SamplerState environmentSampler : register(s8);
Texture2D<float4> wrinkles : register(t9);
SamplerState wrinkleSampler : register(s9);
Texture2D<float4> damageMap : register(t10);
SamplerState damageSampler : register(s10);
Texture2D<float4> detailTexture : register(t13);
SamplerState detailSampler : register(s13);
Texture2D<float4> illumination : register(t14);
SamplerState illuminationSampler : register(s14);
Texture2D<float4> occlusion : register(t15);
SamplerState occlusionSampler : register(s15);

float4 main(Varyings input) : SV_Target0
{
    float2 uv = input.uv.xy;
#if WOUNDED
    float2 damage = 1.0f - damageMap.Sample(damageSampler, uv).ga - c[44].x;
    clip(damage.x);
#endif
    float4 base = baseTexture.Sample(baseSampler, uv);
    float4 normalTexel = normalMap.Sample(normalSampler, uv);
#if WRINKLEMAP
    base.rgb = lerp(base.rgb, wrinkles.Sample(wrinkleSampler, uv).rgb, saturate(-input.binormalWrinkle.w));
#endif
#if DETAILTEXTURE
    float4 detail = detailTexture.Sample(detailSampler, input.uv.zw);
    base = CombineDetail(base, detail, c[0].w);
#endif
#if WOUNDED
    base.rgb *= lerp(1.0f, c[45].rgb, smoothstep(0.2f, 0.1f, damage.y));
#endif
    float3 local = normalTexel.rgb * 2.0f - 1.0f;
    float3 n = normalize(input.worldTangent.xyz * local.x + input.binormalWrinkle.xyz * local.y +
                         input.worldNormal * local.z);
    if (WORLD_NORMAL != 0) return float4(n, input.color.x);
    float3 eye = normalize(c[11].xyz - input.worldAndFog.xyz);
    float lum = dot(base.rgb, float3(0.3f, 0.59f, 0.11f));
    float exponent = c[10].z;
    float mask = lerp(lerp(normalTexel.a, base.a, c[27].x), lum, c[10].y);
    if (SHINYBLOOD != 0)
    {
        mask = saturate(base.r - base.g * 1.1f);
        exponent *= pow(0.5f + saturate(1.0f - lum), c[27].x);
    }
    float fresnel = ModelFresnel(n, eye, SHINYBLOOD != 0 ? mask : 1.0f);
    float2 controls = exponentMap.Sample(exponentSampler, uv).rg;
    if (exponent == 0.0f) exponent = 1.0f - controls.x + 150.0f * controls.x;
    float3 tint = c[26].r < 0.0f ? lerp(1.0f, base.rgb, controls.y) : c[26].rgb;
    float3 diffuse, specular;
    ModelLights(input, n, eye, exponent, diffuse, specular);
    specular *= c[19].w * tint * fresnel;
    if (SHINYBLOOD == 0) specular *= mask;
    diffuse *= BLENDTINTBYBASEALPHA != 0 ? lerp(1.0f, c[1].rgb, base.a) : c[1].rgb;
    diffuse *= base.rgb;
#if SELFILLUM
    float3 glow = lerp(base.aaa, illumination.Sample(illuminationSampler, uv).rgb, c[10].w);
    float3 emission = c[0].rgb * base.rgb;
    if (SELFILLUMFRESNEL != 0)
    {
        // PSREG_SELFILLUM_SCALE_BIAS_EXP uses the vertex normal before bump mapping.
        float facing = saturate(dot(normalize(input.worldNormal), eye));
        glow *= saturate(pow(facing, c[3].z) * c[3].x + c[3].y);
        emission *= c[3].w;
    }
    diffuse = max(0.0f, lerp(diffuse, emission, glow));
#endif
    // common_ps_fxc.h TextureCombinePostLighting applies after self illumination
    // and before adding reflections and multiplying screen-space occlusion.
#if DETAILTEXTURE
    if (PHONG_DETAIL_MODE == 5)
        diffuse += c[0].w * detail.rgb;
    else if (PHONG_DETAIL_MODE == 6)
    {
        float factor = c[0].w;
        if (factor > 0.5f)
            diffuse += saturate((detail.rgb - (1.0f - factor)) / factor);
        else
            diffuse += 4.0f * factor * max(0.0f, detail.rgb - 0.5f);
    }
#endif
#if CUBEMAP
    float3 reflection = 2.0f * dot(n, eye) * n - dot(n, n) * eye;
    float3 env = c[30].z * environment.Sample(environmentSampler, reflection).rgb * c[2].rgb;
    float envMask = lerp(base.a, SELFILLUMFRESNEL != 0 ? c[27].w : mask, c[2].w);
    specular += lerp(env, env * fresnel, c[10].x) * lerp(envMask, 1.0f - envMask, c[27].w);
#endif
    float3 result = specular + diffuse;
#if SOURCE_PS30
    result *= lerp(1.0f, occlusion.Sample(occlusionSampler, ModelScreenUV(input.position.xy)).r, c[11].w);
#endif
    float alpha = c[1].a;
    if (WRITEWATERFOGTODESTALPHA != 0)
        alpha = WaterAlpha(c[12].y, input.worldAndFog.z, c[27].y);
    else if (SHINYBLOOD == 0)
    {
        float weight = 1.0f - c[27].x;
#if SELFILLUM
        weight *= c[10].w;
#endif
        alpha *= lerp(1.0f, base.a, weight);
    }
    return FinalOutput(result, alpha, FogFactor(input, c[11].xy, c[12]));
}
#endif
