#pragma once

#include <d3d11.h>
#include "native_render_context.h"

namespace DX11
{
inline D3D11_BLEND Factor( ShaderBlendFactor_t factor, bool alpha )
{
    switch ( factor )
    {
    case SHADER_BLEND_ZERO: return D3D11_BLEND_ZERO;
    case SHADER_BLEND_ONE: return D3D11_BLEND_ONE;
    case SHADER_BLEND_SRC_ALPHA: return D3D11_BLEND_SRC_ALPHA;
    case SHADER_BLEND_ONE_MINUS_SRC_ALPHA: return D3D11_BLEND_INV_SRC_ALPHA;
    case SHADER_BLEND_DST_ALPHA: return D3D11_BLEND_DEST_ALPHA;
    case SHADER_BLEND_ONE_MINUS_DST_ALPHA: return D3D11_BLEND_INV_DEST_ALPHA;
    case SHADER_BLEND_SRC_ALPHA_SATURATE: return alpha ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA_SAT;
    case SHADER_BLEND_SRC_COLOR: return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
    case SHADER_BLEND_ONE_MINUS_SRC_COLOR: return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case SHADER_BLEND_DST_COLOR: return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
    case SHADER_BLEND_ONE_MINUS_DST_COLOR: return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    }
    return D3D11_BLEND_ZERO;
}

inline D3D11_COMPARISON_FUNC DepthComparison( ShaderDepthFunc_t func, bool reverse )
{
    if ( reverse )
    {
        switch ( func )
        {
        case SHADER_DEPTHFUNC_NEARER: return D3D11_COMPARISON_GREATER;
        case SHADER_DEPTHFUNC_FARTHER: return D3D11_COMPARISON_LESS;
        case SHADER_DEPTHFUNC_NEAREROREQUAL: return D3D11_COMPARISON_GREATER_EQUAL;
        case SHADER_DEPTHFUNC_FARTHEROREQUAL: return D3D11_COMPARISON_LESS_EQUAL;
        default: break;
        }
    }
    return static_cast<D3D11_COMPARISON_FUNC>( int( func ) + 1 );
}

inline D3D11_BLEND_DESC BlendDesc( const SourceSnapshot &snapshot, const PipelineState &dynamic )
{
    D3D11_BLEND_DESC blend{};
    auto &target = blend.RenderTarget[0];
    const auto &rgb = snapshot.colorBlend;
    const auto &alpha = snapshot.separateAlpha ? snapshot.alphaBlend : rgb;
    target.RenderTargetWriteMask = ( dynamic.colorWrite.value_or( snapshot.colorWrite ) ? 7 : 0 ) |
                                   ( dynamic.alphaWrite.value_or( snapshot.alphaWrite ) ? 8 : 0 );
    target.BlendEnable = snapshot.translucent;
    target.SrcBlend = Factor( rgb.src, false );
    target.DestBlend = Factor( rgb.dst, false );
    target.BlendOp = static_cast<D3D11_BLEND_OP>( int( rgb.op ) + 1 );
    target.SrcBlendAlpha = Factor( alpha.src, true );
    target.DestBlendAlpha = Factor( alpha.dst, true );
    target.BlendOpAlpha = static_cast<D3D11_BLEND_OP>( int( alpha.op ) + 1 );
    blend.AlphaToCoverageEnable = dynamic.alphaCoverage || snapshot.alphaToCoverage;
    return blend;
}

inline D3D11_DEPTH_STENCIL_DESC DepthStencilDesc( const SourceSnapshot &snapshot, const PipelineState &dynamic,
                                                 const ShaderStencilState_t &stencil, bool reverse )
{
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = dynamic.depthWrite.has_value() || snapshot.depthTest;
    depth.DepthWriteMask = dynamic.depthWrite.value_or( snapshot.depthWrite ) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = dynamic.equal ? D3D11_COMPARISON_EQUAL :
                      DepthComparison( snapshot.depthFunc, reverse );
    depth.StencilEnable = stencil.m_bEnable;
    depth.StencilReadMask = UINT8( stencil.m_nTestMask );
    depth.StencilWriteMask = UINT8( stencil.m_nWriteMask );
    depth.FrontFace = { static_cast<D3D11_STENCIL_OP>( stencil.m_FailOp ),
                        static_cast<D3D11_STENCIL_OP>( stencil.m_ZFailOp ),
                        static_cast<D3D11_STENCIL_OP>( stencil.m_PassOp ),
                        static_cast<D3D11_COMPARISON_FUNC>( stencil.m_CompareFunc ) };
    depth.BackFace = depth.FrontFace;
    return depth;
}
}
