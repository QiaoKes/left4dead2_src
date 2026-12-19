#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_perf_detail.h"
#include "native_resource_trace.h"
#include "native_api_trace.h"
#include <d3d11_1.h>
#include "native_textures.h"
#include "shaderapi/ishaderapi.h"
#include "texture_group_names.h"
#include <algorithm>
#include <bit>
#include <climits>
#include <initializer_list>
#include <cstdint>
#include <utility>
#include <cstring>
#include "pixelwriter.h"
#include "mathlib/mathlib.h"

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

// The Source color correction volume is BGRX. Use portable RGBA storage for
// volumes and explicitly preserve the X-channel sampling rule on every upload.
bool VolumeSwizzle( const TextureDesc &desc )
{
    return desc.depth > 1 && ( desc.format == IMAGE_FORMAT_BGRX8888 || desc.format == IMAGE_FORMAT_BGRA8888 );
}

bool Luminance( ImageFormat format )
{
    return format == IMAGE_FORMAT_I8 || format == IMAGE_FORMAT_IA88;
}

// Only formats with a PC byte converter in bitmap/colorconversion.cpp.
// Block codecs and floating point paths have separate stride/precision rules.
bool ByteDestination( ImageFormat format )
{
    switch ( format )
    {
    case IMAGE_FORMAT_RGBA8888:
    case IMAGE_FORMAT_BGRA8888:
    case IMAGE_FORMAT_BGRX8888:
    case IMAGE_FORMAT_BGR565:
    case IMAGE_FORMAT_I8:
    case IMAGE_FORMAT_IA88:
    case IMAGE_FORMAT_A8:
    case IMAGE_FORMAT_BGRX5551:
    case IMAGE_FORMAT_BGRA5551:
    case IMAGE_FORMAT_BGRA4444:
    case IMAGE_FORMAT_UV88:
    case IMAGE_FORMAT_UVWQ8888: return true;
    default: return false;
    }
}

bool ByteSource( ImageFormat format )
{
    switch ( format )
    {
    case IMAGE_FORMAT_ABGR8888:
    case IMAGE_FORMAT_ARGB8888:
    case IMAGE_FORMAT_RGB888:
    case IMAGE_FORMAT_BGR888:
    case IMAGE_FORMAT_RGB888_BLUESCREEN:
    case IMAGE_FORMAT_BGR888_BLUESCREEN:
    case IMAGE_FORMAT_UVLX8888: return true;
    default: return ByteDestination( format );
    }
}

ImageFormat CanonicalBlock( ImageFormat format )
{
    return format == IMAGE_FORMAT_DXT1_ONEBITALPHA ? IMAGE_FORMAT_DXT1 : format;
}

bool CanConvertRow( ImageFormat source, ImageFormat destination )
{
    // Frozen bitmap uses different scales in the two directions. Never
    // substitute an UNORM cast or route HDR through the 8-bit intermediate.
    if ( source == IMAGE_FORMAT_RGBA16161616F )
        return destination == IMAGE_FORMAT_RGBA16161616 || destination == IMAGE_FORMAT_RGBA32323232F;
    if ( source == IMAGE_FORMAT_RGBA16161616 )
        return destination == IMAGE_FORMAT_RGBA16161616F || ByteDestination( destination );
    return ByteSource( source ) && ByteDestination( destination );
}

