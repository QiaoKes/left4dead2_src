#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <algorithm>

#include "dx11_texture.h"
#include "dx11_mesh.h"
#include "materialsystem/dx11_quality.h"
#include "vtf/vtf.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;

struct Layout
{
    DXGI_FORMAT format;
    unsigned bytes;
    unsigned block = 1;
    bool expand = false;
};

Layout GetLayout( ImageFormat format, bool srgb )
{
    const auto rgba = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    switch ( format )
    {
    case IMAGE_FORMAT_DXT1:
    case IMAGE_FORMAT_DXT1_ONEBITALPHA:
        return { srgb ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM, 8, 4 };
    case IMAGE_FORMAT_DXT3:
        return { srgb ? DXGI_FORMAT_BC2_UNORM_SRGB : DXGI_FORMAT_BC2_UNORM, 16, 4 };
    case IMAGE_FORMAT_DXT5:
        return { srgb ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM, 16, 4 };
    case IMAGE_FORMAT_BC7: return { srgb ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM, 16, 4 };
    case IMAGE_FORMAT_ATI1N: return { DXGI_FORMAT_BC4_UNORM, 8, 4 };
    case IMAGE_FORMAT_ATI2N: return { DXGI_FORMAT_BC5_UNORM, 16, 4 };
    case IMAGE_FORMAT_UV88: return { DXGI_FORMAT_R8G8_SNORM, 2 };
    case IMAGE_FORMAT_UVWQ8888: return { DXGI_FORMAT_R8G8B8A8_SNORM, 4 };
    case IMAGE_FORMAT_RGBA8888: return { rgba, 4 };
    case IMAGE_FORMAT_BGRA8888:
        return { srgb ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB : DXGI_FORMAT_B8G8R8A8_UNORM, 4 };
    case IMAGE_FORMAT_BGRX8888:
        return { srgb ? DXGI_FORMAT_B8G8R8X8_UNORM_SRGB : DXGI_FORMAT_B8G8R8X8_UNORM, 4 };
    case IMAGE_FORMAT_RGBA16161616F: return { DXGI_FORMAT_R16G16B16A16_FLOAT, 8 };
    case IMAGE_FORMAT_RGBA16161616: return { DXGI_FORMAT_R16G16B16A16_UNORM, 8 };
    case IMAGE_FORMAT_RGBA32323232F: return { DXGI_FORMAT_R32G32B32A32_FLOAT, 16 };
    case IMAGE_FORMAT_R32F: return { DXGI_FORMAT_R32_FLOAT, 4 };
    // DXGI has no matching RGB24 or legacy luminance sampling layout.
    case IMAGE_FORMAT_RGB888:
    case IMAGE_FORMAT_BGR888:
    case IMAGE_FORMAT_ABGR8888:
    case IMAGE_FORMAT_ARGB8888:
    case IMAGE_FORMAT_I8:
    case IMAGE_FORMAT_IA88:
    case IMAGE_FORMAT_A8:
    case IMAGE_FORMAT_BGR565:
    case IMAGE_FORMAT_BGRA4444:
    case IMAGE_FORMAT_BGRA5551:
        return { rgba, 4, 1, true };
    default: return { DXGI_FORMAT_UNKNOWN, 0 };
    }
}

DXGI_FORMAT SharedStorage( DXGI_FORMAT format )
{
    switch ( format )
    {
    case DXGI_FORMAT_BC1_UNORM_SRGB: return DXGI_FORMAT_BC1_TYPELESS;
    case DXGI_FORMAT_BC2_UNORM_SRGB: return DXGI_FORMAT_BC2_TYPELESS;
    case DXGI_FORMAT_BC7_UNORM_SRGB: return DXGI_FORMAT_BC7_TYPELESS;
    case DXGI_FORMAT_BC3_UNORM_SRGB: return DXGI_FORMAT_BC3_TYPELESS;
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_TYPELESS;
    default: return format;
    }
}

D3D11_TEXTURE_ADDRESS_MODE Address( int flags, int clamp )
{
    if ( flags & TEXTUREFLAGS_BORDER )
        return D3D11_TEXTURE_ADDRESS_BORDER;
    return ( flags & clamp ) ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
}
}

