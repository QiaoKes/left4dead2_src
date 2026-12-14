#include "model.hlsl"
#include "effect_filters.hlsli"

cbuffer Fixture : register(b10) { float4 shift; }

struct Pixel { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

float4 FogPS(Pixel p) : SV_Target
{
    float2 delta = float2(p.uv.x,0);
    float4 range = float4(.125,2,3,0);
    float radial = FogTransmission(delta,p.uv.y,.75,range);
    range.w = 1;
    return float4(radial,FogTransmission(delta,p.uv.y,.75,range),DecalVisibility(p.uv.x),1);
}

float4 BrdfPS(Pixel p) : SV_Target
{
    PbrSurface s = (PbrSurface)0;
    s.N = s.V = float3(0,0,1);
    s.NoV = 1;
    s.F0 = .04;
    s.diffuse = float3(.6,.4,.2);
    s.alpha2 = pow(.3 + .7*p.uv.y, 4);
    float c = p.uv.x;
    return float4(PbrResponse(s, float3(sqrt(1-c*c),0,c))*c, 1);
}

float4 PointPS(Pixel p) : SV_Target
{
    ModelLight light = (ModelLight)0;
    light.colorType = float4(4,2,1,1);
    light.positionRange = float4(0,0,2,4);
    light.attenuation.z = 1;
    light.cone.z = 1 - shift.z;
    float3 direction;
    float attenuation;
    if (!ModelLightSample(light, float3((p.uv-.5-shift.xy)*8,0), direction, attenuation)) return 0;
    return float4(ModelPointIrradiance(light, attenuation, direction.z),1);
}

float4 ParticlePS(Pixel p) : SV_Target
{
    float t = (p.uv.x - .125) / .75;
    return float4(ParticleIntersection(t,true,false), ParticleIntersection(t,true,true),
                  ParticleIntersection(t,false,false),1);
}

float4 RefractPS(Pixel p) : SV_Target
{
    float2 uv = ScreenDistortion(p.uv, float2(.125, -.0625), 64);
    float4 w = RefractionWeights(p.uv, float4(-1,1,1,-1), .01);
    return float4(uv, w.y+w.z, w.x+w.w);
}

float4 ShadowPS(Pixel p) : SV_Target
{
    float3 uvz = float3(p.uv.x + (p.uv.y - .5)/64, p.uv.y,.5);
    float4 settings = shift;
    float v = ProjectorVisibility(uvz, settings, true);
    return float4(v.xxx,ProjectorVisibility(uvz,settings,false));
}