Format Layout( ImageFormat format )
{
    switch ( format )
    {
    case IMAGE_FORMAT_A8: return { DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_A8_UNORM, 1 };
    case IMAGE_FORMAT_BGRX5551:
    case IMAGE_FORMAT_BGRA5551: return { DXGI_FORMAT_B5G5R5A1_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM, 2 };
    case IMAGE_FORMAT_BGRA4444: return { DXGI_FORMAT_B4G4R4A4_UNORM, DXGI_FORMAT_B4G4R4A4_UNORM, 2 };
    // Store replicated luminance so that filtering and sampling need no
    // per-material shader variant. CPU locks retain their original byte pitch.
    case IMAGE_FORMAT_I8:
    case IMAGE_FORMAT_IA88: return Layout( IMAGE_FORMAT_RGBA8888 );
    case IMAGE_FORMAT_BGR565: return { DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G6R5_UNORM, 2 };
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

HRESULT TextureFormats::Probe( ID3D11Device *device )
{
    if ( !device ) return E_INVALIDARG;
    m_ready = false;
    m_support.fill( {} );
    for ( int i = 0; i < NUM_IMAGE_FORMATS; ++i )
    {
        const auto format = static_cast<ImageFormat>( i );
        const auto layout = Layout( format );
        if ( !layout.bytes ) continue;
        UINT support = 0;
        if ( FAILED( device->CheckFormatSupport( layout.linear, &support ) ) ) continue;
        if ( layout.depth != DXGI_FORMAT_UNKNOWN )
        {
            UINT depth = 0;
            if ( FAILED( device->CheckFormatSupport( layout.depth, &depth ) ) || !( depth & D3D11_FORMAT_SUPPORT_DEPTH_STENCIL ) ) continue;
            support |= D3D11_FORMAT_SUPPORT_DEPTH_STENCIL;
        }
        if ( Luminance( format ) || format == IMAGE_FORMAT_BGRX5551 ) support &= ~D3D11_FORMAT_SUPPORT_RENDER_TARGET;
        m_support[i].linear = support;
        if ( layout.srgb != DXGI_FORMAT_UNKNOWN )
        {
            UINT srgb = 0;
            if ( FAILED( device->CheckFormatSupport( layout.srgb, &srgb ) ) ) continue;
            support &= srgb; // Allocate creates both views.
        }
        m_support[i].views = support;
    }
    const HRESULT hr = device->GetDeviceRemovedReason();
    m_ready = SUCCEEDED( hr );
    return hr;
}

ImageFormat TextureFormats::Nearest( ImageFormat requested, TextureUsage usage ) const
{
    return Resolve( requested, usage, nullptr );
}

ImageFormat TextureFormats::Resolve( ImageFormat requested, TextureUsage usage, const TextureDesc *allocation ) const
{
    if ( !m_ready || requested < 0 || requested >= NUM_IMAGE_FORMATS ) return IMAGE_FORMAT_UNKNOWN;
    if ( requested == IMAGE_FORMAT_NV_NULL ) return usage.renderTarget ? requested : IMAGE_FORMAT_UNKNOWN;
    auto first = [&]( std::initializer_list<ImageFormat> candidates ) {
        for ( const auto format : candidates )
        {
            const auto layout = Layout( format );
            UINT required = D3D11_FORMAT_SUPPORT_TEXTURE2D;
            if ( layout.depth != DXGI_FORMAT_UNKNOWN ) required |= D3D11_FORMAT_SUPPORT_DEPTH_STENCIL;
            else if ( usage.renderTarget ) required |= D3D11_FORMAT_SUPPORT_RENDER_TARGET;
            if ( usage.vertex || usage.filter ) required |= D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
            if ( ( m_support[format].linear & required ) != required ) continue;
            if ( allocation )
            {
                auto candidate = *allocation;
                candidate.format = format;
                const auto physical = VolumeSwizzle( candidate ) ? IMAGE_FORMAT_RGBA8888 : format;
                if ( candidate.sampleable ) required |= D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
                if ( candidate.cube ) required |= D3D11_FORMAT_SUPPORT_TEXTURECUBE;
                if ( candidate.depth > 1 ) required |= D3D11_FORMAT_SUPPORT_TEXTURE3D;
                if ( ( m_support[physical].views & required ) != required ) continue;
            }
            return format;
        }
        return IMAGE_FORMAT_UNKNOWN;
    };
    // Frozen colorformatdx8.cpp:100. Windows DXGI has no three-byte R8G8B8.
    switch ( requested )
    {
    case IMAGE_FORMAT_RGBA8888:
    case IMAGE_FORMAT_ABGR8888:
    case IMAGE_FORMAT_ARGB8888:
    case IMAGE_FORMAT_BGRA8888: return first( { IMAGE_FORMAT_BGRA8888, IMAGE_FORMAT_BGRA4444 } );
    case IMAGE_FORMAT_RGB888:
    case IMAGE_FORMAT_BGR888:
    case IMAGE_FORMAT_BGRX8888:
        return first( { IMAGE_FORMAT_BGRX8888, IMAGE_FORMAT_BGRA8888, IMAGE_FORMAT_BGR565,
                        IMAGE_FORMAT_BGRX5551, IMAGE_FORMAT_BGRA5551 } );
    case IMAGE_FORMAT_RGB565:
    case IMAGE_FORMAT_BGR565:
        return first( { IMAGE_FORMAT_BGR565, IMAGE_FORMAT_BGRX5551, IMAGE_FORMAT_BGRA5551,
                        IMAGE_FORMAT_BGRX8888, IMAGE_FORMAT_BGRA8888 } );
    case IMAGE_FORMAT_BGRX5551:
        return first( { IMAGE_FORMAT_BGRX5551, IMAGE_FORMAT_BGRA5551, IMAGE_FORMAT_BGR565,
                        IMAGE_FORMAT_BGRX8888, IMAGE_FORMAT_BGRA8888 } );
    case IMAGE_FORMAT_BGRA5551: return first( { requested, IMAGE_FORMAT_BGRA4444, IMAGE_FORMAT_BGRA8888 } );
    case IMAGE_FORMAT_BGRA4444:
    case IMAGE_FORMAT_A8:
    case IMAGE_FORMAT_I8:
    case IMAGE_FORMAT_IA88: return first( { requested, IMAGE_FORMAT_BGRA8888 } );
    case IMAGE_FORMAT_RGBA16161616: return first( { requested, IMAGE_FORMAT_RGBA16161616F } );
    case IMAGE_FORMAT_RGBA16161616F: return first( { requested, IMAGE_FORMAT_RGBA16161616 } );
    default: return first( { CanonicalBlock( requested ) } );
    }
}

bool TextureFormats::SupportsCompression() const
{
    for ( auto format : { IMAGE_FORMAT_DXT1, IMAGE_FORMAT_DXT3, IMAGE_FORMAT_DXT5 } )
        if ( Nearest( format, { false, false, false } ) != format ) return false;
    return true;
}

HRESULT TextureStore::InitializeFormats( ID3D11Device *device )
{
    if ( !device || ( m_device && device != m_device.Get() ) ) return E_INVALIDARG;
    if ( m_formats.m_ready ) return S_OK;
    const HRESULT hr = m_formats.Probe( device );
    if ( FAILED( hr ) ) return hr;
    m_device = device;
    return S_OK;
}

HRESULT TextureStore::CreateFromSource( ID3D11Device *device, const TextureDesc &requested, int &handle,
                                        bool vertexTexture, bool unfilterableOK, const char *traceName )
{
    handle = 0;
    const HRESULT hr = InitializeFormats( device );
    if ( FAILED( hr ) ) return hr;
    auto desc = requested;
    // texturedx8.cpp:183 passes UNFILTERABLE_OK directly, without negating it.
    const TextureUsage usage{ vertexTexture, desc.renderTarget || desc.depthStencil, unfilterableOK };
    desc.format = m_formats.Resolve( requested.format, usage, &requested );
    if ( desc.format == IMAGE_FORMAT_UNKNOWN ) return DXGI_ERROR_UNSUPPORTED;
    if ( Layout( desc.format ).depth != DXGI_FORMAT_UNKNOWN )
    {
        desc.depthStencil = true;
        desc.renderTarget = false;
    }
    const HRESULT result = Create( device, desc, handle, traceName );
    if ( SUCCEEDED( result ) ) Find( handle )->requested = requested.format;
    return result;
}

bool MakeTextureUpload( TextureUpload &upload, int level, int face, int x, int y, int z,
                        int width, int height, ImageFormat format, int stride, const void *data )
{
    if ( level < 0 || face < 0 || x < 0 || y < 0 || z < 0 || width <= 0 || height <= 0 ||
         width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         format < 0 || format >= NUM_IMAGE_FORMATS || stride < 0 || !data ) return false;
    // ImageFormatInfo reports zero bytes/pixel for BC. The true unit is a
    // 4x4 block, including a full block for each 1x1 or 2x2 mip tail.
    const auto layout = Layout( format );
    const UINT unit = layout.block == 4 ? layout.bytes : UINT( ImageLoader::SizeInBytes( format ) );
    const UINT rows = ( UINT( height ) + layout.block - 1 ) / layout.block;
    const UINT rowBytes = ( ( UINT( width ) + layout.block - 1 ) / layout.block ) * unit;
    const UINT pitch = stride ? UINT( stride ) : rowBytes;
    if ( !unit || pitch < rowBytes ) return false;
    const size_t bytes = size_t( rows - 1 ) * pitch + rowBytes;
    upload = { UINT( level ), UINT( face ), UINT( x ), UINT( y ), UINT( width ), UINT( height ), format,
               { static_cast<const std::byte *>( data ), bytes }, UINT( stride ), UINT( z ) };
    return true;
}

HRESULT TextureStore::CreateFrames( ID3D11Device *device, std::span<int> handles, int width, int height, int depth,
                                    ImageFormat format, int levels, int copies, int flags, const char *name, const char *group )
{
    std::fill( handles.begin(), handles.end(), INVALID_SHADERAPI_TEXTURE_HANDLE );
    if ( handles.empty() || handles.size() > INT_MAX || width <= 0 || height <= 0 || depth < 0 || levels < 0 )
        return E_INVALIDARG;
    if ( flags & ( TEXTURE_CREATE_DEPTHBUFFER | TEXTURE_CREATE_AUTOMIPMAP ) )
        return DXGI_ERROR_UNSUPPORTED;
    TextureDesc request{ UINT( width ), UINT( height ), UINT( levels ), format };
    request.cube = ( flags & TEXTURE_CREATE_CUBEMAP ) != 0;
    request.renderTarget = ( flags & TEXTURE_CREATE_RENDERTARGET ) != 0;
    request.depth = UINT( std::max( 1, depth ) );
    request.copies = UINT( std::max( 1, copies ) );
    const bool system = ( flags & TEXTURE_CREATE_SYSMEM ) != 0;
    if ( system )
    {
        // PC CSubDMgr locks a tightly packed, level-zero 2D surface. There
        // must be no driver-specific row padding and no GPU view.
        if ( request.cube || request.renderTarget || request.depth != 1 || request.copies != 1 || levels != 1 ||
             width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION )
            return DXGI_ERROR_UNSUPPORTED;
        const HRESULT hr = InitializeFormats( device );
        if ( FAILED( hr ) ) return hr;
        request.sampleable = false;
        request.format = m_formats.Nearest( format, { false, false, false } );
        const auto layout = Layout( request.format );
        if ( !layout.bytes || layout.depth != DXGI_FORMAT_UNKNOWN || layout.block != 1 )
            return DXGI_ERROR_UNSUPPORTED;
    }
    if ( request.renderTarget ) request.levels = 1;
    for ( size_t frame = 0; frame < handles.size(); ++frame )
    {
        HRESULT hr;
        if ( system )
        {
            Entry entry;
            entry.desc = request;
            entry.requested = format;
            const size_t bytes = size_t( width ) * height * ImageLoader::SizeInBytes( request.format );
            entry.systemPixels.reset( new ( std::nothrow ) std::byte[bytes] );
            hr = entry.systemPixels && m_next <= INT_MAX
                ? Publish( device, std::move( entry ), handles[frame] ) : E_OUTOFMEMORY;
        }
        else hr = CreateFromSource( device, request, handles[frame],
            ( flags & TEXTURE_CREATE_VERTEXTEXTURE ) != 0, ( flags & TEXTURE_CREATE_UNFILTERABLE_OK ) != 0, name );
        if ( FAILED( hr ) )
        {
            // No new frame is visible to a caller until this batch returns.
            for ( size_t i = 0; i < frame; ++i )
            {
                m_entries.erase( handles[i] );
                handles[i] = INVALID_SHADERAPI_TEXTURE_HANDLE;
            }
            return hr;
        }
        auto &identity = Find( handles[frame] )->identity;
        identity = { name ? name : "", group && *group ? group : TEXTURE_GROUP_UNACCOUNTED,
                     flags, int( handles.size() ), int( frame ) };
    }
    return S_OK;
}

HRESULT TextureStore::CreatePairedDepth( ID3D11Device *device, int &handle, ImageFormat color, int width, int height,
                                         const char *name, bool sampleable )
{
    handle = INVALID_SHADERAPI_TEXTURE_HANDLE;
    if ( width <= 0 || height <= 0 ) return E_INVALIDARG;
    HRESULT hr = InitializeFormats( device );
    if ( FAILED( hr ) ) return hr;
    if ( m_formats.Nearest( color, { false, true, false } ) == IMAGE_FORMAT_UNKNOWN ) return DXGI_ERROR_UNSUPPORTED;
    // The input describes the paired color target. The native stencil mode is D24S8.
    TextureDesc depth{ UINT( width ), UINT( height ), 1, IMAGE_FORMAT_NV_DST24, false, false, true, sampleable };
    hr = CreateFromSource( device, depth, handle, false, false, name );
    if ( SUCCEEDED( hr ) ) Find( handle )->identity.name = name ? name : "";
    return hr;
}

const TextureIdentity *TextureStore::Identity( int handle ) const
{
    const auto *entry = Find( handle );
    return entry ? &entry->identity : nullptr;
}

ImageFormat TextureStore::RequestedFormat( int handle ) const
{
    const auto *entry = Find( handle );
    return entry ? entry->requested : IMAGE_FORMAT_UNKNOWN;
}

const TextureStore::Entry *TextureStore::Find( int handle ) const
{
    const auto it = m_entries.find( handle );
    return it == m_entries.end() ? nullptr : &it->second;
}

TextureStore::Entry *TextureStore::Find( int handle )
{
    return const_cast<Entry *>( std::as_const( *this ).Find( handle ) );
}

HRESULT TextureStore::Modify( int handle )
{
    if ( m_lock.handle )
    {
        m_modified = INVALID_SHADERAPI_TEXTURE_HANDLE;
        return DXGI_ERROR_INVALID_CALL;
    }
    auto *entry = Find( handle );
    if ( !entry )
    {
        m_modified = INVALID_SHADERAPI_TEXTURE_HANDLE;
        return E_INVALIDARG;
    }
    m_modified = handle;
    entry->switchNeeded = entry->desc.copies > 1;
    return S_OK;
}

HRESULT TextureStore::LockSystem( int handle, void *&pixels )
{
    pixels = nullptr;
    auto *entry = Find( handle );
    if ( !entry || !entry->systemPixels ) return E_INVALIDARG;
    if ( entry->systemLocked ) return DXGI_ERROR_INVALID_CALL;
    entry->systemLocked = true;
    pixels = entry->systemPixels.get();
    return S_OK;
}

HRESULT TextureStore::UnlockSystem( int handle )
{
    auto *entry = Find( handle );
    if ( !entry || !entry->systemPixels ) return E_INVALIDARG;
    if ( !entry->systemLocked ) return DXGI_ERROR_INVALID_CALL;
    entry->systemLocked = false;
    return S_OK;
}

HRESULT TextureStore::UpdateSurface( ID3D11DeviceContext *context, int dst, int src,
                                     int left, int top, int right, int bottom )
{
    const auto *from = Find( src );
    const auto *to = Find( dst );
    if ( !from || !to || !from->systemPixels || !to->texture || to->desc.depth != 1 || to->desc.cube ||
         from->desc.format != to->desc.format || left < 0 || top < 0 || right <= left || bottom <= top ||
         UINT( right ) > from->desc.width || UINT( bottom ) > from->desc.height ) return E_INVALIDARG;
    if ( from->systemLocked ) return DXGI_ERROR_INVALID_CALL;
    // 491f7e1 shaderapidx8.cpp:9600 uses RECT{x,y,w,h} and POINT{0,0}.
    const UINT unit = ImageLoader::SizeInBytes( from->desc.format );
    const UINT pitch = from->desc.width * unit;
    const auto *start = from->systemPixels.get() + size_t( top ) * pitch + size_t( left ) * unit;
    TextureUpload data;
    if ( !MakeTextureUpload( data, 0, 0, 0, 0, 0, right - left, bottom - top, from->desc.format, pitch, start ) )
        return E_INVALIDARG;
    return Upload( context, dst, data );
}

HRESULT TextureStore::UploadModified( ID3D11DeviceContext *context, TextureUpload data )
{
    auto *entry = Find( m_modified );
    if ( !entry || !Owns( context ) ) return E_INVALIDARG;
    if ( m_lock.handle ) return DXGI_ERROR_INVALID_CALL;
    if ( data.level >= entry->desc.levels ) return S_FALSE;
    if ( !entry->desc.cube ) data.face = 0;
    entry->BeginWrite( context );
    return Upload( context, m_modified, data );
}

HRESULT TextureStore::LockModified( ID3D11DeviceContext *context, UINT level, UINT face,
                                    UINT x, UINT y, UINT width, UINT height, CPixelWriter &writer )
{
    auto *entry = Find( m_modified );
    if ( !entry || !Owns( context ) || level >= entry->desc.levels ) return E_INVALIDARG;
    if ( m_lock.handle ) return DXGI_ERROR_INVALID_CALL;
    // DX9 advances before GetSurfaceFromTexture/LockRect, even if the lock fails.
    entry->BeginWrite( context );
    return Lock( context, m_modified, level, entry->desc.cube ? face : 0, x, y, width, height, writer );
}

void TextureStore::Entry::BeginWrite( ID3D11DeviceContext *context )
{
    if ( !switchNeeded ) return;
    // AdvanceCurrentCopy unbinds both shader stages once per Modify, not once
    // per face, mip or Z slice. The active storage always stays in the entry.
    UnbindInputs( context, texture.Get() );
    std::swap( static_cast<Storage &>( *this ), spare[nextSpare] );
    nextSpare = ( nextSpare + 1 ) % ( desc.copies - 1 );
    switchNeeded = false;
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

HRESULT TextureStore::Publish( ID3D11Device *device, Entry &&entry, int &handle )
{
    // Publish only after all required views exist. Zero is INVALID_SHADERAPI_TEXTURE_HANDLE.
    const int id = static_cast<int>( m_next );
    m_entries.emplace( id, std::move( entry ) );
    m_device = device;
    ++m_next;
    handle = id;
    return S_OK;
}

HRESULT TextureStore::Create( ID3D11Device *device, const TextureDesc &requested, int &handle, const char *traceName )
{
    handle = 0;
    TextureDesc desc = requested;
    if ( !desc.depth ) desc.depth = 1; // CreateTextures accepts 0 for a 2D texture.
    if ( !device || ( m_device && device != m_device.Get() ) || !desc.width || !desc.height ||
         desc.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || desc.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         ( desc.cube && desc.width != desc.height ) || ( desc.renderTarget && desc.depthStencil ) ||
         !( desc.sampleable || desc.renderTarget || desc.depthStencil ) )
        return E_INVALIDARG;
    if ( !desc.copies ) desc.copies = 1;
    if ( desc.copies > UCHAR_MAX ) return E_INVALIDARG;
    if ( desc.copies > 1 && ( desc.renderTarget || desc.depthStencil ) ) return DXGI_ERROR_UNSUPPORTED;
    const bool volume = desc.depth > 1;
    if ( volume && ( desc.cube || desc.renderTarget || desc.depthStencil ||
         std::max( { desc.width, desc.height, desc.depth } ) > D3D11_REQ_TEXTURE3D_U_V_OR_W_DIMENSION ) )
        return E_INVALIDARG;
    if ( m_next > INT_MAX )
        return E_OUTOFMEMORY;
    Entry entry;
    entry.desc = desc;
    entry.requested = requested.format;
    // _rt_ShadowDummy has its own lifetime and size. The flashlight pass
    // supplies a separate depth texture; no color storage or sampling exists.
    if ( desc.format == IMAGE_FORMAT_NV_NULL )
    {
        if ( !desc.renderTarget || desc.cube || desc.levels != 1 ) return E_INVALIDARG;
        entry.desc.sampleable = false;
        return Publish( device, std::move( entry ), handle );
    }
    // GetNearestD3DColorFormat at 491f7e1 resolves these RT requests to
    // A8R8G8B8 and R5G6B5. Describe and uploads use the actual byte order.
    if ( desc.renderTarget && desc.format == IMAGE_FORMAT_ARGB8888 ) entry.desc.format = IMAGE_FORMAT_BGRA8888;
    if ( desc.renderTarget && desc.format == IMAGE_FORMAT_RGB565 ) entry.desc.format = IMAGE_FORMAT_BGR565;
    if ( desc.renderTarget && ( Luminance( desc.format ) || desc.format == IMAGE_FORMAT_BGRX5551 ) )
        return DXGI_ERROR_UNSUPPORTED;
    const auto layout = Layout( VolumeSwizzle( desc ) ? IMAGE_FORMAT_RGBA8888 : entry.desc.format );
    if ( !layout.bytes || ( desc.cube && ( desc.renderTarget || desc.depthStencil ) ) ||
         ( ( desc.renderTarget || volume ) && layout.block != 1 ) )
        return DXGI_ERROR_UNSUPPORTED;
    if ( desc.depthStencil != ( layout.depth != DXGI_FORMAT_UNKNOWN ) )
        return E_INVALIDARG;
    const UINT full = std::bit_width( std::max( { desc.width, desc.height, desc.depth } ) );
    const UINT levels = desc.levels ? desc.levels : full;
    if ( levels > full || ( desc.depthStencil && levels != 1 ) )
        return E_INVALIDARG;
    entry.desc.levels = levels;
    HRESULT hr = Allocate( device, entry.desc, entry, traceName );
    if ( FAILED( hr ) ) return hr;
    if ( desc.copies > 1 )
    {
        entry.spare.reset( new ( std::nothrow ) Storage[desc.copies - 1] );
        if ( !entry.spare ) return E_OUTOFMEMORY;
        for ( UINT i = 0; i < desc.copies - 1; ++i )
        {
            hr = Allocate( device, entry.desc, entry.spare[i], traceName );
            if ( FAILED( hr ) ) return hr;
        }
    }
    return Publish( device, std::move( entry ), handle );
}

HRESULT TextureStore::Allocate( ID3D11Device *device, const TextureDesc &desc, Storage &storage, const char *traceName )
{
    PerfDetail::Scope measured( PerfDetail::Texture );
    const bool volume = desc.depth > 1;
    const auto layout = Layout( VolumeSwizzle( desc ) ? IMAGE_FORMAT_RGBA8888 : desc.format );
    const UINT levels = desc.levels;
    HRESULT hr;
    if ( volume )
    {
        D3D11_TEXTURE3D_DESC native{};
        native.Width = desc.width;
        native.Height = desc.height;
        native.Depth = desc.depth;
        native.MipLevels = levels;
        native.Format = layout.resource;
        native.Usage = D3D11_USAGE_DEFAULT;
        native.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture3D> texture;
        hr = device->CreateTexture3D( &native, nullptr, &texture );
        storage.texture = std::move( texture );
    }
    else
    {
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
        ComPtr<ID3D11Texture2D> texture;
        hr = device->CreateTexture2D( &native, nullptr, &texture );
        storage.texture = std::move( texture );
    }
    if ( FAILED( hr ) ) return hr;
    if ( ResourceTrace::Enabled() )
    {
        uint64_t bytes = 0;
        const auto blocks = [&]( UINT n ) { return ( n + layout.block - 1 ) / layout.block; };
        for ( UINT mip = 0; mip < levels; ++mip )
            bytes += uint64_t( blocks( std::max( 1u, desc.width >> mip ) ) ) *
                     blocks( std::max( 1u, desc.height >> mip ) ) * std::max( 1u, desc.depth >> mip ) * layout.bytes;
        ResourceTrace::Lifetime::Attach( storage.texture.Get(), desc.cube ? bytes * 6 : bytes, false, traceName );
    }
    for ( UINT i = 0; i < 2; ++i )
    {
        const auto format = i ? layout.srgb : layout.linear;
        if ( format == DXGI_FORMAT_UNKNOWN ) continue;
        if ( desc.sampleable )
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = volume ? D3D11_SRV_DIMENSION_TEXTURE3D :
                desc.cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
            if ( volume ) view.Texture3D.MipLevels = levels;
            else if ( desc.cube ) view.TextureCube.MipLevels = levels;
            else view.Texture2D.MipLevels = levels;
            hr = device->CreateShaderResourceView( storage.texture.Get(), &view, &storage.samples[i] );
            if ( FAILED( hr ) ) return hr;
        }
        if ( desc.renderTarget )
        {
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            hr = device->CreateRenderTargetView( storage.texture.Get(), &view, &storage.colors[i] );
            if ( FAILED( hr ) ) return hr;
        }
    }
    // PC D3DRS_SRGBWRITEENABLE / D3DSAMP_SRGBTEXTURE can remain set
    // across format changes. These formats carry linear values only. Keep
    // the requested bit in TargetBindings but use the same physical view.
    if ( desc.depthStencil || desc.format == IMAGE_FORMAT_A8 || desc.format == IMAGE_FORMAT_R32F ||
         desc.format == IMAGE_FORMAT_RGBA16161616 || desc.format == IMAGE_FORMAT_RGBA16161616F ||
         desc.format == IMAGE_FORMAT_RGBA32323232F )
    {
        storage.samples[1] = storage.samples[0];
        storage.colors[1] = storage.colors[0];
    }
    if ( desc.depthStencil )
    {
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};
        view.Format = layout.depth;
        view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        hr = device->CreateDepthStencilView( storage.texture.Get(), &view, &storage.depth );
        if ( FAILED( hr ) ) return hr;
    }
    return S_OK;
}

namespace
{
// Bitmap's PC block codecs require tightly packed rows and a whole image.
// Only invoke them for a caller-requested format change. Identical BC formats
// stay compressed all the way through UpdateSubresource.
HRESULT ConvertBlockImage( const TextureUpload &src, ImageFormat dstFormat,
                            TextureUpload &out, std::unique_ptr<std::byte[]> &pixels )
{
    const auto source = CanonicalBlock( src.format );
    const auto target = CanonicalBlock( dstFormat );
    const auto in = Layout( source );
    const auto dst = Layout( target );
    if ( src.depth != 1 || ( src.width > 4 && src.width % 4 ) || ( src.height > 4 && src.height % 4 ) ||
         ( in.block == 4 ) == ( dst.block == 4 ) ) return DXGI_ERROR_UNSUPPORTED;
    if ( in.block == 4 )
    {
        if ( source == IMAGE_FORMAT_DXT3 ) return DXGI_ERROR_UNSUPPORTED;
        if ( ( source == IMAGE_FORMAT_ATI1N || source == IMAGE_FORMAT_ATI2N ) && target != IMAGE_FORMAT_BGRA8888 )
            return DXGI_ERROR_UNSUPPORTED;
        if ( target != IMAGE_FORMAT_BGRA8888 && target != IMAGE_FORMAT_BGRX8888 && target != IMAGE_FORMAT_RGBA8888 &&
             target != IMAGE_FORMAT_BGRA4444 && target != IMAGE_FORMAT_BGRA5551 && target != IMAGE_FORMAT_BGR565 &&
             target != IMAGE_FORMAT_BGRX5551 ) return DXGI_ERROR_UNSUPPORTED;
    }
    else if ( target == IMAGE_FORMAT_ATI1N || target == IMAGE_FORMAT_ATI2N )
    {
        if ( source != IMAGE_FORMAT_ARGB8888 ) return DXGI_ERROR_UNSUPPORTED;
    }
    else if ( source != IMAGE_FORMAT_RGBA8888 && source != IMAGE_FORMAT_BGRA8888 &&
              source != IMAGE_FORMAT_RGB888 && source != IMAGE_FORMAT_BGRX8888 ) return DXGI_ERROR_UNSUPPORTED;

    const UINT unit = in.block == 4 ? in.bytes : UINT( ImageLoader::SizeInBytes( source ) );
    const UINT row = ( ( src.width + in.block - 1 ) / in.block ) * unit;
    const UINT rows = ( src.height + in.block - 1 ) / in.block;
    const UINT stride = src.pitch ? src.pitch : row;
    const size_t bytes = size_t( rows - 1 ) * stride + row;
    if ( stride < row || bytes > src.bytes.size() || ( src.slicePitch && src.slicePitch < bytes ) )
        return E_INVALIDARG;
    const auto *input = reinterpret_cast<const unsigned char *>( src.bytes.data() );
    std::unique_ptr<unsigned char[]> packed;
    if ( row != stride || ( reinterpret_cast<uintptr_t>( input ) & 3 ) )
    {
        packed.reset( new ( std::nothrow ) unsigned char[size_t( rows ) * row] );
        if ( !packed ) return E_OUTOFMEMORY;
        for ( UINT y = 0; y < rows; ++y )
            std::memcpy( packed.get() + size_t( y ) * row, input + size_t( y ) * stride, row );
        input = packed.get();
    }
    const UINT outputRow = ( ( src.width + dst.block - 1 ) / dst.block ) * dst.bytes;
    const size_t size = size_t( outputRow ) * ( ( src.height + dst.block - 1 ) / dst.block );
    pixels.reset( new ( std::nothrow ) std::byte[size] );
    if ( !pixels ) return E_OUTOFMEMORY;
    if ( !ImageLoader::ConvertImageFormat( input, source, reinterpret_cast<unsigned char *>( pixels.get() ),
                                          target, src.width, src.height ) ) return DXGI_ERROR_UNSUPPORTED;
    out = src;
    out.format = dstFormat;
    out.pitch = outputRow;
    out.slicePitch = 0;
    out.bytes = { pixels.get(), size };
    return S_OK;
}
}

HRESULT TextureStore::Upload( ID3D11DeviceContext *context, int handle, const TextureUpload &data )
{
    PerfDetail::Scope measured( PerfDetail::Upload );
    auto *entry = Find( handle );
    if ( !entry || !Owns( context ) ) return E_INVALIDARG;
    if ( m_lock.handle == handle || entry->systemLocked ) return DXGI_ERROR_INVALID_CALL;
    const auto &desc = entry->desc;
    if ( !entry->texture || desc.depthStencil ) return DXGI_ERROR_UNSUPPORTED;
    if ( data.level >= desc.levels || data.face >= ( desc.cube ? 6u : 1u ) || !data.width || !data.height )
        return E_INVALIDARG;
    const UINT width = std::max( 1u, desc.width >> data.level );
    const UINT height = std::max( 1u, desc.height >> data.level );
    const UINT depth = std::max( 1u, desc.depth >> data.level );
    if ( !data.depth || data.z >= depth || data.depth > depth - data.z ) return E_INVALIDARG;
    if ( data.x >= width || data.y >= height || data.width > width - data.x || data.height > height - data.y )
        return E_INVALIDARG;

    const auto format = Layout( desc.format );
    const auto block = format.block;
    const bool whole = data.width == width && data.height == height && data.depth == depth;
    if ( !whole && ( data.x % block || data.y % block || data.width % block || data.height % block ) )
        return E_INVALIDARG;
    if ( CanonicalBlock( data.format ) != CanonicalBlock( desc.format ) &&
         ( block == 4 || Layout( data.format ).block == 4 ) )
    {
        TextureUpload converted;
        std::unique_ptr<std::byte[]> pixels;
        const HRESULT hr = ConvertBlockImage( data, desc.format, converted, pixels );
        if ( FAILED( hr ) ) return hr;
        return Upload( context, handle, converted );
    }
    const bool luminance = Luminance( desc.format );
    const bool opaqueBit = desc.format == IMAGE_FORMAT_BGRX5551;
    const bool convert = CanonicalBlock( data.format ) != CanonicalBlock( desc.format ) || VolumeSwizzle( desc ) ||
                         luminance || opaqueBit;
    if ( convert && !CanConvertRow( data.format, desc.format ) ) return DXGI_ERROR_UNSUPPORTED;
    const UINT sourceBytes = convert ? UINT( ImageLoader::SizeInBytes( data.format ) ) : format.bytes;
    const UINT rowBytes = ( ( data.width + block - 1 ) / block ) * sourceBytes;
    const UINT rows = ( data.height + block - 1 ) / block;
    UINT pitch = data.pitch ? data.pitch : rowBytes;
    const size_t sliceBytes = size_t( rows - 1 ) * pitch + rowBytes;
    const size_t stride = data.slicePitch ? data.slicePitch : size_t( rows ) * pitch;
    if ( pitch < rowBytes || stride < sliceBytes || ( data.depth > 1 && stride > UINT_MAX ) ||
         data.bytes.size() < size_t( data.depth - 1 ) * stride + sliceBytes ) return E_INVALIDARG;
    if ( desc.renderTarget && IsOutput( context, handle, entry->texture.Get() ) )
        return DXGI_ERROR_INVALID_CALL;

    const std::byte *source = data.bytes.data();
    UINT slicePitch = data.depth > 1 ? UINT( stride ) : 0;
    std::unique_ptr<std::byte[]> converted;
    if ( convert )
    {
        const auto destination = VolumeSwizzle( desc ) || luminance ? IMAGE_FORMAT_RGBA8888 : desc.format;
        std::unique_ptr<unsigned char[]> intensity;
        if ( luminance && data.format != desc.format )
        {
            intensity.reset( new ( std::nothrow ) unsigned char[data.width * ImageLoader::SizeInBytes( desc.format )] );
            if ( !intensity ) return E_OUTOFMEMORY;
        }
        const UINT outputPitch = data.width * format.bytes;
        const size_t packed = size_t( rows ) * outputPitch;
        if ( data.depth > 1 && packed > UINT_MAX ) return E_INVALIDARG;
        converted.reset( new ( std::nothrow ) std::byte[size_t( data.depth ) * packed] );
        if ( !converted ) return E_OUTOFMEMORY;
        // Packed and HDR converters read 16-bit elements. Source rows may start
        // at an odd byte even if the first row is aligned.
        std::unique_ptr<unsigned char[]> aligned;
        if ( ( sourceBytes == 2 || sourceBytes == 8 ) && ( ( reinterpret_cast<std::uintptr_t>( source ) | pitch | stride ) & 1 ) )
        {
            aligned.reset( new ( std::nothrow ) unsigned char[rowBytes] );
            if ( !aligned ) return E_OUTOFMEMORY;
        }
        for ( UINT z = 0; z < data.depth; ++z )
            for ( UINT y = 0; y < rows; ++y )
            {
                const auto *src = reinterpret_cast<const unsigned char *>( source + size_t( z ) * stride + size_t( y ) * pitch );
                if ( aligned )
                {
                    std::memcpy( aligned.get(), src, rowBytes );
                    src = aligned.get();
                }
                auto *dst = reinterpret_cast<unsigned char *>( converted.get() + size_t( z ) * packed + size_t( y ) * outputPitch );
                if ( destination == IMAGE_FORMAT_BGRX8888 ) std::memset( dst, 255, outputPitch );
                // One row keeps all stride arithmetic in size_t outside bitmap.
                if ( intensity )
                {
                    if ( !ImageLoader::ConvertImageFormat( src, data.format, intensity.get(), desc.format, data.width, 1 ) )
                        return DXGI_ERROR_UNSUPPORTED;
                    src = intensity.get();
                }
                if ( !ImageLoader::ConvertImageFormat( src, intensity ? desc.format : data.format, dst, destination, data.width, 1 ) )
                    return DXGI_ERROR_UNSUPPORTED;
                if ( opaqueBit )
                    for ( UINT x = 1; x < outputPitch; x += 2 ) dst[x] |= 0x80;
                if ( VolumeSwizzle( desc ) && desc.format == IMAGE_FORMAT_BGRX8888 )
                    for ( UINT x = 3; x < outputPitch; x += 4 ) dst[x] = 255;
            }
        source = converted.get();
        pitch = outputPitch;
        slicePitch = data.depth > 1 ? UINT( packed ) : 0;
    }
    const D3D11_BOX box{ data.x, data.y, data.z, data.x + data.width, data.y + data.height, data.z + data.depth };
    // A null box must cover every slice, not just the entire XY rectangle.
    entry->BeginWrite( context );
    context->UpdateSubresource( entry->texture.Get(), D3D11CalcSubresource( data.level, data.face, desc.levels ),
                                whole ? nullptr : &box, source, pitch, slicePitch );
    if ( ResourceTrace::Enabled() )
    {
        const auto bytes = uint64_t( ( data.width + block - 1 ) / block ) * rows * data.depth * format.bytes;
        ResourceTrace::TextureUpload( bytes );
        ResourceTrace::Lifetime::Upload( entry->texture.Get(), bytes );
    }
    return S_OK;
}

HRESULT TextureStore::Lock( ID3D11DeviceContext *context, int handle, UINT level, UINT face,
                            UINT x, UINT y, UINT width, UINT height, CPixelWriter &writer )
{
    if ( m_lock.handle ) return DXGI_ERROR_INVALID_CALL;
    auto *entry = Find( handle );
    if ( !entry || !Owns( context ) || !width || !height ) return E_INVALIDARG;
    const auto &desc = entry->desc;
    if ( level >= desc.levels || face >= ( desc.cube ? 6u : 1u ) ) return E_INVALIDARG;
    const UINT mipWidth = std::max( 1u, desc.width >> level );
    const UINT mipHeight = std::max( 1u, desc.height >> level );
    if ( x >= mipWidth || y >= mipHeight || width > mipWidth - x || height > mipHeight - y ) return E_INVALIDARG;
    const auto layout = Layout( desc.format );
    // UV88 and IA88 expose raw lock bytes without a CPixelWriter codec.
    if ( !entry->texture || desc.depth != 1 || desc.depthStencil || desc.renderTarget ||
         layout.block != 1 ) return DXGI_ERROR_UNSUPPORTED;
    const UINT pitch = width * ( Luminance( desc.format ) ? UINT( ImageLoader::SizeInBytes( desc.format ) ) : layout.bytes );
    if ( pitch > USHRT_MAX ) return DXGI_ERROR_UNSUPPORTED; // CPixelWriter::m_BytesPerRow

    // Lightmap updates may lock a full page, seek, and write only a few texels.
    // Read the rectangle first. A compact CPU copy avoids driver pitch truncation
    // and leaves no resource mapped across callbacks, destruction or shutdown.
    D3D11_TEXTURE2D_DESC stagingDesc{};
    stagingDesc.Width = width;
    stagingDesc.Height = height;
    stagingDesc.MipLevels = stagingDesc.ArraySize = stagingDesc.SampleDesc.Count = 1;
    stagingDesc.Format = layout.resource;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    HRESULT hr = m_device->CreateTexture2D( &stagingDesc, nullptr, &staging );
    if ( FAILED( hr ) ) return hr;
    ResourceTrace::Lifetime::Attach( staging.Get(), uint64_t( pitch ) * height, false, "texture_lock_staging" );
    std::unique_ptr<std::byte[]> pixels( new ( std::nothrow ) std::byte[size_t( pitch ) * height] );
    if ( !pixels ) return E_OUTOFMEMORY;
    const D3D11_BOX box{ x, y, 0, x + width, y + height, 1 };
    entry->BeginWrite( context );
    context->CopySubresourceRegion( staging.Get(), 0, 0, 0, 0, entry->texture.Get(),
                                    D3D11CalcSubresource( level, face, desc.levels ), &box );
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = context->Map( staging.Get(), 0, D3D11_MAP_READ, 0, &mapped );
    if ( FAILED( hr ) ) return hr;
    for ( UINT row = 0; row < height; ++row )
    {
        const auto *src = static_cast<const std::byte *>( mapped.pData ) + size_t( row ) * mapped.RowPitch;
        auto *dst = pixels.get() + size_t( row ) * pitch;
        if ( desc.format == IMAGE_FORMAT_I8 )
            for ( UINT i = 0; i < width; ++i ) dst[i] = src[4 * i];
        else if ( desc.format == IMAGE_FORMAT_IA88 )
            for ( UINT i = 0; i < width; ++i )
            {
                dst[2 * i] = src[4 * i];
                dst[2 * i + 1] = src[4 * i + 3];
            }
        else std::memcpy( dst, src, pitch );
    }
    context->Unmap( staging.Get(), 0 );
    m_lock = { handle, level, face, x, y, width, height, pitch, std::move( pixels ) };
    if ( desc.format == IMAGE_FORMAT_UV88 || desc.format == IMAGE_FORMAT_IA88 )
        writer.SetRawPixelMemory( m_lock.pixels.get(), static_cast<unsigned short>( pitch ) );
    else writer.SetPixelMemory( desc.format, m_lock.pixels.get(), pitch );
    return S_OK;
}

HRESULT TextureStore::Unlock( ID3D11DeviceContext *context )
{
    if ( !m_lock.handle ) return S_FALSE;
    if ( !Owns( context ) ) return E_INVALIDARG;
    const auto *entry = Find( m_lock.handle );
    if ( !entry ) return DXGI_ERROR_INVALID_CALL;
    auto rect = std::exchange( m_lock, LockedRect{} );
    const TextureUpload upload{ rect.level, rect.face, rect.x, rect.y, rect.width, rect.height, entry->desc.format,
                                { rect.pixels.get(), size_t( rect.pitch ) * rect.height }, rect.pitch };
    return Upload( context, rect.handle, upload );
}

uint64_t TextureStore::TraceId( int handle ) const
{
    const auto *entry = Find( handle );
    return entry ? ResourceTrace::Lifetime::Number( entry->texture.Get() ) : 0;
}

HRESULT TextureStore::Bind( ID3D11DeviceContext *context, TextureStage stage, UINT slot, int handle, bool srgb )
{
    return BindRange( context, stage, slot, { &handle, 1 }, srgb ? 1u : 0u );
}

// Mask bits are relative to first. Include null views to clear stale slots.
HRESULT TextureStore::BindRange( ID3D11DeviceContext *context, TextureStage stage, UINT first,
                                 std::span<const int> handles, UINT srgbMask )
{
    if ( !Owns( context ) || first >= SlotCount || handles.size() > 32 || handles.empty() || handles.size() > SlotCount - first ||
         ( stage != TextureStage::Vertex && stage != TextureStage::Pixel ) ) return E_INVALIDARG;
    ID3D11ShaderResourceView *views[32]{};
    for ( UINT i = 0; i < handles.size(); ++i )
    {
        const int handle = handles[i];
        if ( !handle ) continue;
        const auto *entry = Find( handle );
        if ( !entry ) return E_INVALIDARG;
        views[i] = entry->samples[(srgbMask >> i) & 1u].Get();
        if ( !views[i] ) return DXGI_ERROR_UNSUPPORTED;
        if ( ( entry->desc.renderTarget || entry->desc.depthStencil ) && IsOutput( context, handle, entry->texture.Get() ) )
            return DXGI_ERROR_INVALID_CALL;
    }
    ApiTrace::Range( stage == TextureStage::Vertex ? ApiTrace::VSrv : ApiTrace::PSrv, first, UINT( handles.size() ), views );
    if ( stage == TextureStage::Vertex )
        context->VSSetShaderResources( first, UINT( handles.size() ), views );
    else
        context->PSSetShaderResources( first, UINT( handles.size() ), views );
    return S_OK;
}

bool TextureStore::IsOutput( ID3D11DeviceContext *context, int handle, ID3D11Resource *resource )
{
    for ( auto &color : m_expanded )
    {
        if ( color.handle != handle ) continue;
        if ( CheckOutputs( context, color.texture.Get(), false ) ) return true;
        // A direct ClearState / OM unbind can precede a subsequent sample.
        StoreColor( context, color );
        break;
    }
    return CheckOutputs( context, resource, false );
}

void TextureStore::StoreColor( ID3D11DeviceContext *context, ExpandedColor &color )
{
    if ( !color.handle ) return;
    const auto *entry = Find( color.handle );
    const D3D11_BOX box{ 0, 0, 0, entry->desc.width, entry->desc.height, 1 };
    context->CopySubresourceRegion( entry->texture.Get(), 0, 0, 0, 0, color.texture.Get(), 0, &box );
    color.handle = 0;
    m_spare[&color - m_expanded.data()] = std::move( color );
    color = {};
}

TargetBindings TextureStore::CurrentTargets( ID3D11DeviceContext *context ) const
{
    if ( !Owns( context ) ) return {};
    // Never resurrect a detached MRT or DSV when applying an incremental
    // SetRenderTargetEx after ClearState, an external OM change, or a flip.
    auto current = m_bound;
    ID3D11RenderTargetView *views[TargetCount]{};
    ComPtr<ID3D11DepthStencilView> depth;
    context->OMGetRenderTargets( TargetCount, views, &depth );
    for ( UINT i = 0; i < TargetCount; ++i )
    {
        auto &binding = current.colors[i];
        if ( const auto *entry = Find( binding.handle ) )
        {
            auto *expected = m_expanded[i].view ? m_expanded[i].view.Get() : entry->colors[binding.srgb].Get();
            if ( expected != views[i] ) binding = {}; // NV_NULL deliberately matches a null view.
        }
        else if ( !views[i] ) binding = {};
        if ( views[i] ) views[i]->Release();
    }
    const auto *entry = Find( current.depth );
    if ( !depth || ( entry && depth.Get() != entry->depth.Get() ) ) current.depth = -2;
    return current;
}

HRESULT TextureStore::ApplySrgbWrite( ID3D11DeviceContext *context, bool enabled,
                                      ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                                      ID3D11DepthStencilView *defaultDepth )
{
    // CurrentTargets only removes stale bindings. If even the full set
    // matches, no live subset can need a change. Avoid querying the OM and
    // taking COM references for every draw in that common case.
    for ( const auto &bound : m_bound.colors )
    {
        if ( bound.handle == -2 || bound.srgb == enabled ) continue;
        auto targets = CurrentTargets( context );
        bool changed = false;
        for ( auto &color : targets.colors )
        {
            if ( color.handle == -2 || color.srgb == enabled ) continue;
            color.srgb = enabled;
            changed = true;
        }
        if ( changed ) return CommitTargets( context, targets, linear, srgb, defaultDepth );
        break;
    }
    return S_FALSE;
}

HRESULT TextureStore::UnbindTargets( ID3D11DeviceContext *context )
{
    if ( !Owns( context ) ) return E_INVALIDARG;
    context->OMSetRenderTargets( 0, nullptr, nullptr );
    for ( auto &color : m_expanded ) StoreColor( context, color );
    m_blitter.ReleaseScratch();
    m_bound = {};
    return S_OK;
}

HRESULT TargetBindings::Set( UINT slot, ColorTarget color, int depthHandle )
{
    if ( slot >= colors.size() ) return E_INVALIDARG;
    colors[slot] = color;
    if ( !slot ) depth = depthHandle;
    return S_OK;
}

HRESULT TextureStore::CommitTargets( ID3D11DeviceContext *context, const TargetBindings &requested,
                                     ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                                     ID3D11DepthStencilView *defaultDepth )
{
    return SetTargets( context, requested.colors, requested.depth,
                       requested.colors[0].srgb ? srgb : linear, defaultDepth );
}

HRESULT TextureStore::SetTarget( ID3D11DeviceContext *context, UINT slot, ColorTarget color, int depthHandle,
                                 ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                                 ID3D11DepthStencilView *defaultDepth )
{
    auto next = CurrentTargets( context );
    const HRESULT hr = next.Set( slot, color, depthHandle );
    return FAILED( hr ) ? hr : CommitTargets( context, next, linear, srgb, defaultDepth );
}

HRESULT TextureStore::SetTargets( ID3D11DeviceContext *context, std::span<const ColorTarget> colors,
                                  int depthHandle, ID3D11RenderTargetView *backBuffer,
                                  ID3D11DepthStencilView *defaultDepth )
{
    if ( !Owns( context ) || colors.size() > TargetCount ) return E_INVALIDARG;
    ID3D11RenderTargetView *targets[TargetCount]{};
    ID3D11DepthStencilView *depth = nullptr;
    std::array<ColorTarget, TargetCount> next{};
    const TextureDesc *nullTarget = nullptr;
    UINT targetSlots = 0;
    for ( size_t i = 0; i < colors.size(); ++i )
    {
        const auto &binding = colors[i];
        // DX9 SetRenderTargetEx treats the back-buffer sentinel as disable on MRT 1+.
        if ( binding.handle == -2 || ( i > 0 && binding.handle == -1 ) ) continue;
        next[i] = binding;
        if ( binding.handle == -1 )
        {
            if ( !backBuffer ) return E_INVALIDARG;
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            backBuffer->GetDesc( &view );
            const bool srgb = view.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                              view.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
                              view.Format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
            if ( binding.srgb != srgb || ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2DMS &&
                 ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice ) ) )
                return DXGI_ERROR_UNSUPPORTED;
            targets[i] = backBuffer;
        }
        else
        {
            const auto *entry = Find( binding.handle );
            if ( !entry || !entry->desc.renderTarget ) return E_INVALIDARG;
            if ( entry->desc.format == IMAGE_FORMAT_NV_NULL )
            {
                for ( size_t j = 0; j < i; ++j )
                    if ( next[j].handle == binding.handle ) return E_INVALIDARG;
                if ( nullTarget && ( nullTarget->width != entry->desc.width || nullTarget->height != entry->desc.height ) )
                    return E_INVALIDARG;
                nullTarget = &entry->desc;
                continue;
            }
            targets[i] = entry->colors[binding.srgb].Get();
            if ( !targets[i] ) return DXGI_ERROR_UNSUPPORTED;
        }
        targetSlots = static_cast<UINT>( i + 1 );
    }
    if ( depthHandle == -1 )
    {
        if ( !defaultDepth ) return E_INVALIDARG;
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};
        defaultDepth->GetDesc( &view );
        if ( view.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2DMS &&
             ( view.ViewDimension != D3D11_DSV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice ) )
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
    D3D11_TEXTURE2D_DESC first{}, shared{};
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
        if ( nullTarget )
        {
            // With no physical color output the logical viewport may occupy
            // only the top-left of a larger shared depth texture (DX9 :9210).
            const bool isDepth = i == colors.size();
            if ( desc.Width < nullTarget->width || desc.Height < nullTarget->height ||
                 ( !isDepth && ( desc.Width != nullTarget->width || desc.Height != nullTarget->height ) ) ||
                 desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality != 0 ) return E_INVALIDARG;
        }
        if ( !count ) first = desc;
        else if ( desc.SampleDesc.Count != first.SampleDesc.Count || desc.SampleDesc.Quality != first.SampleDesc.Quality )
            return E_INVALIDARG;
        else if ( desc.Width != first.Width || desc.Height != first.Height )
        {
            if ( i != colors.size() || desc.Width < first.Width || desc.Height < first.Height ) return E_INVALIDARG;
            if ( first.SampleDesc.Count != 1 ) return DXGI_ERROR_UNSUPPORTED;
            shared = desc;
        }
        resources[count++] = std::move( resource );
    }
    // Finish all fallible work before touching the old OM set. Reuse a
    // compatible per-slot surface for consecutive small render passes.
    decltype( m_expanded ) expanded{};
    if ( shared.Width )
    {
        for ( UINT i = 0; i < targetSlots; ++i )
        {
            if ( !targets[i] ) continue;
            if ( next[i].handle <= 0 ) return DXGI_ERROR_UNSUPPORTED;
            const auto *entry = Find( next[i].handle );
            D3D11_RENDER_TARGET_VIEW_DESC view{};
            targets[i]->GetDesc( &view );
            auto &color = expanded[i];
            const auto &old = m_expanded[i].texture ? m_expanded[i] : m_spare[i];
            if ( old.texture )
            {
                D3D11_TEXTURE2D_DESC prior{};
                D3D11_RENDER_TARGET_VIEW_DESC priorView{};
                old.texture->GetDesc( &prior );
                old.view->GetDesc( &priorView );
                if ( prior.Width == shared.Width && prior.Height == shared.Height && priorView.Format == view.Format &&
                     prior.Format == Layout( entry->desc.format ).resource )
                    color = old;
            }
            if ( !color.texture )
            {
                D3D11_TEXTURE2D_DESC info{};
                info.Width = shared.Width;
                info.Height = shared.Height;
                info.Format = Layout( entry->desc.format ).resource;
                info.ArraySize = info.MipLevels = info.SampleDesc.Count = 1;
                info.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                HRESULT hr = device->CreateTexture2D( &info, nullptr, &color.texture );
                if ( FAILED( hr ) ) return hr;
                if ( ResourceTrace::Enabled() )
                    ResourceTrace::Lifetime::Attach( color.texture.Get(),
                        uint64_t( info.Width ) * info.Height * Layout( entry->desc.format ).bytes, false, "expanded" );
                hr = device->CreateRenderTargetView( color.texture.Get(), &view, &color.view );
                if ( FAILED( hr ) ) return hr;
            }
            color.handle = next[i].handle;
            targets[i] = color.view.Get();
        }
    }
    for ( UINT i = 0; i < count; ++i )
        UnbindInputs( context, resources[i].Get() );
    if ( shared.Width || std::any_of( m_expanded.begin(), m_expanded.end(), []( const auto &c ) { return c.handle != 0; } ) )
    {
        context->OMSetRenderTargets( 0, nullptr, nullptr );
        for ( auto &color : m_expanded ) StoreColor( context, color );
    }
    for ( const auto &color : expanded )
    {
        if ( !color.handle ) continue;
        const auto *entry = Find( color.handle );
        context->CopySubresourceRegion( color.texture.Get(), 0, 0, 0, 0, entry->texture.Get(), 0, nullptr );
    }
    m_expanded = std::move( expanded );
    for ( UINT i = 0; i < targetSlots; ++i )
        if ( m_expanded[i].handle ) m_spare[i] = {};
    context->OMSetRenderTargets( targetSlots, targetSlots ? targets : nullptr, depth );
    m_bound.colors = next;
    m_bound.depth = depthHandle;
    return S_OK;
}