bool Texture::Create( ID3D11Device *device, int width, int height, int levels, ImageFormat format,
                      bool srgb, int flags, const D3D11_SUBRESOURCE_DATA *data, bool cube )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = levels;
    desc.ArraySize = cube ? 6 : 1;
    desc.MiscFlags = cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
    const auto typed = GetLayout( format, srgb ).format;
    desc.Format = !cube && DX11Quality::Pbr() ? SharedStorage( typed ) : typed;
    desc.SampleDesc.Count = 1;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    HRESULT hr = device->CreateTexture2D( &desc, data, &texture );
    if ( SUCCEEDED( hr ) )
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = typed;
        srv.ViewDimension = cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
        if ( cube ) srv.TextureCube.MipLevels = levels;
        else srv.Texture2D.MipLevels = levels;
        hr = device->CreateShaderResourceView( texture.Get(), &srv, &view );
    }
    if ( FAILED( hr ) )
    {
        Warning( "DX11: texture %dx%d, %d mips, DXGI format %d failed (0x%08lX)\n",
                 width, height, levels, desc.Format, static_cast<unsigned long>( hr ) );
        return false;
    }

    Reset();
    m_view = view.Detach();
    m_width = width;
    m_height = height;
    m_levels = levels;
    m_cube = cube;
    m_mutableFormat = data ? IMAGE_FORMAT_UNKNOWN : format;
    if ( !SetSampler( device, flags ) )
    {
        Reset();
        return false;
    }
    return true;
}

bool Texture::Upload( ID3D11Device *device, IVTFTexture *vtf, bool srgb, int frame )
{
    if ( !device || !vtf || frame < 0 || frame >= vtf->FrameCount() ||
         vtf->FaceCount() != 1 || vtf->Depth() != 1 || !vtf->ImageData() )
        return false;
    const int width = vtf->Width(), height = vtf->Height();
    const int levels = ( vtf->Flags() & TEXTUREFLAGS_NOMIP ) ? 1 : vtf->MipCount();
    if ( width <= 0 || height <= 0 || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || vtf->MipCount() < 1 ||
         levels > D3D11_REQ_MIP_LEVELS || levels > ImageLoader::GetNumMipMapLevels( width, height ) )
        return false;
    const ImageFormat format = vtf->Format();
    const Layout layout = GetLayout( format, srgb );
    if ( layout.format == DXGI_FORMAT_UNKNOWN )
    {
        Warning( "DX11: unsupported VTF image format %d\n", format );
        return false;
    }

    D3D11_SUBRESOURCE_DATA data[D3D11_REQ_MIP_LEVELS]{};
    unsigned long long uploaded = 0;
    std::vector<unsigned char> expanded[D3D11_REQ_MIP_LEVELS];
    for ( int mip = 0; mip < levels; ++mip )
    {
        int w, h, d;
        vtf->ComputeMipLevelDimensions( mip, &w, &h, &d );
        const unsigned char *pixels = vtf->ImageData( frame, 0, mip );
        if ( !pixels )
            return false;
        // RowSizeInBytes uses bytes per pixel, which is zero for BC formats.
        // Even the 2x2 and 1x1 tail levels occupy one complete 4x4 block.
        const unsigned pitch = ( ( w + layout.block - 1 ) / layout.block ) * layout.bytes;
        if ( layout.expand )
        {
            expanded[mip].resize( size_t( pitch ) * h );
            if ( !ImageLoader::ConvertImageFormat( pixels, format, expanded[mip].data(),
                                                    IMAGE_FORMAT_RGBA8888, w, h ) )
                return false;
            pixels = expanded[mip].data();
        }
        else if ( size_t( pitch ) * ( ( h + layout.block - 1 ) / layout.block ) >
                  size_t( vtf->ComputeMipSize( mip ) ) )
            return false;
        data[mip] = { pixels, pitch, 0 };
        uploaded += size_t( pitch ) * ( ( h + layout.block - 1 ) / layout.block );
    }
    if ( !Create( device, width, height, levels, format, srgb, vtf->Flags(), data ) ) return false;
    CountTextureUpload( uploaded );
    return true;
}

