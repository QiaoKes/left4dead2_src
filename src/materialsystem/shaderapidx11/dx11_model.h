#pragma once
#include "dx11_mesh.h"
#include "dx11_projector.h"

class Vector4D;
struct LightDesc_t;
class Vector;

namespace DX11
{
class Texture;
constexpr unsigned ModelBoneLimit = 128; // MAXSTUDIOBONES

// Uncompressed studio stream. Source stores two weights and derives the third.
// Bone IDs are strip-local hardware palette slots, not MDL skeleton indices.
struct ModelVertex
{
    float position[3], normal[3], uv[2];
    float weights[2] = { 1, 0 };
    unsigned char bones[4] = {};
    unsigned color = ~0u; // RGBA8, linear modulation
};
static_assert( sizeof( ModelVertex ) == 48 );

struct ModelDraw
{
    const float *model;          // Row-vector 4x4, ignored for skinned strips.
    const float *viewProjection; // World to clip space, row-vector 4x4.
    bool skinned = false;
    const float (*instanceBones)[12] = nullptr;
    const Vector *ambient = nullptr;
    const LightDesc_t *lights = nullptr;
    int lightCount = 0;
    StaticStream *colors = nullptr;
    unsigned colorStride = 0, colorOffset = 0;
    Projector projector;
    float tint[4] = { 1, 1, 1, 1 };
    const Texture *gradient = nullptr;
    const Texture *detail = nullptr;
    float sheetGradient[4]{};
    float bloodColor[4] = { 1, 0, 0, 0 };
    float maskDetail[4] = { 0, 1, 4, 0 };
    bool halfLambert = false;
    bool translucent = false;
    bool alphaTest = false;
    float alphaRef = 0.5f;
};

// LoadBoneMatrix supplies Source matrix3x4_t rows, already in world space.
void SetModelBone( int slot, const float *poseToWorld );
void SetModelAmbient( const Vector4D *cube );
void SetModelLights( int count, const LightDesc_t *lights );
bool DrawModel( const Texture &base, const ModelDraw &draw, const ModelVertex *vertices,
                unsigned vertexCount, const void *indices, unsigned indexCount,
                IndexFormat format = IndexFormat::UInt16 );
void ReleaseModels();
}
