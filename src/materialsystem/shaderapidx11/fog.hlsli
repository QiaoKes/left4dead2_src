cbuffer SceneEnvironment : register(b3)
{
    float4 sceneEye;
    float4 fogColorDensity;
    float4 fogRange; // start, reciprocal span, surface height, underwater mode
};
float3 SceneFog(float3 rgb, float3 worldPosition)
{
    // L4D's CalcRadialFogFactorNonFixedFunction ignores elevation. BlendPixelFog
    // squares the capped range factor, while water uses height below the shore.
    float radial = distance(worldPosition.xy, sceneEye.xy);
    float factor = min(fogColorDensity.a, saturate((radial - fogRange.x) * fogRange.y));
    float amount = fogRange.w > 0 ? saturate((fogRange.z - worldPosition.z - 2) * fogRange.y)
                                  : factor * factor;
    return lerp(rgb, fogColorDensity.rgb, amount);
}
