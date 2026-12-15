#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>
#include "shaderapi/ishadershadow.h"
#include "shaderapi/ishaderapi.h"
#include "shaderapi/shareddefs.h"
#include "native_pipeline.h"

namespace DX11
{
// Source-side state captured before D3D11 objects are selected. This type has
// no Windows or D3D11 dependency and is the semantic boundary for the backend.
struct SourcePassState
{
    StateSnapshot_t snapshot = -1;
    int passIndex = 0;
    int passCount = 0;
    ShaderAPITextureHandle_t color = SHADER_RENDERTARGET_BACKBUFFER;
    ShaderAPITextureHandle_t depth = SHADER_RENDERTARGET_DEPTHBUFFER;
    ShaderViewport_t viewport;
    bool bindingFailed = false;
    bool textureViewport = false;
    int viewportMaxWidth = 0, viewportMaxHeight = 0;
    bool scissorEnabled = false;
    int scissorLeft = 0, scissorTop = 0, scissorRight = 0, scissorBottom = 0;
    SourcePassState() { viewport.Init(); }
};

struct SourceProgram
{
    std::string name;
    int staticIndex = 0;
    auto operator<=>( const SourceProgram & ) const = default;
};

struct SourceBlend
{
    ShaderBlendFactor_t src = SHADER_BLEND_ZERO, dst = SHADER_BLEND_ZERO;
    ShaderBlendOp_t op = SHADER_BLEND_OP_ADD;
    auto operator<=>( const SourceBlend & ) const = default;
};

struct SourceSnapshot
{
    SourceProgram vertexProgram, pixelProgram;
    VertexFormat_t vertexUsage = 0;
    uint32_t samplerMask = 0, srgbReadMask = 0, shadowFilterMask = 0;
    SourceBlend colorBlend, alphaBlend;
    ShaderDepthFunc_t depthFunc = SHADER_DEPTHFUNC_NEAREROREQUAL;
    ShaderAlphaFunc_t alphaFunc = SHADER_ALPHAFUNC_GEQUAL;
    int alphaRef = 178;
    PolygonOffsetMode_t offset = SHADER_POLYOFFSET_DISABLE;
    ShaderPolyMode_t fill = SHADER_POLYMODE_FILL;
    ShaderFogMode_t fog = SHADER_FOGMODE_DISABLED;
    bool vertexFog = false, disableFogGamma = false;
    bool translucent = false, separateAlpha = false, alphaTested = false;
    bool depthWrite = true, depthTest = true, cull = true;
    bool colorWrite = true, alphaWrite = false, srgbWrite = false, alphaToCoverage = false;
    auto operator<=>( const SourceSnapshot & ) const = default;
};

struct SourceMeshDraw
{
    uint32_t primitiveType = 0;
    int vertexBase = 0;
    int primitiveFirstIndex = 0;
    int vertexCount = 0;
    int indexCount = 0;
    int instanceCount = 1;
};

class SourceRenderContext final
{
public:
    static constexpr int MaxConstantRegisters = 256;
    SourceRenderContext() { Reset(); }
    SourceRenderContext( const SourceRenderContext & ) = delete;
    SourceRenderContext &operator=( const SourceRenderContext & ) = delete;

    void Reset();
    void ResetDynamicState( bool full );
    PipelineState &Pipeline() { return m_pipeline; }
    const PipelineState &Pipeline() const { return m_pipeline; }
    void InvalidateAll();
    bool IsInvalidated() const { return m_invalidated; }
    uint32_t Generation() const { return m_generation; }

    SourceSnapshot &Shadow() { return m_shadow; }
    void SetProgram( bool vertex, const char *name, int index );
    StateSnapshot_t TakeSnapshot();
    int CompareSnapshots( StateSnapshot_t lhs, StateSnapshot_t rhs ) const;
    void SetVertexIndex( int index ) { m_vertexIndex = index; }
    void SetPixelIndex( int index ) { m_pixelIndex = index; }
    int VertexIndex() const { return m_vertexIndex; }
    int PixelIndex() const { return m_pixelIndex; }
    StateSnapshot_t CreateSnapshot( const SourceSnapshot &snapshot );
    const SourceSnapshot *FindSnapshot( StateSnapshot_t id ) const;
    void SetSnapshot( StateSnapshot_t id );
    StateSnapshot_t CurrentSnapshot() const { return m_pass.snapshot; }

