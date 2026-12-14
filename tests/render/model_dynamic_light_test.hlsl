#include "model.hlsl"

RWBuffer<float4> output : register(u0);

[numthreads(1, 1, 1)]
void main()
{
    ModelLight light = (ModelLight)0;
    light.colorType = float4(8, 4, 2, 1);
    light.positionRange = float4(0, 0, 2, 8);
    light.attenuation.z = 1;
    float3 direct = 0, spec = 0;
    float3 front = float3(0, 0, 1);
    // Same shape, color and attenuation as a runtime point, but no source tag.
    float3 localLight = ModelLighting(light, 0, front, front, 5, spec, direct);
    output[0] = float4(direct, 0);
    output[1] = float4(localLight, 0);

    light.cone.z = 1;
    localLight = ModelLighting(light, 0, front, front, 5, spec, direct);
    output[2] = float4(localLight, 0);
    output[3] = float4(DynamicDiffuseSource(float3(0.5, 0.5, 1), direct, 1), 0);
    output[4] = float4(ModelPointIrradiance(light, 1, -0.5), 0);
    direct = 0;
    localLight = ModelLighting(light, float3(0, 0, -9), front, front, 5, spec, direct);
    output[5] = float4(direct, 0);

    PbrSurface s = (PbrSurface)0;
    s.N = s.V = front;
    s.diffuse = 0.5;
    s.F0 = 0.04;
    output[6] = float4(PbrModelPointSource(s, light, front, 0.25), 0);
    s.diffuse = 0;
    output[7] = float4(PbrModelPointSource(s, light, front, 0.25), 0);
    s.diffuse = 1;
    light.cone.z = 0;
    output[8] = float4(PbrModelPointSource(s, light, front, 0.25), 0);
    // Neutral XY must remain neutral on a linear view. Fallback still recovers
    // the 0.5 sRGB code from a texel that was sampled through an sRGB view.
    output[9] = float4(ModelDataChannels(0.5.xxx, 2) * 2 - 1, 0, 0);
    output[10] = float4(ModelDataChannels(0.21404114.xxx, 1), 0, 0);
    output[11] = float4(ModelDataChannels(float3(0.2, 0.8, 0), 2), 0, 0);
    output[12] = float4(PhongProbeWeight(float3(1, .5, .25), .5, .5, 8), 0);
    output[13] = float4(PhongProbeWeight(1, 0, 1, 1), 0);
    output[14] = float4(PhongRoughness(30), PhongRoughness(510), PhongRoughness(1) > .65, 0);
    output[15] = float4(InfectedChannels(float3(.2, .8, .5), 1u, 1u), 0);
    output[16] = float4(InfectedChannels(.21404114.xxx, 1u, 2u), 0);
    output[17] = float4(ModelMappedNormal(front, float4(0, 0, 1, 1), float2(1, 0)), 0);
    output[18] = float4(ModelMappedNormal(front, float4(1, 0, 0, -1), float2(0, 1)), 0);
    float signOfFrame;
    float3x3 scale = float3x3(2, 0, 0, 0, 1, 0, 0, 0, 1);
    float3 corrected = SkinNormal(scale, float3(1, 1, 0), signOfFrame);
    output[19] = float4(corrected.xy, signOfFrame, 0);
    scale[0][0] = -2;
    corrected = SkinNormal(scale, float3(1, 1, 0), signOfFrame);
    output[20] = float4(corrected.xy, signOfFrame, 0);
    output[21] = float4(SkinNormal((float3x3)0, front, signOfFrame), 0);
    IndirectLighting terms = SplitIndirectLighting(1, .5, 0, 0, 0);
    terms.reflectionWeight = PhongProbeWeight(1, 1, 1, 1);
    terms.reflection = .25 * 16 * terms.reflectionWeight;
    SceneLightingOutput scene = PackSceneLighting(1, 0, 0, terms, 1, .5, true);
    output[22] = float4(scene.reflection.r, scene.reflectionWeight.r, scene.ambient.r, 0);
    output[23] = float4(IndirectLightingDelta(scene.ambient, scene.receiver, scene.reflection,
                                             scene.reflectionWeight, 1, 0, 2, 1), 0);
    float2 uv = EyeProjection(float3(10, 20, 30), float4(0, 1, 0, -19.75), float4(0, 0, 1, -29.25));
    output[24] = float4(uv, SceneStaticReceiver(2), 0);
    output[25] = float4(EyeIrisUV(uv, 0, .5), SceneStaticReceiver(3), 0);
    output[26] = float4(EyeIrisUV(.5.xx, 0, 1), EyeIrisUV(float2(.7,.5), 0, 1).x, 0);
    bool hit;
    float3 gaze = EyeSurface(float3(0, 0, 1), front, -front, 0, .5, hit);
    output[27] = float4(gaze.x, gaze.z, hit, 0);
    gaze = EyeSurface(float3(1, 0, 1), front, -front, 0, .5, hit);
    output[28] = float4(gaze.x, gaze.z, hit, 0);
    float3x3 rowModel = float3x3(0, 2, 0, -1, 0, 0, 0, 0, 1);
    corrected = SkinNormal(transpose(rowModel), float3(1, 1, 0), signOfFrame);
    output[29] = float4(corrected.xy, signOfFrame, 0);
}
