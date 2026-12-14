#pragma once

#include "dx11_mesh.h"
#include "dx11_pbr.h"
#include "dx11_projector.h"
#include "materialsystem/dx11_world_uv.h"

namespace DX11
{
class Texture;

// BSP base UVs and packed page UVs come from Source's world mesh builder.
// Use white when the material does not request vertex modulation.
struct WorldVertex
{
    float position[3];
    float uv[2];
    float lightmapUV[2];
    unsigned color = 0xffffffffu;
    float bumpUV[2]{}; // Source TEXCOORD2.x is the distance between adjacent lightmap lobes.
};
static_assert( sizeof( WorldVertex ) == 40 );

struct WorldDraw
{
    const float *mvp; // row-major, mul(position, mvp)
    Projector projector;
    const float *model = nullptr;
    float tint[4] = { 1, 1, 1, 1 };
    float baseTransform[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    float bumpTransform[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    float blendTransform[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    float maskTransform[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    const Texture *second = nullptr, *bump = nullptr, *bump2 = nullptr, *blend = nullptr;
    const Texture *environment = nullptr, *mask = nullptr;
    const Texture *detail = nullptr;
    float detailTintBlend[4] = { 1, 1, 1, 1 };
    float detailScale = 4.f;
    float reflectionTint[3] = { 1, 1, 1 };
    float envTint[3] = { 1, 1, 1 };
    float fresnel = 1.f, ssBumpScale = 1.f;
    bool ssBump = false, linearBump = false, linearBump2 = false;
    bool baseAlphaMask = false, normalAlphaMask = false, vertexAlpha = false;
    // DX9 CHardwareConfig::GetLightMapScaleFactor, LDR GammaToLinearFullRange(2).
    const Texture *dynamicLight = nullptr;
    float lightmapScale = 4.59479342f;
    bool alphaTest = false;
    float alphaRef = 0.5f;
    bool translucent = false;
    bool staticReceiver = false;
    bool maskedBlend = false, flatLightmap = false;
    bool noEnvFirst = false, noEnvSecond = false;
    bool legacyProbe = false, scaledProbe = false;
    PbrDraw pbr;
};

bool DrawLightmapped( const Texture &base, const Texture &lightmap, const WorldDraw &draw,
                      const WorldVertex *vertices, unsigned vertexCount,
                      const void *indices, unsigned indexCount, IndexFormat format = IndexFormat::UInt16 );
void ReleaseWorld();
}
