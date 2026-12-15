// Source PC clears, copies and screenshot entry points, 491f7e1 shaderapidx8.cpp:
// 10043-10335,12038-12279,12397-12726,13671-13693.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_textures.h"
#include "native_device_base.h"
#include "native_device.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/ishaderutil.h"
#include "mathlib/mathlib.h"
#include <climits>
#include <utility>

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
{
const CopyRect *Rectangle( const Rect_t *src, CopyRect &storage )
{
    if ( !src ) return nullptr;
    storage = { src->x, src->y, src->width, src->height };
    return &storage;
}

int Distance( int first, int last )
{
    const auto delta = int64_t( last ) - first;
    return delta > 0 && delta <= INT_MAX ? int( delta ) : 0;
}

BufferClear ClearStateFor( const SourcePassState &pass, CopyRect &scissor )
{
    BufferClear clear;
    const auto &v = pass.viewport;
    clear.viewport = { v.m_nTopLeftX, v.m_nTopLeftY, v.m_nWidth, v.m_nHeight };
    if ( pass.scissorEnabled )
    {
        scissor = { pass.scissorLeft, pass.scissorTop, Distance( pass.scissorLeft, pass.scissorRight ),
                    Distance( pass.scissorTop, pass.scissorBottom ) };
        clear.scissor = &scissor;
    }
    return clear;
}

void ClearQuad( PipelineState &state, bool color, bool alpha, bool depth )
{
    auto rgba = state.clearColor;
    if ( !color && !alpha && !depth ) rgba = {};
    else if ( state.linear )
        for ( int i = 0; i < 3; ++i ) rgba[i] = static_cast<unsigned char>( GammaToLinear( rgba[i] * ( 1.f / 255.f ) ) * 255.f );
    // Match D3DRS_CLIPPLANEENABLE=0 during the MaterialSystem callback.
    const bool prior = std::exchange( state.clearingQuad, true );
    g_pShaderUtil->DrawClearBufferQuad( rgba[0], rgba[1], rgba[2], rgba[3], color, alpha, depth );
    state.clearingQuad = prior;
}

void Report( const char *operation, HRESULT hr )
{
    if ( FAILED( hr ) ) Warning( "DX11: %s failed 0x%08lX.\n", operation, hr );
}
}

void NativeDeviceBase::ClearColor3ub( unsigned char r, unsigned char g, unsigned char b )
{
    ClearColor4ub( r, g, b, 255 );
}

void NativeDeviceBase::ClearColor4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a )
{
    Pipeline().clearColor = { r, g, b, a };
}

void NativeDeviceBase::ClearBuffers( bool color, bool depth, bool stencil, int, int )
{
    if ( RenderContext().OutputBindingFailed() || IsDeactivated() || g_pShaderUtil->GetConfig().m_bSuppressRendering ) return;
    // Both DX9 Clear forms clip to the committed viewport. The supplied
    // target dimensions only selected the implicit or explicit rectangle.
    CopyRect scissor;
    auto state = ClearStateFor( RenderContext().PassState(), scissor );
    state.rgba = Pipeline().clearColor;
    state.linearFramebuffer = Pipeline().linear;
    state.color = color;
    state.depth = depth;
    state.stencil = stencil && StencilBufferBits() > 0;
    state.reverseDepth = g_pShaderUtil->GetConfig().bReverseDepth;
    Report( "ClearBuffers", Textures().ClearBuffers( Context(), state ) );
}

void NativeDeviceBase::ClearStencilBufferRectangle( int left, int top, int right, int bottom, int value )
{
    if ( RenderContext().OutputBindingFailed() || IsDeactivated() ) return;
    CopyRect scissor;
    const auto state = ClearStateFor( RenderContext().PassState(), scissor );
    const CopyRect rect{ left, top, Distance( left, right ), Distance( top, bottom ) };
    Report( "ClearStencilBufferRectangle", Textures().ClearStencilRectangle( Context(), state, rect, UINT8( value ) ) );
}

void NativeDeviceBase::ClearBuffersObeyStencil( bool color, bool depth )
{
    ClearBuffersObeyStencilEx( color, color, depth );
}

void NativeDeviceBase::ClearBuffersObeyStencilEx( bool color, bool alpha, bool depth )
{
    if ( !RenderContext().OutputBindingFailed() && !IsDeactivated() && ( color || alpha || depth ) ) ClearQuad( Pipeline(), color, alpha, depth );
}

void NativeDeviceBase::PerformFullScreenStencilOperation()
{
    if ( !RenderContext().OutputBindingFailed() && !IsDeactivated() ) ClearQuad( Pipeline(), false, false, false );
}

void NativeDeviceBase::CopyRenderTargetToTexture( int handle )
{
    CopyRenderTargetToTextureEx( handle, 0 );
}

void NativeDeviceBase::CopyRenderTargetToTextureEx( int handle, int slot, Rect_t *src, Rect_t *dst )
{
    if ( RenderContext().OutputBindingFailed() || IsDeactivated() || !IsTexture( handle ) ) return;
    CopyRect source, destination;
    Report( "CopyRenderTargetToTextureEx", Textures().CopyTargetToTexture( Context(), UINT( slot ), handle,
            Rectangle( src, source ), Rectangle( dst, destination ) ) );
}

void NativeDeviceBase::CopyTextureToRenderTargetEx( int slot, int handle, Rect_t *src, Rect_t *dst )
{
    if ( RenderContext().OutputBindingFailed() || IsDeactivated() || !IsTexture( handle ) ) return;
    CopyRect source, destination;
    Report( "CopyTextureToRenderTargetEx", Textures().CopyTextureToTarget( Context(), UINT( slot ), handle,
            Rectangle( src, source ), Rectangle( dst, destination ) ) );
}

void NativeDeviceBase::ReadPixels( int x, int y, int width, int height, unsigned char *data, ImageFormat format )
{
    Rect_t rect{ x, y, width, height };
    ReadPixels( &rect, &rect, data, format, 0 );
}

void NativeDeviceBase::ReadPixels( Rect_t *src, Rect_t *dst, unsigned char *data, ImageFormat format, int stride )
{
    if ( RenderContext().OutputBindingFailed() || IsDeactivated() ) return;
    Rect_t full{ 0, 0, m_windowWidth, m_windowHeight };
    if ( !src ) src = &full;
    if ( !dst ) dst = src;
    // DX9 locks the destination rectangle before copying to the caller.
    // Destination x/y address the temporary surface, never the user pointer.
    const CopyRect from{ src->x, src->y, src->width, src->height };
    Report( "ReadPixels", Textures().ReadPixels( Context(), from, dst->width, dst->height, data, format, stride ) );
}
}
