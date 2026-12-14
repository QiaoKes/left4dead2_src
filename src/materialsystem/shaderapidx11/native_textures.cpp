#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_textures.h"
#include <algorithm>
#include <bit>
#include <climits>
#include <utility>

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;
constexpr UINT TargetCount = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;
constexpr UINT SlotCount = D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;

struct Format
{
    DXGI_FORMAT resource, linear;
    UINT bytes;
    UINT block = 1;
    DXGI_FORMAT srgb = DXGI_FORMAT_UNKNOWN;
    DXGI_FORMAT depth = DXGI_FORMAT_UNKNOWN;
};

// Only byte-compatible uploads are accepted. Legacy luminance, palette, and
// mixed-channel formats need explicit sampling semantics before enabling them.
Format Layout( ImageFormat format )
{
    switch ( format )
    {
    case IMAGE_FORMAT_RGBA8888: return { DXGI_FORMAT_R8G8B8A8_TYPELESS, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 1, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB };
    case IMAGE_FORMAT_BGRA8888: return { DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM, 4, 1, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB };
    case IMAGE_FORMAT_BGRX8888: return { DXGI_FORMAT_B8G8R8X8_TYPELESS, DXGI_FORMAT_B8G8R8X8_UNORM, 4, 1, DXGI_FORMAT_B8G8R8X8_UNORM_SRGB };
    case IMAGE_FORMAT_DXT1:
    case IMAGE_FORMAT_DXT1_ONEBITALPHA: return { DXGI_FORMAT_BC1_TYPELESS, DXGI_FORMAT_BC1_UNORM, 8, 4, DXGI_FORMAT_BC1_UNORM_SRGB };
    case IMAGE_FORMAT_DXT3: return { DXGI_FORMAT_BC2_TYPELESS, DXGI_FORMAT_BC2_UNORM, 16, 4, DXGI_FORMAT_BC2_UNORM_SRGB };
    case IMAGE_FORMAT_DXT5: return { DXGI_FORMAT_BC3_TYPELESS, DXGI_FORMAT_BC3_UNORM, 16, 4, DXGI_FORMAT_BC3_UNORM_SRGB };
    case IMAGE_FORMAT_ATI1N: return { DXGI_FORMAT_BC4_UNORM, DXGI_FORMAT_BC4_UNORM, 8, 4 };
    case IMAGE_FORMAT_ATI2N: return { DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC5_UNORM, 16, 4 };
    case IMAGE_FORMAT_UV88: return { DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R8G8_SNORM, 2 };
    case IMAGE_FORMAT_UVWQ8888: return { DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_SNORM, 4 };
    case IMAGE_FORMAT_R32F: return { DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, 4 };
    case IMAGE_FORMAT_RGBA16161616: return { DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_UNORM, 8 };
    case IMAGE_FORMAT_RGBA16161616F: return { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, 8 };
    case IMAGE_FORMAT_RGBA32323232F: return { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, 16 };
    case IMAGE_FORMAT_NV_DST16:
    case IMAGE_FORMAT_ATI_DST16: return { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, 2, 1, DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_D16_UNORM };
    case IMAGE_FORMAT_NV_INTZ:
    case IMAGE_FORMAT_NV_DST24:
    case IMAGE_FORMAT_ATI_DST24: return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS, 4, 1, DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_D24_UNORM_S8_UINT };
    default: return {};
    }
}

// Read the actual immediate context. ClearState, window resize and device-owned
// back-buffer changes can all invalidate a store-local binding cache.
ComPtr<ID3D11Resource> ResourceOf( ID3D11View *view )
{
    ComPtr<ID3D11Resource> resource;
    if ( view )
        view->GetResource( &resource );
    return resource;
}

void UnbindInputs( ID3D11DeviceContext *context, ID3D11Resource *resource )
{
    for ( const auto stage : { TextureStage::Vertex, TextureStage::Pixel } )
    {
        ID3D11ShaderResourceView *views[SlotCount]{};
        if ( stage == TextureStage::Vertex )
            context->VSGetShaderResources( 0, SlotCount, views );
        else
            context->PSGetShaderResources( 0, SlotCount, views );
        for ( UINT i = 0; i < SlotCount; ++i )
        {
            if ( !views[i] )
                continue;
            if ( ResourceOf( views[i] ).Get() == resource )
            {
                ID3D11ShaderResourceView *empty = nullptr;
                if ( stage == TextureStage::Vertex )
                    context->VSSetShaderResources( i, 1, &empty );
                else
                    context->PSSetShaderResources( i, 1, &empty );
            }
            views[i]->Release();
        }
    }
}

