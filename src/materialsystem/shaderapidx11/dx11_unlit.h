#pragma once
#include "shaderapi/ishaderpreview.h"
#include "dx11_backend.h"

namespace DX11
{
class Texture;
struct Vertex;
// Numeric IDs match EffectPS. The non-effect path keeps the small UI shaders.
enum class UnlitEffect : unsigned { Plain, DualTexture, Particle, Modulate, Shadow, Refract, Water, SkyRGBS, Sky, Rope, FogBlocker, Decal, Count };
struct UVTransform
{
    float rows[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
};
// UI and world submissions share the unlit path. Matrices are row-major.
struct UnlitDraw
{
    const float *mvp;
    float tint[4] = { 1, 1, 1, 1 };
    bool translucent = false;
    bool additive = false;
    bool alphaTest = false;
    float alphaRef = 0.5f;
    DepthMode depth = DepthMode::Disabled;
    const ClipRect *clip = nullptr;
    UnlitEffect effect = UnlitEffect::Plain;
    const Texture *secondary = nullptr;
    UVTransform baseUV, secondaryUV;
    float refractAmount = 0;
    float reflectAmount = 0;
    float reflectBlend = 1;
    float reflectTint[3] = { 1, 1, 1 };
    float waterFog[4] = {}; // linear color, reciprocal range
    float waterFogStart = 0, waterLightScale = 0;
    float flow[4]{}; // reciprocal world/normal UV scales, strength, elapsed time
    float flowScroll[4]{}; // interval, scroll distance, noise scale, noise present
    float featherDistance = 0;
    float addBaseTexture2 = 0, addSelf = 0, particleFog = 0;
    bool addOverBlend = false, blendFrames = false;
    unsigned particleFlags = 0; // dual sequence, max-luma 1/2, then two blend mode bits
    float projectionZ[2] = {};
    bool linearNormal = false;
    bool bindLinearNormal = false, linearFlow = false, linearNoise = false;
    bool filterEdges = false;
    bool inverseFade = false;
    bool noFresnel = false;
    const float *decalModel = nullptr;
};
bool DrawUnlit( const Texture &texture, const UnlitDraw &draw, const Vertex *vertices,
                unsigned vertexCount, const unsigned short *indices, unsigned indexCount );
bool DrawOcclusionProxy( const UnlitDraw &draw, const Vertex *vertices, unsigned vertexCount,
                         const unsigned short *indices, unsigned indexCount );

IShaderPreview *Preview();
void ReleasePreview();
}