    void BeginPass( StateSnapshot_t snapshot );
    void EndPass();
    void MarkBindingFailed() { m_transientFailure = m_pass.bindingFailed = true; }
    void MarkTargetFailed( int slot );
    void MarkViewportFailed();
    bool OutputBindingFailed() const { return m_failedTargets || m_viewportFailed; }
    void CommitTargetSlot( int slot, ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth );
    bool InPass() const { return m_inPass; }
    const SourcePassState &PassState() const { return m_pass; }

    void SetRenderTarget( ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth );
    void UnbindTexture( ShaderAPITextureHandle_t texture );
    void SetViewportLimits( bool texture, int width, int height )
    {
        m_pass.textureViewport = texture;
        m_pass.viewportMaxWidth = width;
        m_pass.viewportMaxHeight = height;
    }
    void SetViewport( const ShaderViewport_t &viewport );
    void SetScissorRect( int left, int top, int right, int bottom, bool enable );
    void BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t texture );
    ShaderAPITextureHandle_t BoundTexture( Sampler_t sampler ) const;
    void BindVertexTexture( VertexTextureSampler_t sampler, ShaderAPITextureHandle_t texture );
    ShaderAPITextureHandle_t BoundVertexTexture( VertexTextureSampler_t sampler ) const;
    const std::array<ShaderAPITextureHandle_t, SHADER_SAMPLER_COUNT> &TextureBindings() const { return m_textures; }
    const std::array<ShaderAPITextureHandle_t, 4> &VertexTextureBindings() const { return m_vertexTextures; }
    void SetMeshDraw( const SourceMeshDraw &draw ) { m_mesh = draw; }
    const SourceMeshDraw &MeshDraw() const { return m_mesh; }
    void SetPassIndex( int index, int count );

    bool SetVertexConstants( int first, const float *values, int count );
    bool SetPixelConstants( int first, const float *values, int count );
    const std::array<float, 4> &VertexConstant( int index ) const { return m_vertexConstants[index]; }
    const std::array<float, 4> &PixelConstant( int index ) const { return m_pixelConstants[index]; }
    const auto &VertexRegisters() const { return m_vertexConstants; }
    const auto &PixelRegisters() const { return m_pixelConstants; }
    bool VertexConstantsDirty() const { return m_vertexConstantsDirty; }
    bool PixelConstantsDirty() const { return m_pixelConstantsDirty; }
    void ClearConstantDirtyFlags() { m_vertexConstantsDirty = m_pixelConstantsDirty = false; }
    void ClearProgramReferences();
    void PurgePrograms();

private:
    void RefreshFailure() { m_pass.bindingFailed = m_transientFailure || OutputBindingFailed(); }
    int Intern( bool vertex, SourceProgram &program );
    uint32_t m_failedTargets = 0;
    bool m_viewportFailed = false, m_transientFailure = false;
    uint32_t m_generation = 1;
    bool m_invalidated = true;
    bool m_inPass = false;
    PipelineState m_pipeline;
    SourcePassState m_pass;
    SourceMeshDraw m_mesh;
    int m_vertexIndex = -1, m_pixelIndex = 0;
    SourceSnapshot m_shadow;
    std::map<SourceSnapshot, StateSnapshot_t> m_ids;
    // Map keys have stable addresses across insertions, including nested
    // material initialization while a draw still references a snapshot.
    struct SnapshotEntry
    {
        const SourceSnapshot *state;
        int vertex, pixel;
    };
    std::vector<SnapshotEntry> m_snapshots;
    struct ProgramTable
    {
        struct Handle { int id; bool used; uint64_t order; };
        std::map<SourceProgram, Handle> ids;
        std::vector<int> available;
        uint64_t serial = 0;
    };
    ProgramTable m_vertexPrograms, m_pixelPrograms;
    std::array<ShaderAPITextureHandle_t, SHADER_SAMPLER_COUNT> m_textures{};
    std::array<ShaderAPITextureHandle_t, 4> m_vertexTextures{};
    std::array<std::array<float, 4>, MaxConstantRegisters> m_vertexConstants{};
    std::array<std::array<float, 4>, MaxConstantRegisters> m_pixelConstants{};
    bool m_vertexConstantsDirty = false;
    bool m_pixelConstantsDirty = false;
};
}
