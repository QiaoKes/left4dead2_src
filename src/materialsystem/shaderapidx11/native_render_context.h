#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <vector>
#include "shaderapi/ishaderapi.h"
#include "shaderapi/shareddefs.h"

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
    bool textureViewport = false;
    int viewportMaxWidth = 0, viewportMaxHeight = 0;
    bool scissorEnabled = false;
    int scissorLeft = 0, scissorTop = 0, scissorRight = 0, scissorBottom = 0;
    SourcePassState() { viewport.Init(); }
};

struct SourceSnapshot
{
    uint32_t generation = 0;
    uint32_t vertexProgram = 0;
    uint32_t pixelProgram = 0;
    uint32_t vertexInput = 0;
    uint32_t samplerMask = 0;
    uint32_t blendState = 0;
    uint32_t depthStencilState = 0;
    uint32_t rasterizerState = 0;
    uint32_t staticFlags = 0;
    uint64_t vertexUsage = 0;
    uint64_t vertexFormat = 0;
    bool translucent = false;
    bool alphaTested = false;
    bool depthWrite = true;
    bool usesVertexAndPixelShaders = false;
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

    void Reset();
    void InvalidateAll();
    bool IsInvalidated() const { return m_invalidated; }
    uint32_t Generation() const { return m_generation; }

    StateSnapshot_t CreateSnapshot( const SourceSnapshot &snapshot );
    const SourceSnapshot *FindSnapshot( StateSnapshot_t id ) const;
    void SetSnapshot( StateSnapshot_t id );
    StateSnapshot_t CurrentSnapshot() const { return m_pass.snapshot; }

    void BeginPass( StateSnapshot_t snapshot );
    void EndPass();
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
    bool VertexConstantsDirty() const { return m_vertexConstantsDirty; }
    bool PixelConstantsDirty() const { return m_pixelConstantsDirty; }
    void ClearConstantDirtyFlags() { m_vertexConstantsDirty = m_pixelConstantsDirty = false; }

private:
    uint32_t m_generation = 1;
    bool m_invalidated = true;
    bool m_inPass = false;
    SourcePassState m_pass;
    SourceMeshDraw m_mesh;
    std::vector<SourceSnapshot> m_snapshots;
    std::array<ShaderAPITextureHandle_t, SHADER_SAMPLER_COUNT> m_textures{};
    std::array<ShaderAPITextureHandle_t, 4> m_vertexTextures{};
    std::array<std::array<float, 4>, MaxConstantRegisters> m_vertexConstants{};
    std::array<std::array<float, 4>, MaxConstantRegisters> m_pixelConstants{};
    bool m_vertexConstantsDirty = false;
    bool m_pixelConstantsDirty = false;
};
}