bool CheckOutputs( ID3D11DeviceContext *context, ID3D11Resource *resource, bool remove )
{
    ID3D11RenderTargetView *colors[TargetCount]{};
    ComPtr<ID3D11DepthStencilView> depth;
    context->OMGetRenderTargets( TargetCount, colors, &depth );
    bool found = ResourceOf( depth.Get() ).Get() == resource;
    if ( found )
        depth.Reset();
    for ( auto &color : colors )
    {
        if ( color && ResourceOf( color ).Get() == resource )
        {
            found = true;
            color->Release();
            color = nullptr;
        }
    }
    if ( remove && found )
        context->OMSetRenderTargets( TargetCount, colors, depth.Get() );
    for ( auto *color : colors )
        if ( color )
            color->Release();
    return found;
}
}

const TextureStore::Entry *TextureStore::Find( int handle ) const
{
    const auto it = m_entries.find( handle );
    return it == m_entries.end() ? nullptr : &it->second;
}

const TextureDesc *TextureStore::Describe( int handle ) const
{
    const auto *entry = Find( handle );
    return entry ? &entry->desc : nullptr;
}

bool TextureStore::Owns( ID3D11DeviceContext *context ) const
{
    if ( !context || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE )
        return false;
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    return !m_device || device.Get() == m_device.Get();
}

HRESULT TextureStore::Create( ID3D11Device *device, const TextureDesc &desc, int &handle )
{
    handle = 0;
    if ( !device || ( m_device && device != m_device.Get() ) || !desc.width || !desc.height ||
         desc.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || desc.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         ( desc.cube && desc.width != desc.height ) || ( desc.renderTarget && desc.depthStencil ) ||
         !( desc.sampleable || desc.renderTarget || desc.depthStencil ) )
        return E_INVALIDARG;
    const auto layout = Layout( desc.format );
    if ( !layout.bytes || ( desc.cube && ( desc.renderTarget || desc.depthStencil ) ) ||
         ( desc.renderTarget && layout.block != 1 ) )
        return DXGI_ERROR_UNSUPPORTED;
    if ( desc.depthStencil != ( layout.depth != DXGI_FORMAT_UNKNOWN ) )
        return E_INVALIDARG;
    const UINT full = std::bit_width( std::max( desc.width, desc.height ) );
    const UINT levels = desc.levels ? desc.levels : full;
    if ( levels > full || ( desc.depthStencil && levels != 1 ) )
        return E_INVALIDARG;
    if ( m_next > INT_MAX )
        return E_OUTOFMEMORY;

    D3D11_TEXTURE2D_DESC native{};
    native.Width = desc.width;
    native.Height = desc.height;
    native.MipLevels = levels;
    native.ArraySize = desc.cube ? 6 : 1;
    native.Format = layout.resource;
    native.SampleDesc.Count = 1;
    native.Usage = D3D11_USAGE_DEFAULT;
    if ( desc.cube ) native.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    if ( desc.sampleable ) native.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if ( desc.renderTarget ) native.BindFlags |= D3D11_BIND_RENDER_TARGET;
    if ( desc.depthStencil ) native.BindFlags |= D3D11_BIND_DEPTH_STENCIL;

    Entry entry;
    entry.desc = desc;
    entry.desc.levels = levels;
    HRESULT hr = device->CreateTexture2D( &native, nullptr, &entry.texture );
    if ( FAILED( hr ) ) return hr;
    for ( UINT i = 0; i < 2; ++i )
    {
        const auto format = i ? layout.srgb : layout.linear;
        if ( format == DXGI_FORMAT_UNKNOWN ) continue;
        if ( desc.sampleable )
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = desc.cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
            if ( desc.cube ) view.TextureCube.MipLevels = levels;
            else view.Texture2D.MipLevels = levels;
            hr = device->CreateShaderResourceView( entry.texture.Get(), &view, &entry.samples[i] );
            if ( FAILED( hr ) ) return hr;
        }
        if ( desc.renderTarget )
        {
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            hr = device->CreateRenderTargetView( entry.texture.Get(), &view, &entry.colors[i] );
            if ( FAILED( hr ) ) return hr;
        }
    }
    if ( desc.depthStencil )
    {
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};
        view.Format = layout.depth;
        view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        hr = device->CreateDepthStencilView( entry.texture.Get(), &view, &entry.depth );
        if ( FAILED( hr ) ) return hr;
    }
    // Publish only after all views exist. Zero is INVALID_SHADERAPI_TEXTURE_HANDLE.
    const int id = static_cast<int>( m_next );
    m_entries.emplace( id, std::move( entry ) );
    m_device = device;
    ++m_next;
    handle = id;
    return S_OK;
}
HRESULT TextureStore::Upload( ID3D11DeviceContext *context, int handle, const TextureUpload &data )
{
    const auto *entry = Find( handle );
    if ( !entry || !Owns( context ) ) return E_INVALIDARG;
    const auto &desc = entry->desc;
    if ( desc.depthStencil || data.format != desc.format ) return DXGI_ERROR_UNSUPPORTED;
    if ( data.level >= desc.levels || data.face >= ( desc.cube ? 6u : 1u ) || !data.width || !data.height )
        return E_INVALIDARG;
    const UINT width = std::max( 1u, desc.width >> data.level );
    const UINT height = std::max( 1u, desc.height >> data.level );
    if ( data.x >= width || data.y >= height || data.width > width - data.x || data.height > height - data.y )
        return E_INVALIDARG;

    const auto format = Layout( desc.format );
    const auto block = format.block;
    const bool whole = data.width == width && data.height == height;
    if ( !whole && ( data.x % block || data.y % block || data.width % block || data.height % block ) )
        return E_INVALIDARG;
    const UINT rowBytes = ( ( data.width + block - 1 ) / block ) * format.bytes;
    const UINT rows = ( data.height + block - 1 ) / block;
    const UINT pitch = data.pitch ? data.pitch : rowBytes;
    if ( pitch < rowBytes || data.bytes.size() < size_t( rows - 1 ) * pitch + rowBytes )
        return E_INVALIDARG;
    if ( desc.renderTarget && CheckOutputs( context, entry->texture.Get(), false ) )
        return DXGI_ERROR_INVALID_CALL;

    const D3D11_BOX box{ data.x, data.y, 0, data.x + data.width, data.y + data.height, 1 };
    // A null box covers the physical BC block even for a logical 1x1 or 2x2 mip.
    context->UpdateSubresource( entry->texture.Get(), D3D11CalcSubresource( data.level, data.face, desc.levels ),
                                whole ? nullptr : &box, data.bytes.data(), pitch, 0 );
    return S_OK;
}

