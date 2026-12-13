cbuffer SceneEnvironment : register(b3)
{
    float4 sceneEye;
    float4 fogColorDensity;
    float4 fogRange; // start, reciprocal span, surface height, underwater mode
};
float FogTransmission(float2 eyeDelta, float worldZ, float maxDensity, float4 range)
{
    // L4D's CalcRadialFogFactorNonFixedFunction ignores elevation. BlendPixelFog
    // squares the capped range factor, while water uses height below the shore.
    float radial = length(eyeDelta);
    float factor = min(maxDensity, saturate((radial - range.x) * range.y));
    float amount = range.w > 0 ? saturate((range.z - worldZ - 2) * range.y)
                               : factor * factor;
    return 1 - amount;
}

// DecalModulate uses the unsquared fog factor and fades to MOD2X neutral.
// See stdshaders/decalmodulate_ps2x.fxc. Spritecard MOD2X is a separate path.
float DecalVisibility(float fogFactor)
{
    float clear = 1 - saturate((fogFactor - 0.1) / 0.7);
    return clear * clear * clear * clear;
}

float SceneTransmission(float3 worldPosition)
{
    return FogTransmission(worldPosition.xy - sceneEye.xy, worldPosition.z, fogColorDensity.a, fogRange);
}

float3 SceneFog(float3 rgb, float3 worldPosition)
{
    return lerp(fogColorDensity.rgb, rgb, SceneTransmission(worldPosition));
}
