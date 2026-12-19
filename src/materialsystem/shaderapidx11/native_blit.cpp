#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_blit.h"
#include "native_resource_trace.h"
#include "native_api_trace.h"
#include "native_blit_vs.h"
#include "native_blit_ps.h"

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;

bool TypedSrgb( DXGI_FORMAT format )
{
    return format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
           format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
}

bool Bounds( const CopyRect *requested, const D3D11_TEXTURE2D_DESC &surface, CopyRect &rect )
{
    rect = requested ? *requested : CopyRect{ 0, 0, int( surface.Width ), int( surface.Height ) };
    return rect.x >= 0 && rect.y >= 0 && rect.width > 0 && rect.height > 0 &&
           rect.x <= int( surface.Width ) - rect.width && rect.y <= int( surface.Height ) - rect.height;
}

HRESULT Temporary( ID3D11Device *device, UINT width, UINT height, DXGI_FORMAT format, UINT bind,
                   ID3D11Texture2D **texture )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = bind;
    const HRESULT result = device->CreateTexture2D( &desc, nullptr, texture );
    if ( SUCCEEDED( result ) ) ResourceTrace::Surface( *texture, desc, "blit" );
    return result;
}
}

HRESULT TextureBlitter::Init( ID3D11Device *device )
{
    if ( m_sampler ) return S_OK;
    HRESULT hr = device->CreateVertexShader( g_BlitVS, sizeof( g_BlitVS ), nullptr, m_vs.ReleaseAndGetAddressOf() );
    if ( FAILED( hr ) ) return hr;
    hr = device->CreatePixelShader( g_BlitPS, sizeof( g_BlitPS ), nullptr, m_ps.ReleaseAndGetAddressOf() );
    if ( FAILED( hr ) ) return hr;
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.MaxAnisotropy = 1;
    desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    return device->CreateSamplerState( &desc, m_sampler.ReleaseAndGetAddressOf() );
}

