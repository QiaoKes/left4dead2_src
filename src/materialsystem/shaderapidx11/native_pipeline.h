#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <optional>
#include "shaderapi/ishaderapi.h"

namespace DX11
{
struct SourceSampler
{
    ShaderTexFilterMode_t minification = SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
    ShaderTexFilterMode_t magnification = SHADER_TEXFILTERMODE_LINEAR;
    std::array<ShaderTexWrapMode_t, 3> wrap{ SHADER_TEXWRAPMODE_CLAMP, SHADER_TEXWRAPMODE_CLAMP, SHADER_TEXWRAPMODE_CLAMP };
    int priority = 0;
};

struct PipelineState
{
    std::unordered_map<int, SourceSampler> textures;
    std::array<bool, SHADER_SAMPLER_COUNT> point{};
    std::array<unsigned char, 4> clearColor{ 0, 0, 0, 255 };
    std::optional<bool> colorWrite, alphaWrite, depthWrite;
    std::optional<ShaderRasterState_t> raster;
    ShaderStencilState_t stencil;
    ShaderShadeMode_t shade = SHADER_SMOOTH;
    MaterialCullMode_t cull = MATERIAL_CULLMODE_CCW;
    unsigned unusedFlags = 0, unusedTexCoords = 0;
    bool flip = false, equal = false, linear = false, alphaCoverage = false;
    bool clearingQuad = false;
    unsigned pixelTextures = 0;
    float shadowSlope = 16.0f, shadowBias = 0.00008f;
    int anisotropy = 4;

    void OnBind( Sampler_t sampler, int ) { point[sampler] = false; }
    const SourceSampler &Sampler( int handle ) const
    {
        static const SourceSampler defaults;
        const auto it = textures.find( handle );
        return it == textures.end() ? defaults : it->second;
    }
};

void ReleasePipeline();
void ClearProgramReferences();
void PurgePrograms();
void ReleaseQueries();
}