namespace
{
HRESULT LinearColorFormat( DXGI_FORMAT &format )
{
    switch ( format )
    {
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: format = DXGI_FORMAT_R8G8B8A8_UNORM; break;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: format = DXGI_FORMAT_B8G8R8A8_UNORM; break;
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: format = DXGI_FORMAT_B8G8R8X8_UNORM; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_A8_UNORM:
    case DXGI_FORMAT_B5G5R5A1_UNORM:
    case DXGI_FORMAT_B4G4R4A4_UNORM:
    case DXGI_FORMAT_B5G6R5_UNORM:
    case DXGI_FORMAT_R8G8_SNORM:
    case DXGI_FORMAT_R8G8B8A8_SNORM:
    case DXGI_FORMAT_R32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R32G32B32A32_FLOAT: break;
    default: return DXGI_ERROR_UNSUPPORTED;
    }
    return S_OK;
}

bool Intersect( CopyRect &rect, const CopyRect &clip )
{
    const auto right = std::min( int64_t( rect.x ) + rect.width, int64_t( clip.x ) + clip.width );
    const auto bottom = std::min( int64_t( rect.y ) + rect.height, int64_t( clip.y ) + clip.height );
    rect.x = std::max( rect.x, clip.x );
    rect.y = std::max( rect.y, clip.y );
    if ( right <= rect.x || bottom <= rect.y ) return false;
    rect.width = int( right - rect.x );
    rect.height = int( bottom - rect.y );
    return true;
}
}