HRESULT TextureStore::Bind( ID3D11DeviceContext *context, TextureStage stage, UINT slot, int handle, bool srgb )
{
    if ( !Owns( context ) || slot >= SlotCount || ( stage != TextureStage::Vertex && stage != TextureStage::Pixel ) )
        return E_INVALIDARG;
    ID3D11ShaderResourceView *view = nullptr;
    if ( handle )
    {
        const auto *entry = Find( handle );
        if ( !entry ) return E_INVALIDARG;
        view = entry->samples[srgb].Get();
        if ( !view ) return DXGI_ERROR_UNSUPPORTED;
        if ( ( entry->desc.renderTarget || entry->desc.depthStencil ) && CheckOutputs( context, entry->texture.Get(), false ) )
            return DXGI_ERROR_INVALID_CALL;
    }
    if ( stage == TextureStage::Vertex )
        context->VSSetShaderResources( slot, 1, &view );
    else
        context->PSSetShaderResources( slot, 1, &view );
    return S_OK;
}

void TextureStore::ForgetTargets()
{
    m_colors.fill( ColorTarget{} );
    m_depth = -2;
}

HRESULT TextureStore::SetTarget( ID3D11DeviceContext *context, UINT slot, ColorTarget color, int depthHandle,
                                 ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                                 ID3D11DepthStencilView *defaultDepth )
{
    if ( slot >= m_colors.size() ) return E_INVALIDARG;
    auto next = m_colors;
    next[slot] = color;
    return SetTargets( context, next, slot ? m_depth : depthHandle,
                       next[0].srgb ? srgb : linear, defaultDepth );
}

