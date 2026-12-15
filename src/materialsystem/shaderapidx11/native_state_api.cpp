#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d11.h>
#include "native_device_base.h"
#include "native_device.h"
#include "native_textures.h"
#include "tier0/dbg.h"

namespace DX11
{
void NativeDeviceBase::BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t textureHandle )
{
    if ( IsDeactivated() ) return;
    if ( TrackLocalCubemap( sampler, textureHandle ) ) return;
    const HRESULT hr = UINT( sampler ) < RenderContext().TextureBindings().size()
        ? Textures().Bind( Context(), TextureStage::Pixel, UINT( sampler ), textureHandle, false )
        : E_INVALIDARG;
    if ( FAILED( hr ) )
    {
        RenderContext().MarkBindingFailed();
        Warning( "DX11: BindTexture sampler %d handle %d failed 0x%08lX.\n",
                 int( sampler ), textureHandle, static_cast<unsigned long>( hr ) );
        return;
    }
    Pipeline().OnBind( sampler, textureHandle );
    RenderContext().BindTexture( sampler, textureHandle );
}

void NativeDeviceBase::BindVertexTexture( VertexTextureSampler_t sampler, ShaderAPITextureHandle_t textureHandle )
{
    if ( IsDeactivated() ) return;
    const HRESULT hr = UINT( sampler ) < RenderContext().VertexTextureBindings().size()
        ? Textures().Bind( Context(), TextureStage::Vertex, UINT( sampler ), textureHandle, false )
        : E_INVALIDARG;
    if ( FAILED( hr ) )
    {
        RenderContext().MarkBindingFailed();
        Warning( "DX11: BindVertexTexture sampler %d handle %d failed 0x%08lX.\n",
                 int( sampler ), textureHandle, static_cast<unsigned long>( hr ) );
        return;
    }
    RenderContext().BindVertexTexture( sampler, textureHandle );
}

void NativeDeviceBase::SetRenderTarget( ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth )
{
    SetRenderTargetEx( 0, color, depth );
}

void NativeDeviceBase::SetRenderTargetEx( int target, ShaderAPITextureHandle_t color,
                                          ShaderAPITextureHandle_t depth )
{
    if ( IsDeactivated() ) return;
    if ( target < 0 || target >= D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT )
    {
        RenderContext().MarkTargetFailed( target );
        Warning( "DX11: SetRenderTargetEx target %d is outside D3D11 MRT range.\n", target );
        return;
    }

    if ( target != 0 ) depth = SHADER_RENDERTARGET_NONE;
    const HRESULT hr = Textures().SetTarget( Context(), UINT( target ), { color, false }, depth,
                                             BackBuffer(), BackBuffer( true ), DepthBuffer() );
    if ( FAILED( hr ) )
    {
        RenderContext().MarkTargetFailed( target );
        Warning( "DX11: SetRenderTargetEx target %d color %d depth %d failed 0x%08lX.\n",
                 target, color, depth, static_cast<unsigned long>( hr ) );
        return;
    }

    auto &state = RenderContext();
    state.UnbindTexture( color );
    state.UnbindTexture( depth );
    state.CommitTargetSlot( target, color, depth );

    // DX9 uses the last successful slot change for viewport limits, even
    // though only slot zero changes the actual depth surface.
    int width, height;
    GetBackBufferDimensions( width, height );
    if ( const auto *desc = Textures().Describe( depth == SHADER_RENDERTARGET_NONE ? color : depth ) )
    {
        width = int( desc->width );
        height = int( desc->height );
    }
    state.SetViewportLimits( color > 0 || depth > 0, width, height );
}

void NativeDeviceBase::SetViewports( int count, const ShaderViewport_t *viewports )
{
    if ( count != 1 || !viewports || viewports->m_nVersion != SHADER_VIEWPORT_VERSION )
    {
        RenderContext().MarkViewportFailed();
        Warning( "DX11: SetViewports requires one viewport of the supported version.\n" );
        return;
    }

    const auto &pass = RenderContext().PassState();
    int width = pass.viewportMaxWidth, height = pass.viewportMaxHeight;
    if ( !pass.textureViewport )
    {
        GetBackBufferDimensions( width, height );
        if ( m_mode.m_bResizing )
        {
            GetWindowSize( m_windowWidth, m_windowHeight );
            if ( m_windowWidth < width ) width = m_windowWidth;
            if ( m_windowHeight < height ) height = m_windowHeight;
        }
    }
    // D3DVIEWPORT9 dimensions are unsigned. Negative sizes select the limit.
    auto desired = *viewports;
    if ( width > 0 && UINT( desired.m_nWidth ) > UINT( width ) ) desired.m_nWidth = width;
    if ( height > 0 && UINT( desired.m_nHeight ) > UINT( height ) ) desired.m_nHeight = height;
    RenderContext().SetViewport( desired );
    if ( IsDeactivated() ) return;
    if ( desired.m_nWidth <= 0 || desired.m_nHeight <= 0 ||
         !( desired.m_flMinZ >= 0 && desired.m_flMinZ <= 1 &&
            desired.m_flMaxZ >= 0 && desired.m_flMaxZ <= 1 ) )
    {
        RenderContext().MarkViewportFailed();
        Warning( "DX11: invalid viewport %dx%d, depth [%g,%g].\n", desired.m_nWidth, desired.m_nHeight,
                 desired.m_flMinZ, desired.m_flMaxZ );
        return;
    }

    const D3D11_VIEWPORT viewport{
        float( desired.m_nTopLeftX ), float( desired.m_nTopLeftY ),
        float( desired.m_nWidth ), float( desired.m_nHeight ), desired.m_flMinZ, desired.m_flMaxZ
    };
    Context()->RSSetViewports( 1, &viewport );
}

int NativeDeviceBase::GetViewports( ShaderViewport_t *viewports, int max ) const
{
    if ( viewports && max > 0 ) *viewports = RenderContext().PassState().viewport;
    return 1;
}

void NativeDeviceBase::BeginPass( StateSnapshot_t snapshot )
{
    if ( IsDeactivated() ) return;
    RenderContext().BeginPass( snapshot );
    ApplyCommandFog();
}

void NativeDeviceBase::ClearSnapshots()
{
    m_failedPasses.clear();
    m_tracedPasses.clear();
    RenderContext().InvalidateAll();
    TakeSnapshot();
    if ( !IsDeactivated() ) ResetRenderState();
}
}
