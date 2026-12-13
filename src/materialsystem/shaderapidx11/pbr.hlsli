// Opaque VertexLitGeneric v1. All lighting and probe samples are linear HDR.
cbuffer PbrMaterial : register(b2)
{
    float pbrRoughness;
    float pbrMetallic;
    uint pbrFlags;
    float pbrEnvScale;
};
Texture2D<float4> pbrOrm : register(t11);
SamplerState pbrOrmSampler : register(s11);
TextureCube<float4> pbrEnvironment : register(t12);
SamplerState pbrEnvironmentSampler : register(s12);
Texture2D<float2> pbrBrdf : register(t13);
SamplerState pbrBrdfSampler : register(s13);

struct PbrSurface
{
    float3 N, V, diffuse, F0;
    float NoV, roughness, alpha2, ao;
};

float3 PbrUnit(float3 value)
{
    return value * rsqrt(max(dot(value, value), 1e-12));
}

PbrSurface ReadPbrSurface(ModelVaryings input)
{
    PbrSurface s;
    s.N = PbrUnit(input.normal);
    if (pbrFlags & 1)
    {
        // Unlike the legacy normal path this is a linear, three-channel SRV.
        float3 map = normalTexture.Sample(normalSampler, input.uv).xyz * 2 - 1;
        float3 T = input.tangent.xyz - s.N * dot(s.N, input.tangent.xyz);
        if (abs(input.tangent.w) > 0.5 && dot(T,T) > 1e-8 && dot(map,map) > 1e-6)
        {
            T = PbrUnit(T);
            float3 B = cross(s.N, T) * sign(input.tangent.w);
            s.N = PbrUnit(T * map.x + B * map.y + s.N * map.z);
        }
    }
    float3 orm = float3(1, pbrRoughness, pbrMetallic);
    if (pbrFlags & 2)
        orm = pbrOrm.Sample(pbrOrmSampler, input.uv).rgb;
    orm = saturate(orm);
    s.ao = orm.r;
    s.roughness = orm.g;
    // Limit the direct specular spike at zero roughness, without shifting LUT UVs.
    float alpha = max(orm.g * orm.g, 0.002);
    s.alpha2 = alpha * alpha;
    float3 base = saturate(baseTexture.Sample(baseSampler, input.uv).rgb * input.color.rgb);
    s.diffuse = base * (1 - orm.b);
    s.F0 = lerp(0.04.xxx, base, orm.b);
    s.V = PbrUnit(sceneEye.xyz - input.worldPosition);
    s.NoV = max(saturate(dot(s.N, s.V)), 1e-4);
    return s;
}

// Returns pi * BRDF. Source lights are scaled for albedo * light * N.L,
// so this preserves their diffuse units and scales the GGX term consistently.
float3 PbrResponse(PbrSurface s, float3 L)
{
    float NoL = saturate(dot(s.N, L));
    if (NoL <= 0) return 0;
    float3 H = PbrUnit(L + s.V);
    float NoH = saturate(dot(s.N, H));
    float VoH = saturate(dot(s.V, H));
    float3 F = s.F0 + (1 - s.F0) * pow(1 - VoH, 5);
    float d = 1 - NoH * NoH + NoH * NoH * s.alpha2;
    float piD = s.alpha2 / max(d * d, 1e-12);
    // Height-correlated Smith visibility, including the 1 / (4 NoL NoV) factor.
    float gv = NoL * sqrt(s.NoV * s.NoV * (1 - s.alpha2) + s.alpha2);
    float gl = s.NoV * sqrt(NoL * NoL * (1 - s.alpha2) + s.alpha2);
    float visibility = 0.5 / max(gv + gl, 1e-6);
    return (1 - F) * s.diffuse + F * (piD * visibility);
}

float3 PbrIndirect(PbrSurface s, float3 baked, out IndirectLighting terms)
{
    float3 n2 = s.N * s.N;
    float3 irradiance = baked + n2.x * ambientCube[s.N.x < 0 ? 1 : 0].rgb +
                        n2.y * ambientCube[s.N.y < 0 ? 3 : 2].rgb +
                        n2.z * ambientCube[s.N.z < 0 ? 5 : 4].rgb;
    float3 specularWeight = s.F0;
    float3 specular = 0;
    float3 probe = 0;
    if (pbrFlags & 4)
    {
        // Existing Source probes have conventional mips, not offline GGX mips.
        uint width, height, levels;
        pbrEnvironment.GetDimensions(0, width, height, levels);
        float lod = s.roughness * (max(levels, 1u) - 1);
        probe = pbrEnvironment.SampleLevel(pbrEnvironmentSampler, reflect(-s.V, s.N), lod).rgb;
        float2 ab = pbrBrdf.SampleLevel(pbrBrdfSampler, float2(s.NoV, s.roughness), 0);
        specularWeight = saturate(s.F0 * ab.x + ab.y);
        specular = probe * pbrEnvScale * specularWeight;
    }
    float3 ambient = n2.x * ambientCube[s.N.x < 0 ? 1 : 0].rgb +
                     n2.y * ambientCube[s.N.y < 0 ? 3 : 2].rgb +
                     n2.z * ambientCube[s.N.z < 0 ? 5 : 4].rgb;
    terms = SplitIndirectLighting(s.diffuse, ambient, specularWeight, probe, (pbrFlags & 4) ? pbrEnvScale : 0);
    return ((1 - specularWeight) * s.diffuse * irradiance + specular) * s.ao;
}

SceneLightingOutput ShadePbrModel(ModelVaryings input)
{
    SceneLightingOutput output = (SceneLightingOutput)0;
    PbrSurface s = ReadPbrSurface(input);
    if (projector.colorEnabled.w)
    {
        // ProjectedLight includes N.L, cookie, attenuation and the PCF shadow.
        float3 L = PbrUnit(projector.originRange.xyz - input.worldPosition);
        float3 light = ProjectedLight(projector, input.worldPosition, s.N);
        float3 direct = light * PbrResponse(s, L);
        // The base pass already supplied the fog color. Attenuate only this light.
        float3 transmission = SceneFog(1.0.xxx, input.worldPosition) - SceneFog(0.0.xxx, input.worldPosition);
        // Mirror-like highlights may exceed the finite range of the FP16 scene.
        float4 scene = float4(min(direct * transmission, 65504.0), 1);
        float3 diffuse = PbrDirectDiffuseResponse(s.diffuse, s.F0, dot(s.V, PbrUnit(L + s.V)));
        output = PackProjectedLighting(scene, DynamicDiffuseSource(diffuse, light, 1));
    }
    else
    {
        IndirectLighting terms;
        float3 rgb = PbrIndirect(s, input.baked, terms);
        for (uint i = 0; i < lightCount; ++i)
        {
            float3 L;
            float attenuation;
            if (ModelLightSample(lights[i], input.worldPosition, L, attenuation))
                rgb += lights[i].colorType.rgb * (attenuation * saturate(dot(s.N, L))) * PbrResponse(s, L);
        }
        float4 scene = float4(min(SceneFog(rgb, input.worldPosition), 65504.0), 1);
        float transmission = SceneFog(1, input.worldPosition).r - SceneFog(0, input.worldPosition).r;
        output = PackSceneLighting(scene, PackSceneSurface(s.N, s.roughness, 3), 0, terms, s.ao,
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