HRESULT TextureStore::ClearStencilRectangle( ID3D11DeviceContext *context, const BufferClear &state,
                                             const CopyRect &rectangle, UINT8 value )
{
    if ( !Owns( context ) ) return E_INVALIDARG;
    CopyRect rect = state.viewport;
    if ( !Intersect( rect, rectangle ) || ( state.scissor && !Intersect( rect, *state.scissor ) ) ) return S_FALSE;
    return ClearDepthStencil( context, rect, D3D11_CLEAR_STENCIL, false, value );
}

HRESULT TextureStore::ClearBuffers( ID3D11DeviceContext *context, const BufferClear &clear )
{
    if ( !Owns( context ) ) return E_INVALIDARG;
    CopyRect rect = clear.viewport;
    if ( rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 ) return E_INVALIDARG;
    if ( clear.scissor && !Intersect( rect, *clear.scissor ) ) return S_FALSE;
    const UINT flags = ( clear.depth ? D3D11_CLEAR_DEPTH : 0u ) | ( clear.stencil ? D3D11_CLEAR_STENCIL : 0u );
    if ( !clear.color ) return flags ? ClearDepthStencil( context, rect, flags, clear.reverseDepth ) : S_FALSE;

    // Preflight every MRT before writing anything. ClearView avoids allocating
    // and copying a tile for partial linear clears on supporting D3D11.1 drivers.
    struct Output
    {
        ComPtr<ID3D11Texture2D> surface, tile;
        ComPtr<ID3D11RenderTargetView> linear;
        bool partial = false;
    } outputs[TargetCount];
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    ID3D11RenderTargetView *raw[TargetCount]{};
    ComPtr<ID3D11DeviceContext1> extended;
    context->OMGetRenderTargets( TargetCount, raw, nullptr );
    ComPtr<ID3D11RenderTargetView> views[TargetCount];
    for ( UINT i = 0; i < TargetCount; ++i ) views[i].Attach( raw[i] );
    bool found = false;
    for ( UINT i = 0; i < TargetCount; ++i )
    {
        if ( !views[i] ) continue;
        found = true;
        auto &output = outputs[i];
        D3D11_RENDER_TARGET_VIEW_DESC view{};
        views[i]->GetDesc( &view );
        if ( ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2DMS &&
               ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice ) ) ||
             FAILED( LinearColorFormat( view.Format ) ) || FAILED( ResourceOf( views[i].Get() ).As( &output.surface ) ) )
            return DXGI_ERROR_UNSUPPORTED;
        D3D11_TEXTURE2D_DESC desc{};
        output.surface->GetDesc( &desc );
        UINT width = desc.Width, height = desc.Height;
        if ( m_expanded[i].view.Get() == views[i].Get() )
        {
            const auto &logical = Find( m_expanded[i].handle )->desc;
            width = logical.width;
            height = logical.height;
        }
        if ( rect.x > int( width ) - rect.width || rect.y > int( height ) - rect.height ) return E_INVALIDARG;
        const bool typedSrgb = desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
            desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || desc.Format == DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
        output.partial = UINT( rect.width ) != desc.Width || UINT( rect.height ) != desc.Height;
        if ( output.partial && !typedSrgb && !extended )
        {
            D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
            if ( SUCCEEDED( device->CheckFeatureSupport( D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof options ) )
                 && options.ClearView ) context->QueryInterface( IID_PPV_ARGS( &extended ) );
        }
        if ( typedSrgb || ( output.partial && !extended ) )
        {
            if ( desc.SampleDesc.Count > 1 && typedSrgb ) return DXGI_ERROR_UNSUPPORTED;
            D3D11_TEXTURE2D_DESC tile{};
            tile.Width = rect.width;
            tile.Height = rect.height;
            tile.ArraySize = tile.MipLevels = tile.SampleDesc.Count = 1;
            tile.Format = view.Format;
            tile.BindFlags = D3D11_BIND_RENDER_TARGET;
            if ( desc.SampleDesc.Count > 1 )
            {
                tile.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
                view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                view.Texture2D.MipSlice = 0;
            }
            const HRESULT hr = device->CreateTexture2D( &tile, nullptr, &output.tile );
            if ( FAILED( hr ) ) return hr;
            ResourceTrace::Surface( output.tile.Get(), tile, "output_tile" );
        }
        D3D11_RENDER_TARGET_VIEW_DESC original{};
        views[i]->GetDesc( &original );
        if ( !output.tile && original.Format == view.Format ) output.linear = views[i];
        else
        {
            const HRESULT hr = device->CreateRenderTargetView( output.tile ? output.tile.Get() : output.surface.Get(),
                                                                &view, &output.linear );
            if ( FAILED( hr ) ) return hr;
        }
    }
    if ( !found )
    {
        const auto *dummy = Find( m_bound.colors[0].handle );
        if ( !dummy || dummy->desc.format != IMAGE_FORMAT_NV_NULL ) return DXGI_ERROR_INVALID_CALL;
    }
    if ( flags )
    {
        const HRESULT hr = ClearDepthStencil( context, rect, flags, clear.reverseDepth );
        if ( FAILED( hr ) ) return hr;
    }
    float color[4]{};
    for ( UINT i = 0; i < 4; ++i )
    {
        color[i] = clear.rgba[i] * ( 1.f / 255.f );
        if ( i < 3 && clear.linearFramebuffer )
            color[i] = int( GammaToLinear( color[i] ) * 255.f ) * ( 1.f / 255.f );
    }
    for ( auto &output : outputs )
    {
        if ( !output.linear ) continue;
        if ( output.partial && !output.tile )
        {
            const D3D11_RECT region{ rect.x, rect.y, rect.x + rect.width, rect.y + rect.height };
            extended->ClearView( output.linear.Get(), color, &region, 1 );
        }
        else context->ClearRenderTargetView( output.linear.Get(), color );
        if ( output.tile )
        {
            D3D11_TEXTURE2D_DESC tile{};
            output.tile->GetDesc( &tile );
            const HRESULT hr = m_blitter.Copy( context, output.tile.Get(), tile.Format,
                                                output.surface.Get(), tile.Format, nullptr, &rect );
            if ( FAILED( hr ) ) return hr;
        }
    }
    return device->GetDeviceRemovedReason();
}