HRESULT TextureBlitter::Copy( ID3D11DeviceContext *context, ID3D11Texture2D *source, DXGI_FORMAT sourceFormat,
                              ID3D11Texture2D *destination, DXGI_FORMAT destinationFormat,
                              const CopyRect *sourceRect, const CopyRect *destinationRect )
{
    if ( source == destination ) return DXGI_ERROR_INVALID_CALL;
    D3D11_TEXTURE2D_DESC from{}, to{};
    source->GetDesc( &from );
    destination->GetDesc( &to );
    CopyRect src{}, dst{};
    if ( !Bounds( sourceRect, from, src ) || !Bounds( destinationRect, to, dst ) ) return E_INVALIDARG;
    if ( from.ArraySize != 1 || to.ArraySize != 1 ) return DXGI_ERROR_UNSUPPORTED;
    const bool multisampledOutput = to.SampleDesc.Count > 1;
    if ( multisampledOutput && ( !( to.BindFlags & D3D11_BIND_RENDER_TARGET ) || TypedSrgb( to.Format ) ) )
        return DXGI_ERROR_UNSUPPORTED;
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    HRESULT hr;
    // CopySubresourceRegion cannot expand a resolved postprocess result to
    // multisample storage. Broadcast each pixel to all samples with BlitPS.
    const bool direct = !multisampledOutput && sourceFormat == destinationFormat &&
                        src.width == dst.width && src.height == dst.height;
    ComPtr<ID3D11Texture2D> snapshot, intermediate;
    const bool resolve = from.SampleDesc.Count > 1;
    if ( resolve )
    {
        if ( TypedSrgb( from.Format ) ) return DXGI_ERROR_UNSUPPORTED;
        UINT support = 0;
        hr = device->CheckFormatSupport( sourceFormat, &support );
        if ( FAILED( hr ) ) return hr;
        if ( !( support & D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE ) ) return DXGI_ERROR_UNSUPPORTED;
    }
    // A resolve covers an entire subresource. Keep cropped copies, sRGB
    // reinterpretations and staging readback on the intermediate path.
    const bool wholeResolve = resolve && direct && to.Usage == D3D11_USAGE_DEFAULT && !TypedSrgb( to.Format ) &&
        UINT( src.width ) == from.Width && UINT( src.height ) == from.Height &&
        from.Width == to.Width && from.Height == to.Height;
    const D3D11_BOX box{ UINT( src.x ), UINT( src.y ), 0, UINT( src.x + src.width ), UINT( src.y + src.height ), 1 };
    if ( direct && ( !resolve || wholeResolve ) )
    {
        // Copy and resolve do not change bindings. A predicate would affect
        // them, so preserve the original unpredicated command list in that case.
        ComPtr<ID3D11Predicate> predicate;
        BOOL expected = FALSE;
        context->GetPredication( &predicate, &expected );
        if ( !predicate )
        {
            if ( wholeResolve ) context->ResolveSubresource( destination, 0, source, 0, sourceFormat );
            else context->CopySubresourceRegion( destination, 0, dst.x, dst.y, 0, source, 0, &box );
            return device->GetDeviceRemovedReason();
        }
    }
    if ( !m_commands )
    {
        hr = device->CreateDeferredContext( 0, &m_commands );
        if ( FAILED( hr ) ) return hr;
    }
    if ( resolve )
    {
        // Cropping and scaling need a full-size resolve before sampling. Only
        // reuse storage, never pixels from an earlier draw or eye.
        D3D11_TEXTURE2D_DESC prior{};
        if ( m_resolved ) m_resolved->GetDesc( &prior );
        if ( prior.Width != from.Width || prior.Height != from.Height || prior.Format != sourceFormat )
        {
            hr = Temporary( device.Get(), from.Width, from.Height, sourceFormat, D3D11_BIND_SHADER_RESOURCE,
                            m_resolved.ReleaseAndGetAddressOf() );
            if ( FAILED( hr ) ) return hr;
        }
        snapshot = m_resolved;
    }
    else if ( !direct && ( !( from.BindFlags & D3D11_BIND_SHADER_RESOURCE ) || TypedSrgb( from.Format ) ) )
    {
        // RT-only back buffers need an SRV. Typed sRGB resources cannot expose
        // a linear view, so copy their encoded bits into the same UNORM family.
        hr = Temporary( device.Get(), from.Width, from.Height, sourceFormat, D3D11_BIND_SHADER_RESOURCE, &snapshot );
        if ( FAILED( hr ) ) return hr;
    }
    ComPtr<ID3D11ShaderResourceView> input;
    ComPtr<ID3D11RenderTargetView> output;
    ComPtr<ID3D11Buffer> region;
    if ( !direct )
    {
        UINT support = 0;
        hr = device->CheckFormatSupport( sourceFormat, &support );
        if ( FAILED( hr ) ) return hr;
        if ( !( support & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE ) ) return DXGI_ERROR_UNSUPPORTED;
        hr = Init( device.Get() );
        if ( FAILED( hr ) ) return hr;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = sourceFormat;
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        hr = device->CreateShaderResourceView( snapshot ? snapshot.Get() : source, &srv, &input );
        if ( FAILED( hr ) ) return hr;
        if ( !( to.BindFlags & D3D11_BIND_RENDER_TARGET ) || TypedSrgb( to.Format ) )
        {
            hr = Temporary( device.Get(), dst.width, dst.height, destinationFormat, D3D11_BIND_RENDER_TARGET, &intermediate );
            if ( FAILED( hr ) ) return hr;
        }
        D3D11_RENDER_TARGET_VIEW_DESC rtv{};
        rtv.Format = destinationFormat;
        rtv.ViewDimension = multisampledOutput ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
        hr = device->CreateRenderTargetView( intermediate ? intermediate.Get() : destination, &rtv, &output );
        if ( FAILED( hr ) ) return hr;
        const float constants[8] = { float( src.x ), float( src.y ), float( src.width ), float( src.height ),
                                     1.f / from.Width, 1.f / from.Height, 0.f, 0.f };
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof( constants );
        cb.Usage = D3D11_USAGE_IMMUTABLE;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const D3D11_SUBRESOURCE_DATA data{ constants, 0, 0 };
        hr = device->CreateBuffer( &cb, &data, &region );
        if ( FAILED( hr ) ) return hr;
        ResourceTrace::Buffer( region.Get(), cb );
        ResourceTrace::BufferUpload( region.Get(), cb.ByteWidth );
    }

    // Allocate and validate before recording anything. The deferred context starts
    // at default state and ExecuteCommandList restores the caller's entire pipeline.
    auto *cmd = m_commands.Get();
    if ( resolve ) cmd->ResolveSubresource( snapshot.Get(), 0, source, 0, sourceFormat );
    else if ( snapshot ) cmd->CopySubresourceRegion( snapshot.Get(), 0, 0, 0, 0, source, 0, nullptr );
    if ( direct )
    {
        cmd->CopySubresourceRegion( destination, 0, dst.x, dst.y, 0, snapshot ? snapshot.Get() : source, 0, &box );
    }
    else
    {
        const D3D11_VIEWPORT viewport{ intermediate ? 0.f : float( dst.x ), intermediate ? 0.f : float( dst.y ),
                                       float( dst.width ), float( dst.height ), 0.f, 1.f };
        cmd->RSSetViewports( 1, &viewport );
        cmd->OMSetRenderTargets( 1, output.GetAddressOf(), nullptr );
        cmd->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
        cmd->VSSetShader( m_vs.Get(), nullptr, 0 );
        cmd->PSSetShader( m_ps.Get(), nullptr, 0 );
        ApiTrace::Bind( ApiTrace::PCb, region.Get(), 0 );
        cmd->PSSetConstantBuffers( 0, 1, region.GetAddressOf() );
        cmd->PSSetSamplers( 0, 1, m_sampler.GetAddressOf() );
        cmd->PSSetShaderResources( 0, 1, input.GetAddressOf() );
        if ( ApiTrace::CountDraws() ) ApiTrace::current.Draw( 1 );
        cmd->Draw( 3, 0 );
        if ( intermediate )
        {
            cmd->OMSetRenderTargets( 0, nullptr, nullptr );
            cmd->CopySubresourceRegion( destination, 0, dst.x, dst.y, 0, intermediate.Get(), 0, nullptr );
        }
    }
    return Execute( context, device.Get() );
}

