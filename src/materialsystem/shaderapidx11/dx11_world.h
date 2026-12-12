#pragma once

#include "dx11_mesh.h"
#include "dx11_projector.h"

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
};
static_assert( sizeof( WorldVertex ) == 32 );

struct WorldDraw
{
    const float *mvp; // row-major, mul(position, mvp)
    Projector projector;
    const float *model = nullptr;
    float tint[4] = { 1, 1, 1, 1 };
    float baseTransform[2][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 } };
    // DX9 CHardwareConfig::GetLightMapScaleFactor, LDR GammaToLinearFullRange(2).
    float lightmapScale = 4.59479342f;
    bool alphaTest = false;
    float alphaRef = 0.5f;
    bool translucent = false;
};

bool DrawLightmapped( const Texture &base, const Texture &lightmap, const WorldDraw &draw,
                      const WorldVertex *vertices, unsigned vertexCount,
                      const void *indices, unsigned indexCount, IndexFormat format = IndexFormat::UInt16 );
void ReleaseWorld();
}