HRESULT TextureStore::ClearDepthStencil( ID3D11DeviceContext *context, const CopyRect &rect, UINT flags,
                                         bool reverseDepth, UINT8 stencil )
{
    if ( !Owns( context ) ) return E_INVALIDARG;
    ComPtr<ID3D11DepthStencilView> view;
    context->OMGetRenderTargets( 0, nullptr, &view );
    if ( !view ) return DXGI_ERROR_INVALID_CALL;
    if ( rect.x < 0 || rect.y < 0 || rect.width <= 0 || rect.height <= 0 ) return E_INVALIDARG;
    for ( const auto &color : CurrentTargets( context ).colors )
    {
        const auto *entry = Find( color.handle );
        if ( entry && ( rect.x > int( entry->desc.width ) - rect.width ||
                        rect.y > int( entry->desc.height ) - rect.height ) ) return E_INVALIDARG;
    }
    if ( !m_device ) context->GetDevice( &m_device );
    return m_blitter.ClearDepthStencil( context, view.Get(), rect, flags, reverseDepth, stencil );
}

HRESULT TextureStore::ReadPixels( ID3D11DeviceContext *context, const CopyRect &source, int width, int height,
                                  unsigned char *data, ImageFormat format, int stride )
{
    if ( !Owns( context ) || !data || width <= 0 || height <= 0 ||
         width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
         format < 0 || format >= NUM_IMAGE_FORMATS || stride < 0 ) return E_INVALIDARG;
    const int rowBytes = width * ImageLoader::SizeInBytes( format );
    if ( !rowBytes ) return DXGI_ERROR_UNSUPPORTED;
    if ( !stride ) stride = rowBytes;
    if ( stride < rowBytes ) return E_INVALIDARG;

    ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets( 1, &target, nullptr );
    if ( !target ) return DXGI_ERROR_INVALID_CALL;
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    target->GetDesc( &view );
    if ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2DMS &&
         ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice != 0 ) )
        return DXGI_ERROR_UNSUPPORTED;
    if ( FAILED( LinearColorFormat( view.Format ) ) ) return DXGI_ERROR_UNSUPPORTED;
    ComPtr<ID3D11Texture2D> surface;
    if ( FAILED( ResourceOf( target.Get() ).As( &surface ) ) ) return DXGI_ERROR_UNSUPPORTED;
    if ( m_expanded[0].view.Get() == target.Get() )
    {
        const auto &logical = Find( m_expanded[0].handle )->desc;
        if ( source.width <= 0 || source.height <= 0 ||
             source.x > int( logical.width ) - source.width || source.y > int( logical.height ) - source.height )
            return E_INVALIDARG;
    }

    ImageFormat storage = IMAGE_FORMAT_UNKNOWN;
    for ( auto candidate : { IMAGE_FORMAT_RGBA8888, IMAGE_FORMAT_BGRA8888, IMAGE_FORMAT_BGRX8888, IMAGE_FORMAT_A8,
                            IMAGE_FORMAT_BGRA5551, IMAGE_FORMAT_BGRA4444, IMAGE_FORMAT_BGR565, IMAGE_FORMAT_UV88,
                            IMAGE_FORMAT_UVWQ8888, IMAGE_FORMAT_R32F, IMAGE_FORMAT_RGBA16161616,
                            IMAGE_FORMAT_RGBA16161616F, IMAGE_FORMAT_RGBA32323232F } )
        if ( Layout( candidate ).linear == view.Format ) { storage = candidate; break; }
    if ( storage == IMAGE_FORMAT_UNKNOWN ) return DXGI_ERROR_UNSUPPORTED;
    const bool byteOutput = ByteSource( format );
    const bool rgbFloat = format == IMAGE_FORMAT_RGB323232F;
    // Preserve HDR precision until the requested conversion. The bitmap
    // library has no FP32 RGBA -> byte path, so use a UNORM blit for it.
    if ( !ByteSource( storage ) && storage != IMAGE_FORMAT_RGBA16161616 && byteOutput )
        storage = IMAGE_FORMAT_RGBA8888;
    if ( storage == IMAGE_FORMAT_RGBA32323232F && format == IMAGE_FORMAT_RGBA16161616F )
        storage = IMAGE_FORMAT_RGBA16161616F;
    if ( storage != format && !( ByteSource( storage ) && byteOutput ) &&
         !( storage == IMAGE_FORMAT_RGBA16161616 && ( byteOutput || rgbFloat || format == IMAGE_FORMAT_RGBA16161616F ) ) &&
         !( storage == IMAGE_FORMAT_RGBA16161616F && ( rgbFloat || CanConvertRow( storage, format ) ) ) &&
         !( storage == IMAGE_FORMAT_RGBA32323232F && rgbFloat ) ) return DXGI_ERROR_UNSUPPORTED;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = Layout( storage ).linear;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    ComPtr<ID3D11Texture2D> staging;
    HRESULT hr = device->CreateTexture2D( &desc, nullptr, &staging );
    if ( SUCCEEDED( hr ) ) ResourceTrace::Lifetime::Attach( staging.Get(), uint64_t( width ) * height * Layout( storage ).bytes, false, "readback_staging" );
    if ( FAILED( hr ) ) return hr;
    // The same deferred blit handles resolve, crop, bilinear stretch and a
    // raw copy from a typed sRGB back buffer without changing OM state.
    hr = m_blitter.Copy( context, surface.Get(), view.Format, staging.Get(), desc.Format, &source, nullptr );
    if ( FAILED( hr ) ) return hr;
    std::unique_ptr<unsigned char[]> row;
    if ( storage != format )
    {
        row.reset( new ( std::nothrow ) unsigned char[rowBytes] );
        if ( !row ) return E_OUTOFMEMORY;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = context->Map( staging.Get(), 0, D3D11_MAP_READ, 0, &mapped );
    if ( FAILED( hr ) ) return hr;
    for ( int y = 0; y < height; ++y )
    {
        const auto *src = static_cast<const unsigned char *>( mapped.pData ) + size_t( y ) * mapped.RowPitch;
        auto *dst = data + size_t( y ) * stride;
        if ( storage == format ) std::memcpy( dst, src, rowBytes );
        else if ( storage == IMAGE_FORMAT_RGBA32323232F && rgbFloat )
        {
            for ( int x = 0; x < width; ++x ) std::memcpy( dst + x * 12, src + x * 16, 12 );
        }
        else
        {
            if ( format == IMAGE_FORMAT_BGRX8888 ) std::memset( row.get(), 255, rowBytes );
            if ( !ImageLoader::ConvertImageFormat( src, storage, row.get(), format, width, 1 ) )
            {
                hr = DXGI_ERROR_UNSUPPORTED;
                break;
            }
            std::memcpy( dst, row.get(), rowBytes );
        }
    }
    context->Unmap( staging.Get(), 0 );
    return hr;
}

