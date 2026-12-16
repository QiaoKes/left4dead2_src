#pragma once

#include "native_input.h"
#include "native_render_context.h"

namespace DX11
{
// Constructed on the stack for one RenderPass only. Within that loop the
// snapshot, targets, viewport, blend and rasterizer are fixed. Instance
// commands write float registers and may rebind a cubemap. They never issue
// a blit, replace texture storage or change output bindings.
struct PassBindings
{
    bool first = true;
    bool programs = true, fixed = true, samplers = true, views = true;
    UINT comparisonMask = 0;
    LayoutKey layout{};

    void Select( const SourceRenderContext &state, const LayoutKey &key, const ShaderStencilState_t &stencil )
    {
        programs = first || layout != key || vertex != state.VertexIndex() || pixel != state.PixelIndex();
        fixed = first || stencil.m_bEnable != last.m_bEnable || stencil.m_FailOp != last.m_FailOp ||
                stencil.m_ZFailOp != last.m_ZFailOp || stencil.m_PassOp != last.m_PassOp ||
                stencil.m_CompareFunc != last.m_CompareFunc || stencil.m_nReferenceValue != last.m_nReferenceValue ||
                stencil.m_nTestMask != last.m_nTestMask || stencil.m_nWriteMask != last.m_nWriteMask;
        views = programs || textures != state.TextureBindings() || vertexTextures != state.VertexTextureBindings();
        samplers = views || point != state.Pipeline().point;

        if ( programs )
        {
            vertex = state.VertexIndex();
            pixel = state.PixelIndex();
            layout = key;
            comparisonMask = 0;
        }
        if ( fixed ) last = stencil;
        if ( views )
        {
            textures = state.TextureBindings();
            vertexTextures = state.VertexTextureBindings();
        }
        if ( samplers ) point = state.Pipeline().point;
    }

private:
    int vertex = 0, pixel = 0;
    ShaderStencilState_t last{};
    std::array<ShaderAPITextureHandle_t, SHADER_SAMPLER_COUNT> textures{};
    std::array<ShaderAPITextureHandle_t, 4> vertexTextures{};
    std::array<bool, SHADER_SAMPLER_COUNT> point{};
};
}
