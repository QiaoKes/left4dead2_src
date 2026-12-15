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
    RenderContext().BindTexture( sampler, textureHandle );
    if ( Ready() )
    {
        const HRESULT hr = Textures().Bind( Context(), TextureStage::Pixel, UINT( sampler ), textureHandle, false );
        if ( FAILED( hr ) )
            Warning( "DX11: BindTexture sampler %d handle %d failed 0x%08lX.\n",
                     int( sampler ), textureHandle, static_cast<unsigned long>( hr ) );
    }
}

void NativeDeviceBase::BindVertexTexture( VertexTextureSampler_t sampler, ShaderAPITextureHandle_t textureHandle )
{
    RenderContext().BindVertexTexture( sampler, textureHandle );
    if ( Ready() )
    {
        const HRESULT hr = Textures().Bind( Context(), TextureStage::Vertex, UINT( sampler ), textureHandle, false );
        if ( FAILED( hr ) )
            Warning( "DX11: BindVertexTexture sampler %d handle %d failed 0x%08lX.\n",
                     int( sampler ), textureHandle, static_cast<unsigned long>( hr ) );
    }
}

void NativeDeviceBase::SetRenderTarget( ShaderAPITextureHandle_t color, ShaderAPITextureHandle_t depth )
{
    RenderContext().SetRenderTarget( color, depth );
    if ( Ready() )
    {
        TargetBindings requested;
        requested.Set( 0, { color == SHADER_RENDERTARGET_BACKBUFFER ? -1 : color, false }, depth );
        const HRESULT hr = Textures().CommitTargets( Context(), requested, BackBuffer(), BackBuffer( true ), DepthBuffer() );
        if ( FAILED( hr ) )
            Warning( "DX11: SetRenderTarget color %d depth %d failed 0x%08lX.\n",
                     color, depth, static_cast<unsigned long>( hr ) );
    }
}

void NativeDeviceBase::SetRenderTargetEx( int target, ShaderAPITextureHandle_t color,
                                          ShaderAPITextureHandle_t depth )
{
    if ( target < 0 || target >= D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT )
    {
        Warning( "DX11: SetRenderTargetEx target %d is outside D3D11 MRT range.\n", target );
        return;
    }
    RenderContext().SetRenderTarget( color, depth );
    if ( Ready() )
    {
        TargetBindings requested = Textures().CurrentTargets( Context() );
        requested.Set( UINT( target ), { color == SHADER_RENDERTARGET_BACKBUFFER ? -1 : color, false }, depth );
        const HRESULT hr = Textures().CommitTargets( Context(), requested, BackBuffer(), BackBuffer( true ), DepthBuffer() );
        if ( FAILED( hr ) )
            Warning( "DX11: SetRenderTargetEx target %d failed 0x%08lX.\n",
                     target, static_cast<unsigned long>( hr ) );
    }
}

void NativeDeviceBase::SetViewports( int count, const ShaderViewport_t *viewports )
{
    if ( count != 1 || !viewports )
    {
        Warning( "DX11: only one viewport is supported by the initial native path.\n" );
        return;
    }
    RenderContext().SetViewport( viewports[0] );
    if ( Ready() )
    {
        D3D11_VIEWPORT viewport{};
        viewport.TopLeftX = float( viewports[0].m_nTopLeftX );
        viewport.TopLeftY = float( viewports[0].m_nTopLeftY );
        viewport.Width = float( viewports[0].m_nWidth );
        viewport.Height = float( viewports[0].m_nHeight );
        viewport.MinDepth = viewports[0].m_flMinZ;
        viewport.MaxDepth = viewports[0].m_flMaxZ;
        Context()->RSSetViewports( 1, &viewport );
    }
}

int NativeDeviceBase::GetViewports( ShaderViewport_t *viewports, int max ) const
{
    if ( !viewports || max <= 0 ) return 0;
    viewports[0] = RenderContext().PassState().viewport;
    return 1;
}

void NativeDeviceBase::BeginPass( StateSnapshot_t snapshot )
{
    RenderContext().BeginPass( snapshot );
}

void NativeDeviceBase::RenderPass( const unsigned char *, int pass, int passCount )
{
    RenderContext().SetPassIndex( pass, passCount );
    if ( !RenderContext().InPass() )
        Warning( "DX11: RenderPass received an invalid snapshot.\n" );
}

void NativeDeviceBase::ClearSnapshots()
{
    RenderContext().InvalidateAll();
}
}
