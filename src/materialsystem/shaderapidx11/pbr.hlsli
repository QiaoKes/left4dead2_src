// model.hlsl supplies pbr_common.hlsli to both model paths.

float3 PbrModelPointSource(PbrSurface s, ModelLight light, float3 L, float attenuation)
{
    if (!light.cone.z) return 0;
    float3 diffuse = PbrDirectDiffuseResponse(s.diffuse, s.F0, dot(s.V, PbrUnit(L + s.V)));
    return DynamicDiffuseSource(diffuse, ModelPointIrradiance(light, attenuation, dot(s.N, L)), 1);
}

SceneLightingOutput ShadePbrModel(ModelVaryings input)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    float3 n = PbrUnit(input.normal);
    if (pbrFlags & 1)
    {
        float3 map = PbrDecodeNormal(normalTexture.Sample(normalSampler, input.uv).xyz, pbrFlags);
        float3 T = input.tangent.xyz - n * dot(n, input.tangent.xyz);
        if (abs(input.tangent.w) > 0.5 && dot(T,T) > 1e-8 && dot(map,map) > 1e-6)
        {
            T = PbrUnit(T);
            float3 B = cross(n, T) * sign(input.tangent.w);
            n = PbrUnit(T * map.x + B * map.y + n * map.z);
        }
    }
    PbrSurface s = ReadPbrSurface(n, input.uv, input.color.rgb, input.worldPosition);
    if (projector.colorEnabled.w)
        output = PbrProjected(s, input.worldPosition);
    else
    {
        float3 n2 = s.N * s.N;
        float3 ambient = n2.x * ambientCube[s.N.x < 0 ? 1 : 0].rgb +
                         n2.y * ambientCube[s.N.y < 0 ? 3 : 2].rgb +
                         n2.z * ambientCube[s.N.z < 0 ? 5 : 4].rgb;
        IndirectLighting terms;
        float3 rgb = PbrIndirect(s, input.baked, ambient, 1.0.xxx, terms);
        float3 bounce = 0;
        for (uint i = 0; i < lightCount; ++i)
        {
            float3 L;
            float attenuation;
            if (ModelLightSample(lights[i], input.worldPosition, L, attenuation))
            {
                rgb += lights[i].colorType.rgb * (attenuation * saturate(dot(s.N, L))) * PbrResponse(s, L);
                bounce += PbrModelPointSource(s, lights[i], L, attenuation);
            }
        }
        float4 scene = float4(min(SceneFog(rgb, input.worldPosition), 65504.0), 1);
        float transmission = SceneTransmission(input.worldPosition);
        output = PackSceneLighting(scene, PackSceneSurface(s.N, s.roughness, 3), min(bounce, 65504.0), terms, s.ao,
                                   transmission, (pbrFlags & 4) != 0);
    }
    return output;
}

float4 ModelPbrPS(ModelVaryings input) : SV_Target
{
    return ShadePbrModel(input).scene;
}

SceneLightingOutput ModelPbrScenePS(ModelVaryings input)
{
    return ShadePbrModel(input);
}
