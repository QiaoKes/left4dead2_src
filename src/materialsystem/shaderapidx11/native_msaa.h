#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <utility>
#include "native_resource_trace.h"

namespace DX11
{
inline bool SupportsSamples( ID3D11Device *device, int samples )
{
    if ( samples == 0 || samples == 1 ) return true;
    if ( !device || ( samples != 2 && samples != 4 && samples != 8 ) ) return false;
    auto supports = [&]( DXGI_FORMAT format, UINT required ) {
        UINT flags = 0, levels = 0;
        return SUCCEEDED( device->CheckFormatSupport( format, &flags ) ) && ( flags & required ) == required &&
            SUCCEEDED( device->CheckMultisampleQualityLevels( format, samples, &levels ) ) && levels > 0;
    };
    constexpr UINT color = D3D11_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET | D3D11_FORMAT_SUPPORT_BLENDABLE;
    return supports( DXGI_FORMAT_B8G8R8A8_UNORM, color | D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE ) &&
           supports( DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, color ) &&
           supports( DXGI_FORMAT_D24_UNORM_S8_UINT, D3D11_FORMAT_SUPPORT_DEPTH_STENCIL );
}

// Flip chains always have one sample. Keep the display buffer and any
// multisample attachments together so ResizeBuffers can release them as a unit.
struct DisplaySurface
{
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> color, srgb;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    UINT width = 0, height = 0;

    HRESULT Create( ID3D11Device *device, ID3D11Texture2D *buffer, UINT samples )
    {
        if ( !device || !buffer || !samples ) return E_INVALIDARG;
        if ( !SupportsSamples( device, samples ) ) return DXGI_ERROR_UNSUPPORTED;
        DisplaySurface next;
        D3D11_TEXTURE2D_DESC desc{};
        buffer->GetDesc( &desc );
        if ( desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.MipLevels != 1 ||
             ( desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM && desc.Format != DXGI_FORMAT_B8G8R8A8_TYPELESS ) )
            return E_INVALIDARG;
        next.width = desc.Width;
        next.height = desc.Height;
        ResourceTrace::Surface( buffer, desc, "swapchain" );
        desc.SampleDesc = { samples, 0 };
        desc.MiscFlags = 0;
        if ( samples > 1 )
        {
            desc.Format = DXGI_FORMAT_B8G8R8A8_TYPELESS;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            HRESULT hr = device->CreateTexture2D( &desc, nullptr, &next.multisample );
            if ( FAILED( hr ) ) return hr;
            next.display = buffer;
            ResourceTrace::Lifetime::Attach( next.multisample.Get(), uint64_t( desc.Width ) * desc.Height * samples * 4, false, "display_color" );
            buffer = next.multisample.Get();
        }
        D3D11_RENDER_TARGET_VIEW_DESC view{};
        view.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        view.ViewDimension = samples > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
        HRESULT hr = device->CreateRenderTargetView( buffer, &view, &next.color );
        if ( FAILED( hr ) ) return hr;
        view.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        hr = device->CreateRenderTargetView( buffer, &view, &next.srgb );
        if ( FAILED( hr ) ) return hr;
        desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> stencil;
        hr = device->CreateTexture2D( &desc, nullptr, &stencil );
        if ( FAILED( hr ) ) return hr;
        ResourceTrace::Lifetime::Attach( stencil.Get(), uint64_t( desc.Width ) * desc.Height * samples * 4, false, "display_depth" );
        hr = device->CreateDepthStencilView( stencil.Get(), nullptr, &next.depth );
        if ( FAILED( hr ) ) return hr;
        *this = std::move( next );
        return S_OK;
    }

    void Resolve( ID3D11DeviceContext *context ) const
    {
        if ( multisample )
            context->ResolveSubresource( display.Get(), 0, multisample.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM );
    }

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> display, multisample;
};
}