HRESULT TextureStore::CopyTargetToTexture( ID3D11DeviceContext *context, UINT slot, int handle,
                                           const CopyRect *src, const CopyRect *dst )
{
    return CopyTarget( context, slot, handle, src, dst, true );
}

HRESULT TextureStore::CopyTextureToTarget( ID3D11DeviceContext *context, UINT slot, int handle,
                                           const CopyRect *src, const CopyRect *dst )
{
    return CopyTarget( context, slot, handle, src, dst, false );
}

HRESULT TextureStore::CopyTarget( ID3D11DeviceContext *context, UINT slot, int handle,
                                  const CopyRect *src, const CopyRect *dst, bool toTexture )
{
    const auto *entry = Find( handle );
    if ( !entry || !Owns( context ) || slot >= 4 ) return E_INVALIDARG;
    if ( handle == m_lock.handle ) return DXGI_ERROR_INVALID_CALL;
    if ( !entry->texture || entry->desc.cube || entry->desc.depth != 1 || entry->desc.depthStencil )
        return DXGI_ERROR_UNSUPPORTED;
    const auto format = Layout( entry->desc.format );
    if ( toTexture && ( format.block != 1 || Luminance( entry->desc.format ) || entry->desc.format == IMAGE_FORMAT_BGRX5551 ) )
        return DXGI_ERROR_UNSUPPORTED;
    // GetRenderTarget(slot) observes actual OM state, including external views
    // and post-Present unbinding. The back buffer is not a synonym for slot 0.
    ID3D11RenderTargetView *views[4]{};
    context->OMGetRenderTargets( slot + 1, views, nullptr );
    for ( UINT i = 0; i < slot; ++i ) if ( views[i] ) views[i]->Release();
    ComPtr<ID3D11RenderTargetView> target;
    target.Attach( views[slot] );
    if ( !target ) return DXGI_ERROR_INVALID_CALL;
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    target->GetDesc( &view );
    if ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2DMS &&
         ( view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || view.Texture2D.MipSlice != 0 ) )
        return DXGI_ERROR_UNSUPPORTED;
    if ( FAILED( LinearColorFormat( view.Format ) ) ) return DXGI_ERROR_UNSUPPORTED;
    ComPtr<ID3D11Texture2D> surface, texture;
    if ( FAILED( ResourceOf( target.Get() ).As( &surface ) ) || FAILED( entry->texture.As( &texture ) ) )
        return DXGI_ERROR_UNSUPPORTED;
    CopyRect logicalSurface{}, logicalTexture{};
    auto restrictRect = []( const TextureDesc &desc, const CopyRect *&rect, CopyRect &whole )
    {
        whole = { 0, 0, int( desc.width ), int( desc.height ) };
        if ( !rect ) rect = &whole;
        return rect->width > 0 && rect->height > 0 && rect->x >= 0 && rect->y >= 0 &&
               rect->x <= whole.width - rect->width && rect->y <= whole.height - rect->height;
    };
    for ( const auto &color : m_expanded )
    {
        if ( !color.handle ) continue;
        if ( color.texture.Get() == surface.Get() &&
             !restrictRect( Find( color.handle )->desc, toTexture ? src : dst, logicalSurface ) ) return E_INVALIDARG;
        if ( color.handle == handle )
        {
            if ( !restrictRect( entry->desc, toTexture ? dst : src, logicalTexture ) ) return E_INVALIDARG;
            texture = color.texture;
        }
    }
    return toTexture ? m_blitter.Copy( context, surface.Get(), view.Format, texture.Get(), format.linear, src, dst )
                     : m_blitter.Copy( context, texture.Get(), format.linear, surface.Get(), view.Format, src, dst );
}