bool Texture::SetSampler( ID3D11Device *device, int flags )
{
    if ( !device || !m_view )
        return false;
    if ( m_sampler && m_samplerFlags == flags )
        return true;
    D3D11_SAMPLER_DESC sampling{};
    sampling.AddressU = Address( flags, TEXTUREFLAGS_CLAMPS );
    sampling.AddressV = Address( flags, TEXTUREFLAGS_CLAMPT );
    sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampling.MaxAnisotropy = 1;
    if ( flags & TEXTUREFLAGS_POINTSAMPLE )
        sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    else if ( flags & TEXTUREFLAGS_ANISOTROPIC )
    {
        sampling.Filter = D3D11_FILTER_ANISOTROPIC;
        sampling.MaxAnisotropy = D3D11_REQ_MAXANISOTROPY;
    }
    else if ( flags & TEXTUREFLAGS_TRILINEAR )
        sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;

    ComPtr<ID3D11SamplerState> sampler;
    const HRESULT hr = device->CreateSamplerState( &sampling, &sampler );
    if ( FAILED( hr ) )
    {
        Warning( "DX11: CreateSamplerState failed (0x%08lX)\n", static_cast<unsigned long>( hr ) );
        return false;
    }
    if ( m_sampler )
        m_sampler->Release();
    m_sampler = sampler.Detach();
    m_samplerFlags = flags;
    return true;
}

bool Texture::CreateMutable( ID3D11Device *device, int width, int height, int levels,
                             ImageFormat format, bool srgb, int flags, bool cube )
{
    if ( ( cube && width != height ) || !device || width <= 0 || height <= 0 ||
         width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         levels < 1 || levels > ImageLoader::GetNumMipMapLevels( width, height ) ||
         GetLayout( format, srgb ).format == DXGI_FORMAT_UNKNOWN )
        return false;
    return Create( device, width, height, levels, format, srgb, flags, nullptr, cube );
}

bool Texture::UpdateMip( ID3D11DeviceContext *context, int level, int x, int y, int width, int height,
                         ImageFormat format, const unsigned char *pixels, int pitch, int face )
{
    if ( unsigned( face ) >= ( m_cube ? 6u : 1u ) || !context || !pixels || m_mutableFormat == IMAGE_FORMAT_UNKNOWN ||
         level < 0 || level >= m_levels || x < 0 || y < 0 || width <= 0 || height <= 0 || pitch < 0 )
        return false;
    const int w = std::max( 1, m_width >> level ), h = std::max( 1, m_height >> level );
    if ( x > w - width || y > h - height )
        return false;

    const Layout src = GetLayout( format, false );
    const Layout dst = GetLayout( m_mutableFormat, false );
    if ( src.format == DXGI_FORMAT_UNKNOWN )
        return false;
    const bool full = x == 0 && y == 0 && width == w && height == h;
    // D3D requires block-aligned BC updates. Whole subresources include the
    // 1x1 and 2x2 mip tail, which still occupies one block.
    if ( dst.block > 1 && ( !full || dst.format != src.format ) )
        return false;
    const int minPitch = src.expand ? width * ImageLoader::SizeInBytes( format )
                                    : ( ( width + src.block - 1 ) / src.block ) * src.bytes;
    if ( !pitch )
        pitch = minPitch;
    if ( pitch < minPitch )
        return false;
    std::vector<unsigned char> expanded;
    if ( src.expand || src.format != dst.format )
    {
        const ImageFormat output = dst.expand ? IMAGE_FORMAT_RGBA8888 : m_mutableFormat;
        const int outputPitch = width * dst.bytes;
        expanded.resize( size_t( outputPitch ) * height );
        if ( !ImageLoader::ConvertImageFormat( pixels, format, expanded.data(), output,
                                                width, height, pitch, outputPitch ) )
            return false;
        pixels = expanded.data();
        pitch = outputPitch;
    }

    ComPtr<ID3D11Resource> resource;
    m_view->GetResource( &resource );
    const D3D11_BOX box{ UINT( x ), UINT( y ), 0, UINT( x + width ), UINT( y + height ), 1 };
    context->UpdateSubresource( resource.Get(), D3D11CalcSubresource( level, face, m_levels ), full ? nullptr : &box, pixels, pitch, 0 );
    CountTextureUpload( static_cast<unsigned long long>( ( width + dst.block - 1 ) / dst.block ) *
                        ( ( height + dst.block - 1 ) / dst.block ) * dst.bytes );
    return true;
}

bool Texture::CreateAtlas( ID3D11Device *device, int width, int height, ImageFormat format, bool srgb )
{
    const Layout layout = GetLayout( format, srgb );
    return !layout.expand && layout.block == 1 &&
           CreateMutable( device, width, height, 1, format, srgb, TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT );
}