HRESULT TextureStore::SetTargets( ID3D11DeviceContext *context, std::span<const ColorTarget> colors,
                                  int depthHandle, ID3D11RenderTargetView *backBuffer,
                                  ID3D11DepthStencilView *defaultDepth )
{
    if ( !Owns( context ) || colors.size() > TargetCount ) return E_INVALIDARG;
    ID3D11RenderTargetView *targets[TargetCount]{};
    ID3D11DepthStencilView *depth = nullptr;
    for ( size_t i = 0; i < colors.size(); ++i )
    {
        const auto &binding = colors[i];
        // DX9 SetRenderTargetEx treats the back-buffer sentinel as disable on MRT 1+.
        if ( binding.handle == -2 || ( i > 0 && binding.handle == -1 ) ) continue;
        if ( binding.handle == -1 )
        {
            if ( !backBuffer ) return E_INVALIDARG;
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            backBuffer->GetDesc( &view );
            const bool srgb = view.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                              view.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
                              view.Format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
            if ( binding.srgb != srgb || view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D ||
                 view.Texture2D.MipSlice != 0 )
                return DXGI_ERROR_UNSUPPORTED;
            targets[i] = backBuffer;
        }
        else
        {
            const auto *entry = Find( binding.handle );
            if ( !entry || !entry->desc.renderTarget ) return E_INVALIDARG;
            targets[i] = entry->colors[binding.srgb].Get();
            if ( !targets[i] ) return DXGI_ERROR_UNSUPPORTED;
        }
    }
    if ( depthHandle == -1 )
    {
        if ( !defaultDepth ) return E_INVALIDARG;
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};
        defaultDepth->GetDesc( &view );
        if ( view.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice != 0 )
            return DXGI_ERROR_UNSUPPORTED;
        depth = defaultDepth;
    }
    else if ( depthHandle != -2 )
    {
        const auto *entry = Find( depthHandle );
        if ( !entry || !entry->depth ) return E_INVALIDARG;
        depth = entry->depth.Get();
    }

    // Validate all target dimensions and identities before changing a single slot.
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    ComPtr<ID3D11Resource> resources[TargetCount + 1];
    D3D11_TEXTURE2D_DESC first{};
    UINT count = 0;
    for ( size_t i = 0; i <= colors.size(); ++i )
    {
        ID3D11View *view = i == colors.size() ? static_cast<ID3D11View *>( depth ) : targets[i];
        if ( !view ) continue;
        ComPtr<ID3D11Device> owner;
        view->GetDevice( &owner );
        if ( owner.Get() != device.Get() ) return E_INVALIDARG;
        auto resource = ResourceOf( view );
        for ( UINT j = 0; j < count; ++j )
            if ( resources[j].Get() == resource.Get() ) return E_INVALIDARG;
        ComPtr<ID3D11Texture2D> texture;
        if ( FAILED( resource.As( &texture ) ) ) return DXGI_ERROR_UNSUPPORTED;
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc( &desc );
        if ( desc.ArraySize != 1 ) return DXGI_ERROR_UNSUPPORTED;
        if ( !count ) first = desc;
        else if ( desc.Width != first.Width || desc.Height != first.Height ||
                  desc.SampleDesc.Count != first.SampleDesc.Count || desc.SampleDesc.Quality != first.SampleDesc.Quality )
            return E_INVALIDARG;
        resources[count++] = std::move( resource );
    }
    for ( UINT i = 0; i < count; ++i )
        UnbindInputs( context, resources[i].Get() );
    context->OMSetRenderTargets( static_cast<UINT>( colors.size() ), targets, depth );
    ForgetTargets();
    for ( size_t i = 0; i < colors.size(); ++i )
        if ( targets[i] ) m_colors[i] = colors[i];
    m_depth = depthHandle;
    return S_OK;
}

HRESULT TextureStore::Destroy( ID3D11DeviceContext *context, int handle )
{
    if ( !Owns( context ) || handle <= 0 ) return E_INVALIDARG;
    const auto *entry = Find( handle );
    if ( !entry ) return S_FALSE;
    UnbindInputs( context, entry->texture.Get() );
    if ( entry->desc.renderTarget || entry->desc.depthStencil )
        CheckOutputs( context, entry->texture.Get(), true );
    for ( auto &color : m_colors )
        if ( color.handle == handle ) color = {};
    if ( m_depth == handle ) m_depth = -2;
    m_entries.erase( handle );
    return S_OK;
}

void TextureStore::Reset()
{
    ForgetTargets();
    m_entries.clear();
    m_device.Reset();
}
}