HRESULT TextureBlitter::ClearDepthStencil( ID3D11DeviceContext *context, ID3D11DepthStencilView *view,
                                          const CopyRect &rect, UINT flags, bool reverseDepth, UINT8 stencil )
{
    if ( !flags || ( flags & ~( D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL ) ) ) return E_INVALIDARG;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    view->GetDesc( &dsv );
    if ( dsv.Flags || ( dsv.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2DMS &&
         ( dsv.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D || dsv.Texture2D.MipSlice ) ) )
        return DXGI_ERROR_UNSUPPORTED;
    if ( ( flags & D3D11_CLEAR_STENCIL ) && dsv.Format != DXGI_FORMAT_D24_UNORM_S8_UINT &&
         dsv.Format != DXGI_FORMAT_D32_FLOAT_S8X24_UINT ) return DXGI_ERROR_UNSUPPORTED;
    ComPtr<ID3D11Resource> resource;
    view->GetResource( &resource );
    ComPtr<ID3D11Texture2D> texture;
    if ( FAILED( resource.As( &texture ) ) ) return DXGI_ERROR_UNSUPPORTED;
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc( &desc );
    CopyRect checked{};
    if ( !Bounds( &rect, desc, checked ) ) return E_INVALIDARG;
    const float depth = reverseDepth ? 0.f : 1.f;
    if ( UINT( rect.width ) == desc.Width && UINT( rect.height ) == desc.Height )
    {
        context->ClearDepthStencilView( view, flags, depth, stencil );
        return S_OK;
    }

    // ClearDepthStencilView ignores the viewport. Draw without a color output
    // or PS, mapping BlitVS's z=0 to the requested clear depth.
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    HRESULT hr = Init( device.Get() );
    if ( FAILED( hr ) ) return hr;
    if ( !m_commands )
    {
        hr = device->CreateDeferredContext( 0, &m_commands );
        if ( FAILED( hr ) ) return hr;
    }
    auto &state = m_clearStates[flags];
    if ( !state )
    {
        D3D11_DEPTH_STENCIL_DESC settings{};
        settings.DepthEnable = ( flags & D3D11_CLEAR_DEPTH ) != 0;
        settings.DepthWriteMask = settings.DepthEnable ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        settings.DepthFunc = D3D11_COMPARISON_ALWAYS;
        settings.StencilEnable = ( flags & D3D11_CLEAR_STENCIL ) != 0;
        settings.StencilReadMask = settings.StencilWriteMask = 0xff;
        settings.FrontFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                               D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS };
        settings.BackFace = settings.FrontFace;
        hr = device->CreateDepthStencilState( &settings, &state );
        if ( FAILED( hr ) ) return hr;
    }
    const D3D11_VIEWPORT viewport{ float( rect.x ), float( rect.y ), float( rect.width ), float( rect.height ), depth, 1.f };
    m_commands->RSSetViewports( 1, &viewport );
    m_commands->OMSetRenderTargets( 0, nullptr, view );
    m_commands->OMSetDepthStencilState( state.Get(), stencil );
    m_commands->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    m_commands->VSSetShader( m_vs.Get(), nullptr, 0 );
    if ( ApiTrace::CountDraws() ) ApiTrace::current.Draw( 1 );
    m_commands->Draw( 3, 0 );
    return Execute( context, device.Get() );
}

HRESULT TextureBlitter::Execute( ID3D11DeviceContext *context, ID3D11Device *device )
{
    ComPtr<ID3D11CommandList> list;
    HRESULT hr = m_commands->FinishCommandList( FALSE, &list );
    if ( FAILED( hr ) )
    {
        m_commands.Reset();
        return hr;
    }
    context->ExecuteCommandList( list.Get(), TRUE );
    return device->GetDeviceRemovedReason();
}
}