bool Texture::UpdateRegion( ID3D11DeviceContext *context, int x, int y, int width, int height,
                            const unsigned char *pixels, unsigned pitch )
{
    return pitch && pitch <= INT_MAX &&
           UpdateMip( context, 0, x, y, width, height, m_mutableFormat, pixels, int( pitch ) );
}

bool Texture::PrepareLinear() const
{
    if ( m_linearAttempted ) return m_linear != nullptr;
    m_linearAttempted = true;
    if ( !m_view || m_cube || m_target ) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    m_view->GetDesc( &desc );
    switch ( desc.Format )
    {
    case DXGI_FORMAT_BC1_UNORM_SRGB: desc.Format = DXGI_FORMAT_BC1_UNORM; break;
    case DXGI_FORMAT_BC2_UNORM_SRGB: desc.Format = DXGI_FORMAT_BC2_UNORM; break;
    case DXGI_FORMAT_BC7_UNORM_SRGB: desc.Format = DXGI_FORMAT_BC7_UNORM; break;
    case DXGI_FORMAT_BC3_UNORM_SRGB: desc.Format = DXGI_FORMAT_BC3_UNORM; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; break;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; break;
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: desc.Format = DXGI_FORMAT_B8G8R8X8_UNORM; break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_BC1_UNORM:
    case DXGI_FORMAT_BC2_UNORM:
    case DXGI_FORMAT_BC3_UNORM:
    case DXGI_FORMAT_BC4_UNORM:
    case DXGI_FORMAT_BC5_UNORM:
    case DXGI_FORMAT_BC7_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        m_linear = m_view;
        m_linear->AddRef();
        return true;
    default: return false;
    }
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Device> device;
    m_view->GetResource( &resource );
    m_view->GetDevice( &device );
    return SUCCEEDED( device->CreateShaderResourceView( resource.Get(), &desc, &m_linear ) );
}

void Texture::BindLinear( ID3D11DeviceContext *context, unsigned slot ) const
{
    if ( !context || slot >= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT || !PrepareLinear() ) return;
    context->PSSetShaderResources( slot, 1, &m_linear );
    context->PSSetSamplers( slot, 1, &m_sampler );
}

void Texture::Bind( ID3D11DeviceContext *context, unsigned slot ) const
{
    if ( !context || slot >= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT )
        return;
    context->PSSetShaderResources( slot, 1, &m_view );
    context->PSSetSamplers( slot, 1, &m_sampler );
}

bool Texture::CreateTarget( ID3D11Device *device, int width, int height, ImageFormat format )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = GetLayout( format, true ).format;
    if ( desc.Format == DXGI_FORMAT_UNKNOWN || GetLayout( format, true ).block != 1 )
        return false;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11RenderTargetView> rtv;
    if ( FAILED( device->CreateTexture2D( &desc, nullptr, &texture ) ) ||
         FAILED( device->CreateRenderTargetView( texture.Get(), nullptr, &rtv ) ) ||
         FAILED( device->CreateShaderResourceView( texture.Get(), nullptr, &srv ) ) )
        return false;
    Reset();
    m_target = rtv.Detach();
    m_view = srv.Detach();
    m_width = width;
    m_height = height;
    m_levels = 1;
    return true;
}

bool Texture::CreateDepth( ID3D11Device *device, int width, int height )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11DepthStencilView> depth;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels = 1;
    if ( FAILED( device->CreateTexture2D( &desc, nullptr, &texture ) ) ||
         FAILED( device->CreateDepthStencilView( texture.Get(), &dsv, &depth ) ) ||
         FAILED( device->CreateShaderResourceView( texture.Get(), &srv, &m_depthView ) ) )
        return false;
    m_depth = depth.Detach();
    return true;
}

void Texture::BindDepth( ID3D11DeviceContext *context, unsigned slot ) const
{
    context->PSSetShaderResources( slot, 1, &m_depthView );
}

void Texture::Reset()
{
    if ( m_linear ) m_linear->Release();
    m_linear = nullptr;
    m_linearAttempted = false;
    if ( m_target )
        m_target->Release();
    if ( m_depth )
        m_depth->Release();
    if ( m_depthView )
        m_depthView->Release();
    m_depthView = nullptr;
    m_target = nullptr;
    m_depth = nullptr;
    if ( m_view )
        m_view->Release();
    if ( m_sampler )
        m_sampler->Release();
    m_levels = 0;
    m_cube = false;
    m_view = nullptr;
    m_sampler = nullptr;
    m_mutableFormat = IMAGE_FORMAT_UNKNOWN;
}
}
