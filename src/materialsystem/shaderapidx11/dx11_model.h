#pragma once
#include "dx11_mesh.h"
#include "dx11_pbr.h"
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
    float tangent[4] = {}; // Studio tangent S and handedness.
};
static_assert( sizeof( ModelVertex ) == 64 );

struct WoundProjection
{
    float center[4], side[4], up[4], forward[4], uvScaleBias[4], atlas[4];
};

struct ModelSurface
{
    float phong[4] = { 1, 1, 1, 0 }; // tint and boost
    float exponents[4] = { 5, 5, 5, 5 };
    float fresnel[4] = { 0, 0.5f, 1, 1 };
    float options[4]{}; // normal encoding, base alpha mask, burn strength, wound threshold
    WoundProjection wounds[2]{};
    float probeScale = 0, probeLastMip = 0;
    unsigned linearMasks = 0; // bit 0: Infected base, bit 1: detail, bit 2: wounds
    unsigned enhanced = 0;
};

struct ModelEye
{
    float u[4]{}, v[4]{}, origin[3]{};
    unsigned mode = 0; // 1: Eyes, 2: EyeRefract
    float dilation = .5f, parallax = .25f, bump = 1, gloss = 1;
    float occlusion[3] = { .33f, .33f, .33f };
    unsigned maps = 0; // cornea, socket AO, reflection, glint
    float glintU[4]{}, glintV[4]{};
    float radius = 0;
    unsigned clipSphere = 0;
    float padding[2]{};
};
static_assert( sizeof( ModelEye ) == 128 );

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
    const Texture *normal = nullptr, *wound = nullptr, *burn = nullptr;
    const Texture *exponentMap = nullptr, *phongProbe = nullptr;
    ModelSurface surface;
    ModelEye eye;
    const Texture *iris = nullptr, *cornea = nullptr, *socket = nullptr, *reflection = nullptr, *glint = nullptr;
    float sheetGradient[4]{};
    float bloodColor[4] = { 1, 0, 0, 0 };
    float maskDetail[4] = { 0, 1, 4, 0 };
    unsigned instances = 1;
    bool glow = false, ignoreDepth = false;
    bool halfLambert = false;
    bool translucent = false;
    bool alphaTest = false;
    float alphaRef = 0.5f;
    PbrDraw pbr;

    bool AllowsPhongProbe( bool hasWoundData, bool selfIllum ) const
    {
        return !selfIllum && !projector.Active() && !pbr.base && surface.phong[3] > 0 &&
               ( normal || surface.options[1] != 0 ) && AllowsPbr( hasWoundData, selfIllum );
    }

    // Shader type, material validation and the depth pass are checked by the
    // submitter. An invalid wound atlas must still keep its actor on ModelPS.
    bool AllowsPbr( bool hasWoundData, bool selfIllum ) const
    {
        if ( eye.mode || glow || translucent || alphaTest || hasWoundData || wound || burn ||
             gradient || bloodColor[3] != 0 || surface.options[2] != 0 || surface.options[3] != 0 )
            return false;
        return !skinned || ( instances == 1 && !selfIllum );
    }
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