HRESULT TextureStore::Destroy( ID3D11DeviceContext *context, int handle )
{
    if ( !Owns( context ) || handle <= 0 ) return E_INVALIDARG;
    const auto *entry = Find( handle );
    if ( !entry ) return S_FALSE;
    if ( m_lock.handle == handle || entry->systemLocked ) return DXGI_ERROR_INVALID_CALL;
    if ( entry->texture )
    {
        UnbindInputs( context, entry->texture.Get() );
        if ( entry->desc.renderTarget || entry->desc.depthStencil )
            CheckOutputs( context, entry->texture.Get(), true );
    }
    for ( auto &color : m_expanded )
    {
        if ( color.handle != handle ) continue;
        CheckOutputs( context, color.texture.Get(), true );
        color = {};
    }
    for ( auto &color : m_bound.colors )
        if ( color.handle == handle ) color = {};
    if ( m_bound.depth == handle ) m_bound.depth = -2;
    if ( m_modified == handle ) m_modified = 0;
    m_entries.erase( handle );
    return S_OK;
}

void TextureStore::Reset()
{
    m_blitter = {};
    m_formats = {};
    m_lock = {};
    m_modified = 0;
    m_expanded = {};
    m_spare = {};
    m_bound = {};
    m_entries.clear();
    m_device.Reset();
}
}
