#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../src/materialsystem/shaderapidx11/native_textures.h"
#include "../../src/materialsystem/shaderapidx11/native_resource_trace.h"
#include "../../src/materialsystem/shaderapidx11/native_sync.h"
#include "shaderapi/ishaderapi.h"
#include "../../src/materialsystem/shaderapidx11/native_profile.h"
#include "pixelwriter.h"
#include "mathlib/mathlib.h"

namespace
{
using namespace DX11;
using Microsoft::WRL::ComPtr;
constexpr auto VS = TextureStage::Vertex;
constexpr auto PS = TextureStage::Pixel;
constexpr int NoTarget = -2;

class NativeTexture : public ::testing::Test
{
protected:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    TextureStore store;

    void SetUp() override
    {
        const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                          D3D11_SDK_VERSION, &device, nullptr, &context ) );
    }

    void TearDown() override
    {
        if ( context ) context->ClearState();
        store.Reset();
    }

    ComPtr<ID3D11ShaderResourceView> Input( TextureStage stage, UINT slot )
    {
        ComPtr<ID3D11ShaderResourceView> view;
        if ( stage == VS ) context->VSGetShaderResources( slot, 1, &view );
        else context->PSGetShaderResources( slot, 1, &view );
        return view;
    }

    // Inspect actual storage, including padded rows and the physical final BC block.
    void ExpectBytes( int handle, UINT level, UINT face, UINT rows, std::span<const std::byte> expected )
    {
        ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, handle, false ) );
        auto view = Input( PS, 0 );
        ASSERT_NE( nullptr, view.Get() );
        ComPtr<ID3D11Resource> source;
        view->GetResource( &source );
        ComPtr<ID3D11Texture2D> texture;
        ASSERT_EQ( S_OK, source.As( &texture ) );
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc( &desc );
        ASSERT_LT( level, desc.MipLevels );
        ASSERT_LT( face, desc.ArraySize );
        const UINT height = (std::max)( 1u, desc.Height >> level );
        const bool bc = ImageLoader::IsCompressed( store.Describe( handle )->format );
        ASSERT_EQ( rows, bc ? ( height + 3u ) / 4u : height );
        ASSERT_EQ( expected.size() % rows, 0u );
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.BindFlags = desc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &staging ) );
        const UINT index = D3D11CalcSubresource( level, face, desc.MipLevels );
        context->CopySubresourceRegion( staging.Get(), index, 0, 0, 0, source.Get(), index, nullptr );
        D3D11_MAPPED_SUBRESOURCE mapped{};
        ASSERT_EQ( S_OK, context->Map( staging.Get(), index, D3D11_MAP_READ, 0, &mapped ) );
        const size_t rowBytes = expected.size() / rows;
        EXPECT_GE( mapped.RowPitch, rowBytes );
        if ( mapped.RowPitch >= rowBytes )
        {
            const auto *actual = static_cast<const std::byte *>( mapped.pData );
            for ( UINT i = 0; i < rows; ++i )
                EXPECT_EQ( 0, std::memcmp( actual + i * mapped.RowPitch, expected.data() + i * rowBytes, rowBytes ) ) << i;
        }
        context->Unmap( staging.Get(), index );
    }

    void ExpectVolume( int handle, UINT level, std::span<const uint32_t> expected )
    {
        ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 3, handle, false ) );
        auto view = Input( PS, 3 );
        ASSERT_NE( nullptr, view.Get() );
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        view->GetDesc( &srv );
        ASSERT_EQ( D3D11_SRV_DIMENSION_TEXTURE3D, srv.ViewDimension );
        EXPECT_EQ( DXGI_FORMAT_R8G8B8A8_UNORM, srv.Format );
        EXPECT_EQ( 0u, srv.Texture3D.MostDetailedMip );
        ComPtr<ID3D11Resource> source;
        view->GetResource( &source );
        ComPtr<ID3D11Texture3D> texture;
        ASSERT_EQ( S_OK, source.As( &texture ) );
        D3D11_TEXTURE3D_DESC desc{};
        texture->GetDesc( &desc );
        const auto *info = store.Describe( handle );
        ASSERT_NE( nullptr, info );
        EXPECT_EQ( info->width, desc.Width );
        EXPECT_EQ( info->height, desc.Height );
        EXPECT_EQ( info->depth, desc.Depth );
        EXPECT_EQ( info->levels, desc.MipLevels );
        EXPECT_EQ( desc.MipLevels, srv.Texture3D.MipLevels );
        ASSERT_LT( level, desc.MipLevels );
        const UINT width = std::max( 1u, desc.Width >> level );
        const UINT height = std::max( 1u, desc.Height >> level );
        const UINT depth = std::max( 1u, desc.Depth >> level );
        ASSERT_EQ( size_t( width ) * height * depth, expected.size() );
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.BindFlags = desc.MiscFlags = 0;
        ComPtr<ID3D11Texture3D> staging;
        ASSERT_EQ( S_OK, device->CreateTexture3D( &desc, nullptr, &staging ) );
        context->CopySubresourceRegion( staging.Get(), level, 0, 0, 0, source.Get(), level, nullptr );
        D3D11_MAPPED_SUBRESOURCE mapped{};
        ASSERT_EQ( S_OK, context->Map( staging.Get(), level, D3D11_MAP_READ, 0, &mapped ) );
        const size_t rowBytes = width * sizeof( uint32_t );
        const size_t sliceBytes = size_t( height - 1 ) * mapped.RowPitch + rowBytes;
        EXPECT_GE( mapped.RowPitch, rowBytes );
        EXPECT_GE( mapped.DepthPitch, sliceBytes );
        if ( mapped.RowPitch >= rowBytes && mapped.DepthPitch >= sliceBytes )
        {
            const auto *actual = static_cast<const std::byte *>( mapped.pData );
            for ( UINT z = 0; z < depth; ++z )
                for ( UINT y = 0; y < height; ++y )
                    EXPECT_EQ( 0, std::memcmp( actual + size_t( z ) * mapped.DepthPitch + y * mapped.RowPitch,
                                               expected.data() + ( z * height + y ) * width, rowBytes ) )
                        << "mip " << level << ", slice " << z << ", row " << y;
        }
        context->Unmap( staging.Get(), level );
    }
};

TEST_F( NativeTexture, LegacyManagedTexturesUseGpuStorageWithoutPreloadDraws )
{
    const auto caps = MaterialProfile( {}, {}, {} );
    EXPECT_FALSE( caps.m_bPreferTexturesInHWMemory );
    EXPECT_TRUE( caps.m_bPreferHardwareSync );

    int handles[1]{};
    ASSERT_EQ( S_OK, store.CreateFrames( device.Get(), handles, 4, 4, 1, IMAGE_FORMAT_RGBA8888,
                                        1, 1, TEXTURE_CREATE_MANAGED, "managed", nullptr ) );
    std::array<std::byte, 64> pixels{};
    pixels.fill( std::byte{ 0x5a } );
    const TextureUpload upload{ 0, 0, 0, 0, 4, 4, IMAGE_FORMAT_RGBA8888, pixels };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handles[0], upload ) );
    ExpectBytes( handles[0], 0, 0, 4, pixels );

    int outputOnly = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_NULL, false, true }, outputOnly ) );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), PS, 0, outputOnly, false ) );
}

TEST_F( NativeTexture, ResourceTraceCountsPhysicalCopiesAndRetainedViews )
{
    namespace Trace = DX11::ResourceTrace;
    struct DisableTrace { ~DisableTrace() { DX11::ResourceTrace::Enable( false ); } } cleanup;
    Trace::Enable( true );
    Trace::Drain();
    Trace::Budget( true, 500, 800 );
    int handles[1]{};
    ASSERT_EQ( S_OK, store.CreateFrames( device.Get(), handles, 4, 4, 1, IMAGE_FORMAT_RGBA8888,
                                        1, 2, TEXTURE_CREATE_MANAGED, "a b=c", nullptr ) );
    std::array<std::byte, 64> pixels{};
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handles[0], { 0, 0, 0, 0, 4, 4, IMAGE_FORMAT_RGBA8888, pixels } ) );
    int cube = 0, dummy = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 0, IMAGE_FORMAT_DXT1, true }, cube, "cube map" ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_NULL, false, true }, dummy ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, cube, false ) );
    auto held = Input( PS, 0 );
    ASSERT_TRUE( held );
    const auto created = Trace::Drain();
    EXPECT_EQ( 3u, created.textures );
    EXPECT_EQ( 3u, created.delta.created );
    EXPECT_EQ( 1u, created.delta.uploads );
    EXPECT_EQ( 64u, created.delta.uploadBytes );
    EXPECT_EQ( 2 * 64 + 6 * 3 * 8, created.textureBytes );
    EXPECT_EQ( created.textureBytes, created.delta.createdBytes );
    EXPECT_GE( created.peak, created.textureBytes );
    EXPECT_EQ( 144u, created.delta.largest );
    EXPECT_STREQ( "cube_map", created.delta.name );
    EXPECT_EQ( 500, created.usage );
    EXPECT_EQ( 800, created.budget );
    context->ClearState();
    store.Reset();
    context->Flush();
    Trace::Budget( false, 0, 0 );
    const auto retained = Trace::Drain();
    EXPECT_EQ( 1u, retained.textures );
    EXPECT_EQ( 2u, retained.delta.released );
    EXPECT_EQ( 128u, retained.delta.releasedBytes );
    EXPECT_EQ( 0u, retained.delta.created );
    EXPECT_EQ( -1, retained.budget );
    held.Reset();
    context->Flush();
    const auto ended = Trace::Drain();
    EXPECT_EQ( 0u, ended.textures );
    EXPECT_EQ( 0u, ended.textureBytes );
    EXPECT_EQ( 144u, ended.delta.releasedBytes );
}

TEST_F( NativeTexture, ResourceTraceFollowsBufferAndHonorsOptOut )
{
    namespace Trace = DX11::ResourceTrace;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = 64;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> buffer;
    ASSERT_EQ( S_OK, device->CreateBuffer( &desc, nullptr, &buffer ) );
    Trace::Drain();
    Trace::Enable( false );
    Trace::Buffer( buffer.Get(), desc );
    EXPECT_EQ( 0u, Trace::Drain().delta.created );
    Trace::Enable( true );
    Trace::Buffer( buffer.Get(), desc );
    const auto id = Trace::Lifetime::Number( buffer.Get() );
    EXPECT_NE( 0u, id );
    Trace::Buffer( buffer.Get(), desc );
    EXPECT_EQ( id, Trace::Lifetime::Number( buffer.Get() ) );
    Trace::BufferUpload( buffer.Get(), 32 );
    Trace::BufferUpload( buffer.Get(), 20 );
    EXPECT_EQ( 52u, Trace::writes[id % 256].bytes );
    EXPECT_EQ( 2u, Trace::writes[id % 256].count );
    Trace::FlushUploads();
    Trace::Enable( false );
    auto snapshot = Trace::Drain();
    EXPECT_EQ( 1u, snapshot.buffers );
    EXPECT_EQ( 64u, snapshot.bufferBytes );
    EXPECT_STREQ( "constant", snapshot.delta.name );
    buffer.Reset();
    context->Flush();
    snapshot = Trace::Drain();
    EXPECT_EQ( 0u, snapshot.buffers );
    EXPECT_EQ( 64u, snapshot.delta.releasedBytes );
}

TEST_F( NativeTexture, FrameSyncCanDrainAndReallocateAcrossModeChanges )
{
    FrameSync sync;
    EXPECT_EQ( E_UNEXPECTED, sync.Advance( false ) );
    EXPECT_EQ( E_INVALIDARG, sync.Allocate( nullptr ) );
    ComPtr<ID3D11DeviceContext> deferred;
    ASSERT_EQ( S_OK, device->CreateDeferredContext( 0, &deferred ) );
    EXPECT_EQ( E_INVALIDARG, sync.Allocate( deferred.Get() ) );
    ASSERT_EQ( S_OK, sync.Allocate( context.Get() ) );
    EXPECT_EQ( E_UNEXPECTED, sync.Allocate( context.Get() ) );
    for ( bool texture : { false, false, true, true, false } )
        EXPECT_EQ( S_OK, sync.Advance( texture ) );
    EXPECT_EQ( S_OK, sync.Release() );
    EXPECT_EQ( S_OK, sync.Release() );
    EXPECT_EQ( E_UNEXPECTED, sync.Advance( true ) );
    ASSERT_EQ( S_OK, sync.Allocate( context.Get() ) );
    EXPECT_EQ( S_OK, sync.Release() );
}

TEST_F( NativeTexture, VolumePreservesSlicesAndPitchedSubregionsAcrossMips )
{
    int handle = 0;
    TextureDesc desc{ 4, 4, 0, IMAGE_FORMAT_RGBA8888 };
    desc.depth = 8; // The depth alone determines the final two mip levels.
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    ASSERT_NE( nullptr, store.Describe( handle ) );
    ASSERT_EQ( 4u, store.Describe( handle )->levels );
    ASSERT_EQ( 8u, store.Describe( handle )->depth );
    std::array<uint32_t, 4 * 4 * 8> expected{};
    for ( UINT i = 0; i < expected.size(); ++i ) expected[i] = 0x65430000u + i;
    TextureUpload volume{ 0, 0, 0, 0, 4, 4, desc.format, std::as_bytes( std::span{ expected } ) };
    volume.depth = 8;
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, volume ) );

    // DX9 BlitVolumeBits locks exactly [z, z+1), even for a full-width image.
    std::array<uint32_t, 16> last{};
    last.fill( 0xdeadbeef );
    TextureUpload slice{ 0, 0, 0, 0, 4, 4, desc.format, std::as_bytes( std::span{ last } ) };
    slice.z = 7;
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, slice ) );
    std::copy( last.begin(), last.end(), expected.begin() + 7 * 16 );

    // Two rows per slice with independent row and slice padding. No trailing pad.
    const std::array<uint32_t, 13> patch{ 1, 2, 99, 3, 4, 99, 99, 99, 5, 6, 99, 7, 8 };
    const TextureUpload box{ 0, 0, 1, 1, 2, 2, desc.format, std::as_bytes( std::span{ patch } ), 12, 3, 2, 32 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, box ) );
    for ( UINT z = 0; z < 2; ++z )
        for ( UINT y = 0; y < 2; ++y )
            for ( UINT x = 0; x < 2; ++x )
                expected[( z + 3 ) * 16 + ( y + 1 ) * 4 + x + 1] = 1 + z * 4 + y * 2 + x;

    std::array<uint32_t, 16> mip1{};
    for ( UINT i = 0; i < mip1.size(); ++i ) mip1[i] = 0x12340000u + i;
    const std::array<uint32_t, 2> mip2{ 71, 72 };
    const std::array<uint32_t, 1> mip3{ 81 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 1, 0, 0, 0, 2, 2, desc.format, std::as_bytes( std::span{ mip1 } ), 0, 0, 4 } ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 2, 0, 0, 0, 1, 1, desc.format, std::as_bytes( std::span{ mip2 } ), 0, 0, 2 } ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 3, 0, 0, 0, 1, 1, desc.format, std::as_bytes( std::span{ mip3 } ) } ) );
    ExpectVolume( handle, 0, expected );
    ExpectVolume( handle, 1, mip1 );
    ExpectVolume( handle, 2, mip2 );
    ExpectVolume( handle, 3, mip3 );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 1, handle, true ) );
    auto srgb = Input( VS, 1 );
    ASSERT_NE( nullptr, srgb.Get() );
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srgb->GetDesc( &srv );
    EXPECT_EQ( D3D11_SRV_DIMENSION_TEXTURE3D, srv.ViewDimension );
    EXPECT_EQ( DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, srv.Format );
    const int slots[]{ handle, 0, handle };
    ASSERT_EQ( S_OK, store.BindRange( context.Get(), VS, 0, slots, 4 ) );
    EXPECT_NE( Input( VS, 0 ).Get(), srgb.Get() );
    EXPECT_EQ( Input( VS, 1 ).Get(), nullptr );
    EXPECT_EQ( Input( VS, 2 ).Get(), srgb.Get() );
    EXPECT_EQ( E_INVALIDARG, store.BindRange( context.Get(), VS, 127, slots, 0 ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    EXPECT_EQ( nullptr, Input( PS, 3 ).Get() );
    EXPECT_EQ( nullptr, Input( VS, 1 ).Get() );
}

TEST_F( NativeTexture, ColorCorrectionVolumeSwizzlesBgrAndDistinguishesXFromAlpha )
{
    // CColorCorrectionRegen traverses a 32^3 LUT with R fastest, then G, then B.
    // Padding and non-opaque X bytes make accidental direct copies observable.
    constexpr UINT side = 32, row = side + 1, slice = row * side + 3;
    for ( const auto format : { IMAGE_FORMAT_BGRX8888, IMAGE_FORMAT_BGRA8888 } )
    {
        SCOPED_TRACE( format );
        TextureDesc desc{ side, side, 1, format };
        desc.depth = side;
        int handle = 0;
        ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
        ASSERT_NE( nullptr, store.Describe( handle ) );
        EXPECT_EQ( format, store.Describe( handle )->format );
        std::vector<uint32_t> input( slice * side, 0xcccccccc ), expected( side * side * side );
        for ( UINT z = 0; z < side; ++z )
            for ( UINT y = 0; y < side; ++y )
                for ( UINT x = 0; x < side; ++x )
                {
                    const UINT r = x * 8, g = y * 8, b = z * 8, a = x + 2 * y + 3 * z;
                    input[z * slice + y * row + x] = b | ( g << 8 ) | ( r << 16 ) | ( a << 24 );
                    const UINT sampledAlpha = format == IMAGE_FORMAT_BGRX8888 ? 255 : a;
                    expected[( z * side + y ) * side + x] = r | ( g << 8 ) | ( b << 16 ) | ( sampledAlpha << 24 );
                }
        const TextureUpload volume{ 0, 0, 0, 0, side, side, format, std::as_bytes( std::span{ input } ),
                                    row * 4, 0, side, slice * 4 };
        ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, volume ) );
        const std::array<uint32_t, 1> texel{ 0x46010203 };
        const TextureUpload patch{ 0, 0, 4, 7, 1, 1, format, std::as_bytes( std::span{ texel } ), 0, 11 };
        ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, patch ) );
        expected[( 11 * side + 7 ) * side + 4] = format == IMAGE_FORMAT_BGRX8888 ? 0xff030201u : 0x46030201u;
        ExpectVolume( handle, 0, expected );
        ASSERT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    }
}

TEST_F( NativeTexture, VolumeRejectsInvalidExtentsPitchesAndTruncatedDataBeforeWriting )
{
    int handle = 0;
    TextureDesc desc{ 4, 4, 0, IMAGE_FORMAT_RGBA8888 };
    desc.depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    ASSERT_EQ( 1u, store.Describe( handle )->depth );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    desc.depth = D3D11_REQ_TEXTURE3D_U_V_OR_W_DIMENSION + 1;
    EXPECT_TRUE( FAILED( store.Create( device.Get(), desc, handle ) ) );
    desc.depth = 4;
    desc.cube = true;
    EXPECT_TRUE( FAILED( store.Create( device.Get(), desc, handle ) ) );
    desc.cube = false;
    desc.renderTarget = true;
    EXPECT_TRUE( FAILED( store.Create( device.Get(), desc, handle ) ) );
    desc.renderTarget = false;
    desc.depthStencil = true;
    EXPECT_TRUE( FAILED( store.Create( device.Get(), desc, handle ) ) );
    desc.depthStencil = false;
    EXPECT_EQ( 0, handle );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    std::array<uint32_t, 8> expected{};
    expected.fill( 0x12345678 );
    TextureUpload valid{ 1, 0, 0, 0, 2, 2, desc.format, std::as_bytes( std::span{ expected } ), 0, 0, 2 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, valid ) );
    const std::array<uint32_t, 16> zeros{};
    valid.bytes = std::as_bytes( std::span{ zeros } );
    auto reject = [&]( TextureUpload data ) {
        EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, data ) )
            << "z=" << data.z << " depth=" << data.depth << " row=" << data.pitch << " slice=" << data.slicePitch;
    };
    auto bad = valid;
    bad.z = 1; reject( bad ); // mip 1 has only two slices
    bad.z = UINT_MAX; reject( bad );
    bad = valid; bad.depth = 0; reject( bad );
    bad.depth = UINT_MAX; reject( bad );
    bad = valid; bad.face = 1; reject( bad );
    bad = valid; bad.pitch = 7; reject( bad );
    bad = valid; bad.slicePitch = 15; reject( bad );
    bad = valid; bad.pitch = UINT_MAX; reject( bad );
    bad = valid; bad.slicePitch = UINT_MAX; reject( bad );
    bad = valid; bad.pitch = 12; bad.slicePitch = 32; bad.bytes = valid.bytes.first( 51 ); reject( bad );
    ExpectVolume( handle, 1, expected );
}

TEST_F( NativeTexture, HandlesSurviveFailedCreationAndExpireOnDestroyOrReset )
{
    TextureDesc desc{ 4, 4, 0, IMAGE_FORMAT_RGBA8888 };
    int original = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, original ) );
    ASSERT_GT( original, 0 );
    ASSERT_NE( nullptr, store.Describe( original ) );
    EXPECT_EQ( 3u, store.Describe( original )->levels );
    int invalid = 42;
    desc.levels = 4;
    EXPECT_EQ( E_INVALIDARG, store.Create( device.Get(), desc, invalid ) );
    EXPECT_EQ( 0, invalid );
    desc.levels = 1;
    desc.format = IMAGE_FORMAT_UNKNOWN;
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Create( device.Get(), desc, invalid ) );
    EXPECT_EQ( nullptr, store.Describe( invalid ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 1, original, false ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 7, original, true ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), original ) );
    EXPECT_EQ( nullptr, Input( VS, 1 ).Get() );
    EXPECT_EQ( nullptr, Input( PS, 7 ).Get() );
    EXPECT_EQ( S_FALSE, store.Destroy( context.Get(), original ) );
    EXPECT_EQ( nullptr, store.Describe( original ) );
    desc.format = IMAGE_FORMAT_RGBA8888;
    int second = 0, third = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    EXPECT_NE( original, second );
    context->ClearState();
    store.Reset();
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, third ) );
    EXPECT_NE( second, third );
    EXPECT_EQ( E_INVALIDARG, store.Bind( context.Get(), PS, 7, second, false ) );
    EXPECT_EQ( E_INVALIDARG, store.Bind( context.Get(), PS, D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT, third, false ) );
}

TEST_F( NativeTexture, PitchedCubeMipUploadPreservesNeighborsAndRejectsInvalidRegions )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 0, IMAGE_FORMAT_RGBA8888, true }, handle ) );
    std::array<uint32_t, 16> expected{};
    TextureUpload upload{ 1, 5, 0, 0, 4, 4, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ expected } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    const std::array<uint32_t, 5> patch{ 1, 2, 0xdeadbeef, 3, 4 };
    upload = { 1, 5, 1, 1, 2, 2, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ patch } ), 12 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    expected[5] = 1; expected[6] = 2; expected[9] = 3; expected[10] = 4;
    auto invalid = upload;
    invalid.pitch = 7;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, invalid ) );
    invalid = upload; invalid.bytes = upload.bytes.first( 19 );
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, invalid ) );
    invalid = upload; invalid.x = UINT_MAX;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, invalid ) );
    invalid = upload; invalid.face = 6;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, invalid ) );
    invalid = upload; invalid.level = 4;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, invalid ) );
    invalid = upload; invalid.format = IMAGE_FORMAT_P8;
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Upload( context.Get(), handle, invalid ) );
    ExpectBytes( handle, 1, 5, 4, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, ConvertedCubePatchUsesSourcePitchAndBlueScreenKey )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 0, IMAGE_FORMAT_BGRA8888, true }, handle ) );
    ASSERT_EQ( S_OK, store.Modify( handle ) );
    std::array<uint32_t, 16> pixels{};
    pixels.fill( 0xabcdef01u );
    ASSERT_EQ( S_OK, store.UploadModified( context.Get(),
        { 1, 3, 0, 0, 4, 4, IMAGE_FORMAT_BGRA8888, std::as_bytes( std::span{ pixels } ) } ) );
    const std::array<uint8_t, 13> rgb{ 0, 0, 255, 1, 2, 3, 0xee, 4, 5, 6, 0, 0, 254 };
    TextureUpload patch{ 1, 3, 1, 1, 2, 2, IMAGE_FORMAT_RGB888_BLUESCREEN, std::as_bytes( std::span{ rgb } ), 7 };
    ASSERT_EQ( S_OK, store.UploadModified( context.Get(), patch ) );
    pixels[5] = 0; pixels[6] = 0xff010203u; pixels[9] = 0xff040506u; pixels[10] = 0xff0000feu;
    patch.bytes = patch.bytes.first( 12 );
    EXPECT_EQ( E_INVALIDARG, store.UploadModified( context.Get(), patch ) );
    patch.pitch = 5;
    EXPECT_EQ( E_INVALIDARG, store.UploadModified( context.Get(), patch ) );
    ExpectBytes( handle, 1, 3, 4, std::as_bytes( std::span{ pixels } ) );
}

TEST_F( NativeTexture, ConvertedPackedRowsKeepFrozenNibbleExpansionAndAlphaMask )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 2, 1, IMAGE_FORMAT_RGBA8888 }, handle ) );
    const std::array<uint8_t, 5> packed{ 0x23, 0xf1, 0xee, 0x67, 0x45 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 0, 0, 0, 0, 1, 2, IMAGE_FORMAT_BGRA4444, std::as_bytes( std::span{ packed } ), 3 } ) );
    std::array<uint32_t, 2> pixels{ 0xf0302010u, 0x40706050u };
    ExpectBytes( handle, 0, 0, 2, std::as_bytes( std::span{ pixels } ) );
    const std::array<uint8_t, 1> mask{ 0x83 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 0, 0, 0, 1, 1, 1, IMAGE_FORMAT_A8, std::as_bytes( std::span{ mask } ) } ) );
    pixels[1] = 0x83838383u;
    ExpectBytes( handle, 0, 0, 2, std::as_bytes( std::span{ pixels } ) );
}

TEST_F( NativeTexture, ConvertedVolumeValidatesLastSliceAndForcesBgrxAlpha )
{
    int handle = 0;
    TextureDesc desc{ 1, 2, 1, IMAGE_FORMAT_BGRX8888 };
    desc.depth = 2;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    const std::array<uint8_t, 12> source{ 1, 10, 0xee, 2, 20, 0xee, 0xee, 3, 30, 0xee, 4, 40 };
    TextureUpload upload{ 0, 0, 0, 0, 1, 2, IMAGE_FORMAT_IA88, std::as_bytes( std::span{ source } ), 3, 0, 2, 7 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    upload.bytes = upload.bytes.first( 11 );
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, upload ) );
    upload.slicePitch = 4;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, upload ) );
    const std::array<uint32_t, 4> expected{ 0xff010101u, 0xff020202u, 0xff030303u, 0xff040404u };
    ExpectVolume( handle, 0, expected );
}

TEST_F( NativeTexture, ProceduralCopiesRotateOncePerModificationAcrossUploadsAndLocks )
{
    TextureDesc desc{ 2, 2, 2, IMAGE_FORMAT_RGBA8888 };
    desc.copies = 6;
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    std::array<ComPtr<ID3D11ShaderResourceView>, 6> views;
    std::array<uint32_t, 4> pixels{};
    TextureUpload upload{ 0, 5, 0, 0, 2, 2, desc.format, std::as_bytes( std::span{ pixels } ) };
    for ( UINT i = 0; i < views.size(); ++i )
    {
        ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, handle, false ) );
        ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 1, handle, true ) );
        views[i] = Input( PS, 0 );
        for ( UINT j = 0; j < i; ++j ) EXPECT_NE( views[i].Get(), views[j].Get() );
        ASSERT_EQ( S_OK, store.Modify( handle ) );
        ASSERT_EQ( S_OK, store.Modify( handle ) );
        upload.level = 2;
        EXPECT_EQ( S_FALSE, store.UploadModified( context.Get(), upload ) );
        EXPECT_EQ( views[i].Get(), Input( PS, 0 ).Get() );
        upload.level = 0;
        pixels.fill( 0x10203040u + i );
        ASSERT_EQ( S_OK, store.UploadModified( context.Get(), upload ) );
        EXPECT_EQ( nullptr, Input( PS, 0 ).Get() );
        EXPECT_EQ( nullptr, Input( VS, 1 ).Get() );
        ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, handle, false ) );
        auto bound = Input( PS, 0 );
        ASSERT_EQ( S_OK, store.UploadModified( context.Get(), { 1, 0, 0, 0, 1, 1, desc.format, upload.bytes.first( 4 ) } ) );
        EXPECT_EQ( bound.Get(), Input( PS, 0 ).Get() );
    }
    EXPECT_EQ( views[0].Get(), Input( PS, 0 ).Get() );
    ASSERT_EQ( S_OK, store.Modify( handle ) );
    CPixelWriter writer;
    ASSERT_EQ( S_OK, store.LockModified( context.Get(), 0, 5, 0, 0, 2, 2, writer ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Modify( handle ) );
    EXPECT_EQ( nullptr, Input( PS, 0 ).Get() );
    writer.WritePixel( 1, 2, 3, 4 );
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    pixels.fill( 0x10203040u );
    pixels[0] = 0x04030201u;
    ExpectBytes( handle, 0, 0, 2, upload.bytes );
    EXPECT_EQ( views[1].Get(), Input( PS, 0 ).Get() );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    EXPECT_EQ( 0, store.ModifiedHandle() );
    EXPECT_EQ( E_INVALIDARG, store.UploadModified( context.Get(), upload ) );
}

TEST_F( NativeTexture, LightmapLockPreservesUntouchedTexelsAcrossFullAndPartialWrites )
{
    // CMatLightmaps locks either the entire page or a rectangle within it.
    // A second sparse write must retain even the untouched pixels inside its lock.
    for ( const auto format : { IMAGE_FORMAT_RGBA8888, IMAGE_FORMAT_RGBA16161616, IMAGE_FORMAT_RGBA16161616F } )
    {
        SCOPED_TRACE( format );
        int handle = 0;
        ASSERT_EQ( S_OK, store.Create( device.Get(), { 5, 4, 1, format }, handle ) );
        const bool fp = format == IMAGE_FORMAT_RGBA16161616F;
        const UINT bytes = format == IMAGE_FORMAT_RGBA8888 ? 4 : 8;
        std::vector<std::byte> expected( 5 * 4 * bytes, std::byte{ 0x35 } );
        ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, { 0, 0, 0, 0, 5, 4, format, expected } ) );
        CPixelWriter writer;
        auto write = [&]( UINT index ) {
            if ( fp ) writer.WritePixelF( 0.5f, 1.0f, 2.0f, 0.25f );
            else if ( bytes == 8 ) writer.WritePixel( 0x1234, 0x5678, 0x9abc, 0x4321 );
            else writer.WritePixel( 1, 2, 3, 4 );
            const uint64_t packed = fp ? 0x340040003c003800ull :
                                    bytes == 8 ? 0x43219abc56781234ull : 0x04030201ull;
            std::memcpy( expected.data() + index * bytes, &packed, bytes );
        };
        ASSERT_EQ( S_OK, store.Modify( handle ) );
        ASSERT_EQ( S_OK, store.LockModified( context.Get(), 0, 0, 0, 0, 5, 4, writer ) );
        ASSERT_EQ( bytes, writer.GetPixelSize() );
        ASSERT_EQ( fp, writer.IsUsingFloatFormat() );
        writer.Seek( 2, 1 );
        write( 7 );
        ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
        ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 1, 1, 3, 2, writer ) );
        write( 6 );
        writer.Seek( 1, 1 );
        write( 12 );
        write( 13 );
        ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
        ExpectBytes( handle, 0, 0, 4, expected );
        ASSERT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    }
}

TEST_F( NativeTexture, CubeLockSelectsFaceAndMipAndExcludesConcurrentModification )
{
    int cube = 0, other = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 0, IMAGE_FORMAT_BGRA8888, true }, cube ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_BGRA8888 }, other ) );
    std::array<uint32_t, 16> expected{};
    for ( UINT i = 0; i < expected.size(); ++i ) expected[i] = 0x76543200u + i;
    TextureUpload upload{ 1, 4, 0, 0, 4, 4, IMAGE_FORMAT_BGRA8888, std::as_bytes( std::span{ expected } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), cube, upload ) );
    upload.face = 5;
    ASSERT_EQ( S_OK, store.Upload( context.Get(), cube, upload ) );
    CPixelWriter writer, second;
    EXPECT_EQ( S_FALSE, store.Unlock( context.Get() ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), cube, 1, 5, 1, 1, 3, 3, writer ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Lock( context.Get(), cube, 1, 4, 0, 0, 1, 1, second ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Lock( context.Get(), other, 0, 0, 0, 0, 1, 1, second ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Upload( context.Get(), cube, upload ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Destroy( context.Get(), cube ) );
    ASSERT_EQ( E_INVALIDARG, store.Unlock( nullptr ) );
    writer.Seek( 2, 2 );
    writer.WritePixel( 0x11, 0x22, 0x33, 0x44 );
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    EXPECT_EQ( S_FALSE, store.Unlock( context.Get() ) );
    ExpectBytes( cube, 1, 4, 4, upload.bytes );
    expected[15] = 0x44112233;
    ExpectBytes( cube, 1, 5, 4, upload.bytes );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), cube ) );
}

TEST_F( NativeTexture, LockRejectsInvalidSubresourcesAndResetDiscardsPendingWrite )
{
    int handle = 0;
    const TextureDesc desc{ 8, 4, 0, IMAGE_FORMAT_RGBA8888 };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    CPixelWriter writer;
    auto reject = [&]( UINT level, UINT face, UINT x, UINT y, UINT w, UINT h ) {
        EXPECT_TRUE( FAILED( store.Lock( context.Get(), handle, level, face, x, y, w, h, writer ) ) );
        EXPECT_EQ( S_FALSE, store.Unlock( context.Get() ) );
    };
    reject( 4, 0, 0, 0, 1, 1 );
    reject( 0, 1, 0, 0, 1, 1 );
    reject( 1, 0, 3, 0, 2, 1 );
    reject( 1, 0, 0, 1, 1, 2 );
    reject( 0, 0, UINT_MAX, 0, 2, 1 );
    reject( 0, 0, 0, 0, 0, 1 );
    reject( 0, 0, 0, 0, 1, 0 );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 3, 0, 0, 0, 1, 1, writer ) );
    writer.WritePixel( 1, 2, 3, 4 );
    context->ClearState();
    store.Reset();
    EXPECT_EQ( nullptr, store.Describe( handle ) );
    EXPECT_EQ( S_FALSE, store.Unlock( context.Get() ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 0, 0, 1, 1, writer ) );
    writer.WritePixel( 5, 6, 7, 8 );
    EXPECT_EQ( S_OK, store.Unlock( context.Get() ) );
}

TEST_F( NativeTexture, PixelWriterRejectsOverflowingRowStrideButAllowsNarrowRectangles )
{
    // CPixelWriter stores the stride in an unsigned short. A 64 KiB row would wrap to zero.
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8192, 2, 1, IMAGE_FORMAT_RGBA16161616 }, handle ) );
    CPixelWriter writer;
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Lock( context.Get(), handle, 0, 0, 0, 0, 8192, 2, writer ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 8190, 0, 2, 2, writer ) );
    writer.Seek( 1, 1 );
    writer.WritePixel( 1, 2, 3, 4 );
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 8191, 1, 1, 1, writer ) );
    const std::array<uint16_t, 4> pixel{ 1, 2, 3, 4 };
    EXPECT_EQ( 0, std::memcmp( writer.GetPixelMemory(), pixel.data(), sizeof( pixel ) ) );
    EXPECT_EQ( S_OK, store.Unlock( context.Get() ) );
}

TEST_F( NativeTexture, PixelWriterLockRejectsUnsupportedResources )
{
    const TextureDesc resources[] = {
        { 4, 4, 1, IMAGE_FORMAT_DXT1 },
        { 4, 4, 1, IMAGE_FORMAT_ATI2N },
        { 4, 4, 1, IMAGE_FORMAT_NV_INTZ, false, false, true },
        { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true },
        { 4, 4, 1, IMAGE_FORMAT_NV_NULL, false, true },
        { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, false, false, true, 4 },
    };
    for ( const auto &desc : resources )
    {
        SCOPED_TRACE( desc.format );
        int handle = 0;
        ASSERT_EQ( S_OK, store.Create( device.Get(), desc, handle ) );
        CPixelWriter writer;
        EXPECT_TRUE( FAILED( store.Lock( context.Get(), handle, 0, 0, 0, 0, 4, 4, writer ) ) );
        EXPECT_EQ( S_FALSE, store.Unlock( context.Get() ) );
        EXPECT_EQ( S_OK, store.Destroy( context.Get(), handle ) );
    }
}

TEST_F( NativeTexture, SourceFormatsKeepRequestedIdentityAndResolvePhysicalByteOrder )
{
    ASSERT_EQ( S_OK, store.InitializeFormats( device.Get() ) );
    const auto &formats = store.Formats();
    EXPECT_TRUE( formats.SupportsCompression() );
    for ( auto fmt : { IMAGE_FORMAT_RGBA8888, IMAGE_FORMAT_ARGB8888, IMAGE_FORMAT_ABGR8888, IMAGE_FORMAT_BGRA8888 } )
        EXPECT_EQ( IMAGE_FORMAT_BGRA8888, formats.Nearest( fmt ) );
    EXPECT_EQ( IMAGE_FORMAT_BGRX8888, formats.Nearest( IMAGE_FORMAT_RGB888 ) );
    EXPECT_EQ( IMAGE_FORMAT_DXT1, formats.Nearest( IMAGE_FORMAT_DXT1_ONEBITALPHA ) );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, formats.Nearest( IMAGE_FORMAT_DXT5, { false, true, false } ) );
    EXPECT_EQ( IMAGE_FORMAT_RGBA32323232F, formats.Nearest( IMAGE_FORMAT_RGBA32323232F, { true, false, true } ) );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, formats.Nearest( IMAGE_FORMAT_P8 ) );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, formats.Nearest( IMAGE_FORMAT_UNKNOWN ) );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, formats.Nearest( NUM_IMAGE_FORMATS ) );
    int handle = 0;
    ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 2, 1, 1, IMAGE_FORMAT_RGBA8888 }, handle ) );
    EXPECT_EQ( IMAGE_FORMAT_RGBA8888, store.RequestedFormat( handle ) );
    ASSERT_EQ( IMAGE_FORMAT_BGRA8888, store.Describe( handle )->format );
    const std::array<uint32_t, 2> pixels{ 0x80402010u, 0x76543210u };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 0, 0, 0, 0, 2, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ pixels } ) } ) );
    const std::array<uint32_t, 2> bgra{ 0x80102040u, 0x76103254u };
    ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ bgra } ) );
    context->ClearState();
    store.Reset();
    EXPECT_FALSE( store.Formats().SupportsCompression() );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, store.RequestedFormat( handle ) );
    ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 4, 4, 1, IMAGE_FORMAT_DXT1_ONEBITALPHA }, handle ) );
    EXPECT_EQ( IMAGE_FORMAT_DXT1, store.Describe( handle )->format );
    EXPECT_EQ( IMAGE_FORMAT_DXT1_ONEBITALPHA, store.RequestedFormat( handle ) );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.CreateFromSource( device.Get(), { 1, 1, 1, IMAGE_FORMAT_P8 }, handle ) );
    EXPECT_EQ( 0, handle );
}

TEST_F( NativeTexture, LuminanceReplicatesBeforeFilteringAndLocksUseOriginalByteStride )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 2, 2, 1, IMAGE_FORMAT_I8 }, handle ) );
    ASSERT_EQ( IMAGE_FORMAT_I8, store.Describe( handle )->format );
    const std::array<uint8_t, 5> intensity{ 0, 1, 0xee, 127, 255 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 0, 0, 0, 0, 2, 2, IMAGE_FORMAT_I8, std::as_bytes( std::span{ intensity } ), 3 } ) );
    CPixelWriter writer;
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 0, 0, 2, 2, writer ) );
    writer.Seek( 1, 1 );
    writer.WritePixel( 62, 7, 9, 0 );
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    const std::array<uint32_t, 4> rgba{ 0xff000000u, 0xff010101u, 0xff7f7f7fu, 0xff3e3e3eu };
    ExpectBytes( handle, 0, 0, 2, std::as_bytes( std::span{ rgba } ) );
    ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 2, 1, 1, IMAGE_FORMAT_IA88 }, handle ) );
    const std::array<uint32_t, 2> colors{ 0x800000ffu, 0x40ff0000u };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
        { 0, 0, 0, 0, 2, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ colors } ) } ) );
    const std::array<uint32_t, 2> gray{ 0x804c4c4cu, 0x401d1d1du };
    ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ gray } ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 0, 0, 2, 1, writer ) );
    ASSERT_EQ( 0, writer.GetPixelSize() );
    auto *raw = static_cast<uint8_t *>( writer.GetPixelMemory() );
    ASSERT_NE( nullptr, raw );
    EXPECT_EQ( 76, raw[0] );
    EXPECT_EQ( 128, raw[1] );
    raw[2] = 42;
    raw[3] = 15;
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    const std::array<uint32_t, 2> edited{ gray[0], 0x0f2a2a2au };
    ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ edited } ) );
    ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 2, 1, 1, IMAGE_FORMAT_UV88 }, handle ) );
    ASSERT_EQ( S_OK, store.Lock( context.Get(), handle, 0, 0, 0, 0, 2, 1, writer ) );
    ASSERT_EQ( 0, writer.GetPixelSize() );
    const std::array<uint8_t, 4> uv{ 0x80, 0x7f, 0, 0xff };
    std::memcpy( writer.GetPixelMemory(), uv.data(), uv.size() );
    ASSERT_EQ( S_OK, store.Unlock( context.Get() ) );
    ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ uv } ) );
}

TEST_F( NativeTexture, PackedColorAndAlphaViewsKeepTheirNativeChannelWidths )
{
    ASSERT_EQ( S_OK, store.InitializeFormats( device.Get() ) );
    const std::array<uint8_t, 4> rgba{ 0xff, 0x80, 0x10, 0x34 };
    for ( const auto fmt : { IMAGE_FORMAT_A8, IMAGE_FORMAT_BGRX5551, IMAGE_FORMAT_BGRA5551, IMAGE_FORMAT_BGRA4444 } )
    {
        SCOPED_TRACE( fmt );
        int handle = 0;
        ASSERT_EQ( S_OK, store.CreateFromSource( device.Get(), { 1, 1, 1, fmt }, handle ) );
        const auto actual = store.Describe( handle )->format;
        EXPECT_EQ( store.Formats().Nearest( fmt, { false, false, false } ), actual );
        ASSERT_EQ( S_OK, store.Upload( context.Get(), handle,
            { 0, 0, 0, 0, 1, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ rgba } ) } ) );
        if ( actual == IMAGE_FORMAT_A8 )
        {
            ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ rgba } ).last( 1 ) );
            ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, handle, true ) );
            ASSERT_NE( nullptr, Input( PS, 0 ).Get() );
        }
        else if ( actual == IMAGE_FORMAT_BGRX5551 || actual == IMAGE_FORMAT_BGRA5551 || actual == IMAGE_FORMAT_BGRA4444 )
        {
            const uint16_t packed = actual == IMAGE_FORMAT_BGRA4444 ? 0x3f81 : actual == IMAGE_FORMAT_BGRX5551 ? 0xfe02 : 0x7e02;
            ExpectBytes( handle, 0, 0, 1, std::as_bytes( std::span{ &packed, 1 } ) );
        }
    }
}

TEST_F( NativeTexture, HalfFloatConversionHonorsOddRowPitchAndDistinctScales )
{
    int fixed = 0, half = 0, full = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 2, 1, IMAGE_FORMAT_RGBA16161616 }, fixed ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 2, 1, IMAGE_FORMAT_RGBA16161616F }, half ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 2, 1, IMAGE_FORMAT_RGBA32323232F }, full ) );
    const std::array<uint16_t, 8> source{ 0x3c00, 0x3800, 0xbc00, 0x5000, 0x3400, 0x4000, 0x4400, 0x4800 };
    std::array<std::byte, 17> bytes{};
    std::memcpy( bytes.data(), source.data(), 8 );
    std::memcpy( bytes.data() + 9, source.data() + 4, 8 );
    TextureUpload upload{ 0, 0, 0, 0, 1, 2, IMAGE_FORMAT_RGBA16161616F, bytes, 9 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), fixed, upload ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), full, upload ) );
    const std::array<uint16_t, 8> fixedPixels{ 4096, 2048, 0, 65535, 1024, 8192, 16384, 32768 };
    const std::array<float, 8> fullPixels{ 1.f, 0.5f, -1.f, 32.f, 0.25f, 2.f, 4.f, 8.f };
    ExpectBytes( fixed, 0, 0, 2, std::as_bytes( std::span{ fixedPixels } ) );
    ExpectBytes( full, 0, 0, 2, std::as_bytes( std::span{ fullPixels } ) );
    upload.bytes = upload.bytes.first( 16 );
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), full, upload ) );
    const std::array<uint16_t, 8> integers{ 32768, 16384, 8192, 4096, 2048, 1024, 512, 0 };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), half,
        { 0, 0, 0, 0, 1, 2, IMAGE_FORMAT_RGBA16161616, std::as_bytes( std::span{ integers } ) } ) );
    const std::array<uint16_t, 8> halfPixels{ 0x3800, 0x3400, 0x3000, 0x2c00, 0x2800, 0x2400, 0x2000, 0 };
    ExpectBytes( half, 0, 0, 2, std::as_bytes( std::span{ halfPixels } ) );
}

TEST_F( NativeTexture, CompressedTailUsesOneWholeBlock )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 0, IMAGE_FORMAT_DXT1 }, handle ) );
    const std::array<uint8_t, 8> block{ 0x12, 0x34, 0x56, 0x78, 1, 2, 3, 4 };
    TextureUpload upload{ 3, 0, 0, 0, 1, 1, IMAGE_FORMAT_DXT1, std::as_bytes( std::span{ block } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    ExpectBytes( handle, 3, 0, 1, upload.bytes );
    upload.format = IMAGE_FORMAT_DXT1_ONEBITALPHA;
    upload.bytes = upload.bytes.first( 7 );
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, upload ) );
    const std::array<uint8_t, 8> oneBit{ 0, 0, 255, 255, 255, 0, 255, 0 };
    upload.bytes = std::as_bytes( std::span{ oneBit } );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    ExpectBytes( handle, 3, 0, 1, upload.bytes );
    upload.level = 0;
    upload.x = 1;
    upload.width = upload.height = 4;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, upload ) );
}

TEST_F( NativeTexture, BidirectionalRectCopiesSelectTheRequestedMrtAndPreserveNeighbors )
{
    int first = 0, second = 0, texture = 0, depth = 0;
    const TextureDesc target{ 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), target, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), target, second ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 2, IMAGE_FORMAT_RGBA8888 }, texture ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_INTZ, false, false, true }, depth ) );
    std::array<uint32_t, 16> a{}, b{}, tex{};
    for ( UINT i = 0; i < a.size(); ++i )
    {
        a[i] = 0x12340000u + i;
        b[i] = 0x56780000u + i;
        tex[i] = 0x9abc0000u + i;
    }
    const std::array<uint32_t, 4> mip{ 1, 2, 3, 4 };
    TextureUpload upload{ 0, 0, 0, 0, 4, 4, target.format, std::as_bytes( std::span{ a } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), first, upload ) );
    upload.bytes = std::as_bytes( std::span{ b } );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), second, upload ) );
    upload.bytes = std::as_bytes( std::span{ tex } );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture, upload ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture,
        { 1, 0, 0, 0, 2, 2, target.format, std::as_bytes( std::span{ mip } ) } ) );
    const ColorTarget colors[]{ { first }, { second, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, depth ) );
    ID3D11RenderTargetView *before[2]{};
    ComPtr<ID3D11DepthStencilView> beforeDepth;
    context->OMGetRenderTargets( 2, before, &beforeDepth );
    ComPtr<ID3D11RenderTargetView> firstView, secondView;
    firstView.Attach( before[0] );
    secondView.Attach( before[1] );
    ASSERT_NE( nullptr, secondView.Get() );
    const DX11::CopyRect src{ 1, 0, 2, 2 }, dst{ 0, 2, 2, 2 }, back{ 2, 1, 2, 2 };
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 1, texture, &src, &dst ) );
    tex[8] = b[1]; tex[9] = b[2]; tex[12] = b[5]; tex[13] = b[6];
    ASSERT_EQ( S_OK, store.CopyTextureToTarget( context.Get(), 1, texture, &dst, &back ) );
    b[6] = tex[8]; b[7] = tex[9]; b[10] = tex[12]; b[11] = tex[13];
    ID3D11RenderTargetView *after[2]{};
    ComPtr<ID3D11DepthStencilView> afterDepth;
    context->OMGetRenderTargets( 2, after, &afterDepth );
    EXPECT_EQ( firstView.Get(), after[0] );
    EXPECT_EQ( secondView.Get(), after[1] );
    EXPECT_EQ( beforeDepth.Get(), afterDepth.Get() );
    for ( auto *view : after ) if ( view ) view->Release();
    EXPECT_EQ( second, store.CurrentTargets( context.Get() ).colors[1].handle );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[1].srgb );
    EXPECT_EQ( depth, store.CurrentTargets( context.Get() ).depth );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, NoTarget ) );
    ExpectBytes( first, 0, 0, 4, std::as_bytes( std::span{ a } ) );
    ExpectBytes( second, 0, 0, 4, std::as_bytes( std::span{ b } ) );
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ tex } ) );
    ExpectBytes( texture, 1, 0, 2, std::as_bytes( std::span{ mip } ) );
}

TEST_F( NativeTexture, StretchRectFiltersStoredChannelsAtPixelCentersAndKeepsPipelineState )
{
    int target = 0, texture = 0, unrelated = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, target ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 2, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 1, 1, IMAGE_FORMAT_RGBA8888 }, unrelated ) );
    // DX9 StretchRect uses D3DTEXF_LINEAR in both directions. Even an sRGB
    // output view must not apply an extra transfer function to stored bytes.
    auto pixel = []( UINT x, UINT y ) { return x | ( y << 8 ) | 0x00350000u | ( ( 32 + x + y ) << 24 ); };
    const std::array<uint32_t, 4> input{ pixel( 0, 0 ), pixel( 64, 0 ), pixel( 0, 128 ), pixel( 64, 128 ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture,
        { 0, 0, 0, 0, 2, 2, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ input } ) } ) );
    const ColorTarget colors[]{ { target, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, NoTarget ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, unrelated, true ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 0, unrelated, false ) );
    auto ps = Input( PS, 0 ), vs = Input( VS, 0 );
    const D3D11_VIEWPORT viewport{ 1, 2, 2, 1, 0.25f, 0.75f };
    context->RSSetViewports( 1, &viewport );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_LINELIST );
    ASSERT_EQ( S_OK, store.CopyTextureToTarget( context.Get(), 0, texture ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture ) );
    EXPECT_EQ( ps.Get(), Input( PS, 0 ).Get() );
    EXPECT_EQ( vs.Get(), Input( VS, 0 ).Get() );
    D3D11_VIEWPORT actual{};
    UINT count = 1;
    context->RSGetViewports( &count, &actual );
    EXPECT_EQ( 1u, count );
    EXPECT_EQ( 0, std::memcmp( &viewport, &actual, sizeof( actual ) ) );
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    context->IAGetPrimitiveTopology( &topology );
    EXPECT_EQ( D3D11_PRIMITIVE_TOPOLOGY_LINELIST, topology );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, NoTarget ) );
    const UINT red[]{ 0, 16, 48, 64 }, green[]{ 0, 32, 96, 128 };
    std::array<uint32_t, 16> enlarged{};
    for ( UINT y = 0; y < 4; ++y )
        for ( UINT x = 0; x < 4; ++x )
            enlarged[y * 4 + x] = pixel( red[x], green[y] );
    const std::array<uint32_t, 4> reduced{ pixel( 8, 16 ), pixel( 56, 16 ), pixel( 8, 112 ), pixel( 56, 112 ) };
    ExpectBytes( target, 0, 0, 4, std::as_bytes( std::span{ enlarged } ) );
    ExpectBytes( texture, 0, 0, 2, std::as_bytes( std::span{ reduced } ) );
}

TEST_F( NativeTexture, BackBufferCopyClampsToSourceRectAndPreservesDepthAlpha )
{
    // Fallback for a renderable BGRA surface with no shader-resource binding.
    // A one-texel source surrounded by contrasting neighbors must stay constant.
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 3;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    std::array<uint32_t, 9> bgra{};
    bgra.fill( 0xffffffffu );
    bgra[4] = 0x80102040u;
    const D3D11_SUBRESOURCE_DATA initial{ bgra.data(), 12, 0 };
    ComPtr<ID3D11Texture2D> surface;
    ComPtr<ID3D11RenderTargetView> backBuffer;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, &initial, &surface ) );
    ASSERT_EQ( S_OK, device->CreateRenderTargetView( surface.Get(), nullptr, &backBuffer ) );
    int texture = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 5, 4, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    std::array<uint32_t, 20> expected{};
    expected.fill( 0x11223344u );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture,
        { 0, 0, 0, 0, 5, 4, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ expected } ) } ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { -1 }, NoTarget, backBuffer.Get(), nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, texture, true ) );
    auto prior = Input( PS, 0 );
    const DX11::CopyRect src{ 1, 1, 1, 1 }, dst{ 1, 1, 3, 2 };
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture, &src, &dst ) );
    EXPECT_EQ( prior.Get(), Input( PS, 0 ).Get() );
    for ( UINT y = 1; y < 3; ++y )
        for ( UINT x = 1; x < 4; ++x ) expected[y * 5 + x] = 0x80402010u;
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ expected } ) );
    const DX11::CopyRect corner{ 0, 0, 1, 1 };
    ASSERT_EQ( S_OK, store.CopyTextureToTarget( context.Get(), 0, texture, &corner, &src ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture, &src, &src ) );
    expected[6] = expected[0];
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ expected } ) );
    context->OMSetRenderTargets( 0, nullptr, nullptr );
    EXPECT_TRUE( FAILED( store.CopyTargetToTexture( context.Get(), 0, texture ) ) );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
}

TEST_F( NativeTexture, SampleableBackBufferConvertsEncodedBytesAndRestoresViews )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 2;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    const uint32_t pixels[]{ 0x80102040, 0x80102040, 0x80102040, 0x80102040 };
    const D3D11_SUBRESOURCE_DATA initial{ pixels, 8, 0 };
    ComPtr<ID3D11Texture2D> surface;
    ComPtr<ID3D11RenderTargetView> view;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, &initial, &surface ) );
    ASSERT_EQ( S_OK, device->CreateRenderTargetView( surface.Get(), nullptr, &view ) );
    context->OMSetRenderTargets( 1, view.GetAddressOf(), nullptr );
    int texture = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 3, 3, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, texture, true ) );
    auto prior = Input( PS, 0 );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture ) );
    EXPECT_EQ( prior.Get(), Input( PS, 0 ).Get() );
    ComPtr<ID3D11RenderTargetView> bound;
    context->OMGetRenderTargets( 1, &bound, nullptr );
    EXPECT_EQ( view.Get(), bound.Get() );
    std::array<uint32_t, 9> expected;
    expected.fill( 0x80402010 );
    ExpectBytes( texture, 0, 0, 3, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, TypedSrgbCopiesUseEncodedValuesAndIntegerViewsAreRejected )
{
    int texture = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 1, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    std::array<uint32_t, 2> pixels{ 0x80402010u, 0x80402010u };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture,
        { 0, 0, 0, 0, 2, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ pixels } ) } ) );
    for ( auto format : { DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UINT } )
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = format;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> surface;
        ComPtr<ID3D11RenderTargetView> output;
        ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &surface ) );
        ASSERT_EQ( S_OK, device->CreateRenderTargetView( surface.Get(), nullptr, &output ) );
        context->OMSetRenderTargets( 1, output.GetAddressOf(), nullptr );
        const HRESULT result = format == DXGI_FORMAT_R8G8B8A8_UINT ? DXGI_ERROR_UNSUPPORTED : S_OK;
        ASSERT_EQ( result, store.CopyTextureToTarget( context.Get(), 0, texture ) );
        const std::array<uint32_t, 2> zeros{};
        ASSERT_EQ( S_OK, store.Upload( context.Get(), texture,
            { 0, 0, 0, 0, 2, 1, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ zeros } ) } ) );
        ASSERT_EQ( result, store.CopyTargetToTexture( context.Get(), 0, texture ) );
        ExpectBytes( texture, 0, 0, 1, std::as_bytes( std::span{ result == S_OK ? pixels : zeros } ) );
    }
}

TEST_F( NativeTexture, InvalidCopiesLeaveBothSurfacesAndBindingsIntact )
{
    int target = 0, texture = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, target ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    std::array<uint32_t, 16> a{}, b{};
    a.fill( 0x12345678 );
    b.fill( 0xabcdef01 );
    TextureUpload upload{ 0, 0, 0, 0, 4, 4, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ a } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), target, upload ) );
    upload.bytes = std::as_bytes( std::span{ b } );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), texture, upload ) );
    const ColorTarget colors[]{ { target } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, NoTarget ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 2, texture, false ) );
    auto input = Input( PS, 2 );
    ComPtr<ID3D11RenderTargetView> output;
    context->OMGetRenderTargets( 1, &output, nullptr );
    const DX11::CopyRect invalid[]{ { -1, 0, 1, 1 }, { 0, 0, 0, 1 }, { 1, 1, 1, -1 },
                                    { 0, 3, 1, 2 }, { 1, 0, INT_MAX, 1 }, { 0, INT_MAX, 1, 2 } };
    for ( const auto &rect : invalid )
    {
        EXPECT_TRUE( FAILED( store.CopyTargetToTexture( context.Get(), 0, texture, &rect, nullptr ) ) );
        EXPECT_TRUE( FAILED( store.CopyTargetToTexture( context.Get(), 0, texture, nullptr, &rect ) ) );
        EXPECT_TRUE( FAILED( store.CopyTextureToTarget( context.Get(), 0, texture, &rect, nullptr ) ) );
        EXPECT_TRUE( FAILED( store.CopyTextureToTarget( context.Get(), 0, texture, nullptr, &rect ) ) );
    }
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.CopyTargetToTexture( context.Get(), 0, target ) );
    EXPECT_TRUE( FAILED( store.CopyTargetToTexture( context.Get(), 1, texture ) ) );
    EXPECT_TRUE( FAILED( store.CopyTextureToTarget( context.Get(), UINT_MAX, texture ) ) );
    EXPECT_TRUE( FAILED( store.CopyTargetToTexture( context.Get(), 0, 0 ) ) );
    EXPECT_TRUE( FAILED( store.CopyTextureToTarget( context.Get(), 0, 0 ) ) );
    ComPtr<ID3D11RenderTargetView> current;
    context->OMGetRenderTargets( 1, &current, nullptr );
    EXPECT_EQ( output.Get(), current.Get() );
    EXPECT_EQ( input.Get(), Input( PS, 2 ).Get() );
    EXPECT_EQ( target, store.CurrentTargets( context.Get() ).colors[0].handle );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, NoTarget ) );
    ExpectBytes( target, 0, 0, 4, std::as_bytes( std::span{ a } ) );
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ b } ) );
}

TEST_F( NativeTexture, TargetTransitionUnbindsAllAliasesAndAllowsExplicitRebind )
{
    int color = 0, depth = 0, other = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, color ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_INTZ, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888 }, other ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 0, color, false ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 5, color, true ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 6, depth, false ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 7, other, false ) );
    auto original = Input( PS, 5 );
    auto unrelated = Input( PS, 7 );
    ASSERT_NE( nullptr, original.Get() );
    ASSERT_NE( nullptr, unrelated.Get() );
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    original->GetDesc( &srv );
    EXPECT_EQ( DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, srv.Format );
    const ColorTarget targets[]{ { color, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), targets, depth ) );
    EXPECT_EQ( nullptr, Input( VS, 0 ).Get() );
    EXPECT_EQ( nullptr, Input( PS, 5 ).Get() );
    EXPECT_EQ( nullptr, Input( PS, 6 ).Get() );
    EXPECT_EQ( unrelated.Get(), Input( PS, 7 ).Get() );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( context.Get(), VS, 1, depth, false ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( context.Get(), PS, 7, color, false ) );
    const std::array<uint32_t, 16> pixels{};
    const TextureUpload upload{ 0, 0, 0, 0, 4, 4, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ pixels } ) };
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Upload( context.Get(), color, upload ) );
    EXPECT_EQ( unrelated.Get(), Input( PS, 7 ).Get() );
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    context->OMGetRenderTargets( 1, &rtv, &dsv );
    ASSERT_NE( nullptr, rtv.Get() );
    ASSERT_NE( nullptr, dsv.Get() );
    D3D11_RENDER_TARGET_VIEW_DESC output{};
    rtv->GetDesc( &output );
    EXPECT_EQ( DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, output.Format );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, NoTarget ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), color, upload ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 5, color, true ) );
    EXPECT_EQ( original.Get(), Input( PS, 5 ).Get() );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 5, 0, false ) );
    EXPECT_EQ( nullptr, Input( PS, 5 ).Get() );
}

TEST_F( NativeTexture, InvalidTargetSetIsAtomicAndDestroyKeepsOtherOutputs )
{
    int first = 0, second = 0, smallTarget = 0, depth = 0;
    TextureDesc desc{ 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    desc.width = desc.height = 2;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, smallTarget ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_DST16, false, false, true, false }, depth ) );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), PS, 1, depth, false ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 2, smallTarget, false ) );
    const ColorTarget valid[]{ { first }, { second } };
    const ColorTarget mismatch[]{ { smallTarget }, { second } };
    const ColorTarget duplicate[]{ { first }, { first, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), valid, depth ) );
    // DX9's back-buffer sentinel disables secondary outputs and ignores depth.
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { -1 }, NoTarget, nullptr, nullptr, nullptr ) );
    ComPtr<ID3D11DepthStencilView> keptDepth;
    ID3D11RenderTargetView *partial[2]{};
    context->OMGetRenderTargets( 2, partial, &keptDepth );
    EXPECT_NE( nullptr, partial[0] );
    EXPECT_EQ( nullptr, partial[1] );
    EXPECT_NE( nullptr, keptDepth.Get() );
    for ( auto *view : partial ) if ( view ) view->Release();
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { second }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTargets( context.Get(), mismatch, depth ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTargets( context.Get(), duplicate, depth ) );
    EXPECT_NE( nullptr, Input( PS, 2 ).Get() );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), first ) );
    ID3D11RenderTargetView *views[2]{};
    ComPtr<ID3D11DepthStencilView> currentDepth;
    context->OMGetRenderTargets( 2, views, &currentDepth );
    EXPECT_EQ( nullptr, views[0] );
    EXPECT_NE( nullptr, views[1] );
    EXPECT_NE( nullptr, currentDepth.Get() );
    for ( auto *view : views ) if ( view ) view->Release();
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), depth ) );
    context->OMGetRenderTargets( 0, nullptr, currentDepth.ReleaseAndGetAddressOf() );
    EXPECT_EQ( nullptr, currentDepth.Get() );
}

TEST_F( NativeTexture, SmallTargetsShareOriginalDepthAndCopyOnlyLogicalPixels )
{
    int first = 0, second = 0, depth = 0, tooNarrow = 0, copy = 0;
    TextureDesc desc{ 3, 2, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    desc.renderTarget = false;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, copy ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 6, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 6, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, tooNarrow ) );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, depth ) );
    ComPtr<ID3D11DepthStencilView> shared;
    context->OMGetRenderTargets( 0, nullptr, &shared );
    ASSERT_NE( nullptr, shared.Get() );
    context->ClearDepthStencilView( shared.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 0.5f, 0x63 );
    std::array<uint32_t, 6> pixels{ 1, 2, 3, 4, 5, 6 };
    TextureUpload upload{ 0, 0, 0, 0, 3, 2, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ pixels } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), first, upload ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), second, upload ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { first }, -1, nullptr, nullptr, shared.Get() ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( context.Get(), PS, 0, first, false ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Upload( context.Get(), first, upload ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { second }, tooNarrow, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( first, store.CurrentTargets( context.Get() ).colors[0].handle );
    ComPtr<ID3D11RenderTargetView> expanded;
    ComPtr<ID3D11DepthStencilView> actual;
    context->OMGetRenderTargets( 1, &expanded, &actual );
    ASSERT_NE( nullptr, expanded.Get() );
    ASSERT_EQ( shared.Get(), actual.Get() );
    const DX11::CopyRect outside{ 3, 0, 1, 1 };
    EXPECT_EQ( E_INVALIDARG, store.CopyTargetToTexture( context.Get(), 0, copy, &outside ) );
    EXPECT_EQ( E_INVALIDARG, store.CopyTextureToTarget( context.Get(), 0, copy, nullptr, &outside ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, copy ) );
    ExpectBytes( copy, 0, 0, 2, std::as_bytes( std::span{ pixels } ) );
    const float green[]{ 0, 1, 0, 1 };
    context->ClearRenderTargetView( expanded.Get(), green );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { second }, depth, nullptr, nullptr, nullptr ) );
    std::array<uint32_t, 6> written{};
    written.fill( 0xff00ff00u );
    ExpectBytes( first, 0, 0, 2, std::as_bytes( std::span{ written } ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, copy ) );
    ExpectBytes( copy, 0, 0, 2, std::as_bytes( std::span{ pixels } ) );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    ExpectBytes( second, 0, 0, 2, std::as_bytes( std::span{ pixels } ) );
}

TEST_F( NativeTexture, ClearMrtUsesLinearViewsAndRejectsMissingStencilBeforeColorWrites )
{
    int first = 0, second = 0, depth = 0;
    const TextureDesc desc{ 4, 3, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 3, 1, IMAGE_FORMAT_NV_DST16, false, false, true }, depth ) );
    const ColorTarget colors[]{ { first, true }, { second } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, depth ) );
    BufferClear clear{ { 0, 0, 4, 3 } };
    clear.color = true;
    clear.rgba = { 32, 64, 128, 123 };
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    clear.rgba = { 8, 16, 24, 40 };
    clear.stencil = true;
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.ClearBuffers( context.Get(), clear ) );
    clear.stencil = false;
    clear.depth = true;
    clear.viewport = { 1, 0, 3, 2 };
    const DX11::CopyRect clip{ 0, 1, 3, 2 };
    clear.scissor = &clip;
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[0].srgb );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    std::array<uint32_t, 12> expected{};
    expected.fill( 0x7b804020u );
    expected[5] = expected[6] = 0x28181008u;
    for ( int handle : { first, second } ) ExpectBytes( handle, 0, 0, 3, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, LinearFramebufferClearQuantizesGammaTableButPreservesAlpha )
{
    MathLib_Init();
    int target = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 1, 1, 1, IMAGE_FORMAT_RGBA8888, false, true }, target ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { target }, NoTarget, nullptr, nullptr, nullptr ) );
    BufferClear clear{ { 0, 0, 1, 1 } };
    clear.color = clear.linearFramebuffer = true;
    clear.rgba = { 128, 242, 243, 77 };
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    const std::array<uint8_t, 4> expected{ uint8_t( GammaToLinear( 128 * ( 1.f / 255.f ) ) * 255.f ),
        uint8_t( GammaToLinear( 242 * ( 1.f / 255.f ) ) * 255.f ), 255, 77 };
    ExpectBytes( target, 0, 0, 1, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, PartialDepthAndStencilClearsPreserveOtherChannelsAndSharedBorder )
{
    int color = 0, depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 3, 1, IMAGE_FORMAT_RGBA8888, false, true }, color ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 6, 5, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, depth ) );
    constexpr UINT both = D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL;
    ASSERT_EQ( S_OK, store.ClearDepthStencil( context.Get(), { 0, 0, 6, 5 }, both, true, 0x63 ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { color }, depth, nullptr, nullptr, nullptr ) );
    const D3D11_VIEWPORT original{ 0, 0, 4, 3, 0.25f, 0.75f };
    context->RSSetViewports( 1, &original );
    ASSERT_EQ( S_OK, store.ClearDepthStencil( context.Get(), { 1, 0, 3, 2 }, D3D11_CLEAR_DEPTH, false ) );
    const DX11::CopyRect clip{ 0, 1, 3, 3 };
    BufferClear state{ { 0, 0, 4, 3 }, &clip };
    ASSERT_EQ( S_OK, store.ClearStencilRectangle( context.Get(), state, { -1, 0, 6, 5 }, 0xa5 ) );
    EXPECT_EQ( S_FALSE, store.ClearStencilRectangle( context.Get(), state, { 3, 0, 2, 2 }, 0xff ) );
    ASSERT_EQ( S_OK, store.ClearDepthStencil( context.Get(), { 2, 1, 1, 1 }, both, true ) );
    EXPECT_EQ( E_INVALIDARG, store.ClearDepthStencil( context.Get(), { 2, 1, INT_MAX, 1 }, both, false ) );
    EXPECT_EQ( E_INVALIDARG, store.ClearDepthStencil( context.Get(), { 4, 0, 1, 1 }, both, false ) );
    UINT count = 1;
    D3D11_VIEWPORT restored{};
    context->RSGetViewports( &count, &restored );
    EXPECT_EQ( 1u, count );
    EXPECT_EQ( 0, std::memcmp( &original, &restored, sizeof( original ) ) );
    EXPECT_EQ( color, store.CurrentTargets( context.Get() ).colors[0].handle );
    ComPtr<ID3D11DepthStencilView> view;
    context->OMGetRenderTargets( 0, nullptr, &view );
    ASSERT_NE( nullptr, view.Get() );
    ComPtr<ID3D11Resource> resource;
    view->GetResource( &resource );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = 6;
    desc.Height = 5;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &staging ) );
    context->CopyResource( staging.Get(), resource.Get() );
    D3D11_MAPPED_SUBRESOURCE mapped{};
    ASSERT_EQ( S_OK, context->Map( staging.Get(), 0, D3D11_MAP_READ, 0, &mapped ) );
    for ( UINT y = 0; y < 5; ++y )
    {
        auto *row = reinterpret_cast<const uint32_t *>( static_cast<const std::byte *>( mapped.pData ) + y * mapped.RowPitch );
        for ( UINT x = 0; x < 6; ++x )
        {
            const uint32_t z = x >= 1 && x < 4 && y < 2 ? 0xffffffu : 0;
            const uint32_t stencil = x < 3 && y >= 1 && y < 3 ? 0xa5000000u : 0x63000000u;
            EXPECT_EQ( x == 2 && y == 1 ? 0u : ( z | stencil ), row[x] ) << x << ',' << y;
        }
    }
    context->Unmap( staging.Get(), 0 );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.ClearDepthStencil( context.Get(), { 0, 0, 1, 1 }, both, false ) );
}

TEST_F( NativeTexture, ReusesDetachedSharedDepthSurfaceAfterFullSizePass )
{
    int smaller = 0, full = 0, depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 2, 1, IMAGE_FORMAT_RGBA8888, false, true }, smaller ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, full ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_DST16, false, false, true }, depth ) );
    const ColorTarget a[]{ { smaller } }, b[]{ { full } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), a, depth ) );
    ComPtr<ID3D11RenderTargetView> first, second;
    context->OMGetRenderTargets( 1, &first, nullptr );
    ASSERT_NE( nullptr, first.Get() );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), b, depth ) );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), a, depth ) );
    context->OMGetRenderTargets( 1, &second, nullptr );
    EXPECT_EQ( first.Get(), second.Get() );
    // Budget pressure must leave the current pass untouched.
    store.TrimIdleSurfaces();
    ComPtr<ID3D11RenderTargetView> current, afterTrim;
    context->OMGetRenderTargets( 1, &current, nullptr );
    EXPECT_EQ( first.Get(), current.Get() );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), b, depth ) );
    store.TrimIdleSurfaces();
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), a, depth ) );
    context->OMGetRenderTargets( 1, &afterTrim, nullptr );
    ASSERT_NE( nullptr, afterTrim.Get() );
    EXPECT_NE( first.Get(), afterTrim.Get() );
}

TEST_F( NativeTexture, SrgbWriteRechecksLiveTargetsOnlyOnTransition )
{
    int first = 0, second = 0;
    const TextureDesc desc{ 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    const ColorTarget colors[]{ { first, true }, { second, false } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, NoTarget ) );
    auto apply = [&]( bool enabled ) {
        return store.ApplySrgbWrite( context.Get(), enabled, nullptr, nullptr, nullptr );
    };
    ASSERT_EQ( S_OK, apply( true ) );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[1].srgb );
    EXPECT_EQ( S_FALSE, apply( true ) );

    // An external OM change must not bring the detached second slot back.
    ComPtr<ID3D11RenderTargetView> view;
    context->OMGetRenderTargets( 1, &view, nullptr );
    context->OMSetRenderTargets( 1, view.GetAddressOf(), nullptr );
    ASSERT_EQ( S_OK, apply( false ) );
    const auto live = store.CurrentTargets( context.Get() );
    EXPECT_EQ( first, live.colors[0].handle );
    EXPECT_FALSE( live.colors[0].srgb );
    EXPECT_EQ( NoTarget, live.colors[1].handle );
    context->ClearState();
    EXPECT_EQ( S_FALSE, apply( false ) );
    EXPECT_EQ( S_FALSE, apply( true ) );
    EXPECT_EQ( NoTarget, store.CurrentTargets( context.Get() ).colors[0].handle );
}

TEST_F( NativeTexture, ExpandedMrtPreservesOtherSlotOnDestroyAndWritesBackAfterClearState )
{
    int first = 0, second = 0, depth = 0;
    const TextureDesc desc{ 2, 2, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 4, 1, IMAGE_FORMAT_NV_DST16, false, false, true }, depth ) );
    const ColorTarget colors[]{ { first }, { second, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), colors, depth ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), first ) );
    ID3D11RenderTargetView *views[2]{};
    context->OMGetRenderTargets( 2, views, nullptr );
    ComPtr<ID3D11RenderTargetView> output;
    output.Attach( views[1] );
    EXPECT_EQ( nullptr, views[0] );
    if ( views[0] ) views[0]->Release();
    ASSERT_NE( nullptr, output.Get() );
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    output->GetDesc( &view );
    EXPECT_EQ( DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, view.Format );
    const float red[]{ 1, 0, 0, 1 };
    context->ClearRenderTargetView( output.Get(), red );
    context->ClearState();
    std::array<uint32_t, 4> expected{};
    expected.fill( 0xff0000ffu );
    ExpectBytes( second, 0, 0, 2, std::as_bytes( std::span{ expected } ) );
    EXPECT_EQ( NoTarget, store.CurrentTargets( context.Get() ).colors[1].handle );
    EXPECT_EQ( NoTarget, store.CurrentTargets( context.Get() ).depth );
    int larger = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true }, larger ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { larger }, NoTarget, nullptr, nullptr, nullptr ) );
    expected.fill( 0x12345678u );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), second,
        { 0, 0, 0, 0, 2, 2, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ expected } ) } ) );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    ExpectBytes( second, 0, 0, 2, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, SrgbRequestsKeepHdrLinearThroughClearStretchAndReadback )
{
    MathLib_Init();
    int hdr = 0, depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 2, 1, 1, IMAGE_FORMAT_RGBA16161616F, false, true }, hdr ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_INTZ, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 1, depth, true ) );
    auto sample = Input( PS, 1 );
    ASSERT_NE( nullptr, sample.Get() );
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    sample->GetDesc( &srv );
    EXPECT_EQ( DXGI_FORMAT_R24_UNORM_X8_TYPELESS, srv.Format );

    // A larger shared depth surface also exercises the expanded color view.
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { hdr, true }, depth, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( nullptr, Input( PS, 1 ).Get() );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( context.Get(), PS, 1, depth, true ) );
    ComPtr<ID3D11RenderTargetView> output;
    context->OMGetRenderTargets( 1, &output, nullptr );
    ASSERT_NE( nullptr, output.Get() );
    D3D11_RENDER_TARGET_VIEW_DESC rtv{};
    output->GetDesc( &rtv );
    EXPECT_EQ( DXGI_FORMAT_R16G16B16A16_FLOAT, rtv.Format );
    const float bright[]{ 4.f, 0.f, 0.f, 1.f };
    context->ClearRenderTargetView( output.Get(), bright );
    BufferClear clear{ { 1, 0, 1, 1 } };
    clear.color = clear.linearFramebuffer = true;
    clear.rgba = { 0, 255, 64, 0 };
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    std::array<float, 4> pixel{};
    ASSERT_EQ( S_OK, store.ReadPixels( context.Get(), { 0, 0, 2, 1 }, 1, 1,
                                      reinterpret_cast<unsigned char *>( pixel.data() ), IMAGE_FORMAT_RGBA32323232F, 0 ) );
    EXPECT_FLOAT_EQ( 2.f, pixel[0] );
    EXPECT_FLOAT_EQ( .5f, pixel[1] );
    const auto blue = int( GammaToLinear( 64 * ( 1.f / 255.f ) ) * 255.f );
    EXPECT_NEAR( blue * (.5f / 255.f), pixel[2], .0002f );
    EXPECT_FLOAT_EQ( .5f, pixel[3] );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[0].srgb );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { hdr, false }, depth, nullptr, nullptr, nullptr ) );
    EXPECT_FALSE( store.CurrentTargets( context.Get() ).colors[0].srgb );
    ASSERT_EQ( S_OK, store.UnbindTargets( context.Get() ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 0, hdr, true ) );
    sample = Input( PS, 0 );
    ASSERT_NE( nullptr, sample.Get() );
    sample->GetDesc( &srv );
    EXPECT_EQ( DXGI_FORMAT_R16G16B16A16_FLOAT, srv.Format );
}

TEST_F( NativeTexture, FlashlightDummyDiscardsColorAndKeepsIndependentDepth )
{
    int dummy = 0, depth = 0, color = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_NV_NULL, false, true }, dummy ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_NV_DST16, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_RGBA8888, false, true }, color ) );
    ASSERT_GT( dummy, 0 );
    const auto *desc = store.Describe( dummy );
    ASSERT_NE( nullptr, desc );
    EXPECT_EQ( 8u, desc->width );
    EXPECT_EQ( 8u, desc->height );
    EXPECT_EQ( IMAGE_FORMAT_NV_NULL, desc->format );
    EXPECT_FALSE( desc->sampleable );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 1, depth, false ) );
    auto depthInput = Input( PS, 1 );
    ASSERT_NE( nullptr, depthInput.Get() );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), PS, 1, dummy, false ) );
    EXPECT_EQ( depthInput.Get(), Input( PS, 1 ).Get() );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), VS, 0, dummy, true ) );
    const TextureUpload upload{ 0, 0, 0, 0, 8, 8, IMAGE_FORMAT_NV_NULL, {} };
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Upload( context.Get(), dummy, upload ) );

    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { color }, NoTarget, nullptr, nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { dummy, true }, depth, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( nullptr, Input( PS, 1 ).Get() );
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    context->OMGetRenderTargets( 1, &rtv, &dsv );
    EXPECT_EQ( nullptr, rtv.Get() );
    ASSERT_NE( nullptr, dsv.Get() );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Bind( context.Get(), PS, 1, depth, false ) );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[0].srgb );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { dummy, false }, depth, nullptr, nullptr, nullptr ) );
    const auto logical = store.CurrentTargets( context.Get() );
    EXPECT_EQ( dummy, logical.colors[0].handle );
    EXPECT_FALSE( logical.colors[0].srgb );
    EXPECT_EQ( depth, logical.depth );
    BufferClear clear{ { 0, 0, 8, 8 } };
    clear.color = clear.depth = true;
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    context->ClearDepthStencilView( dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0 );

    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { color }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 1, { dummy }, NoTarget, nullptr, nullptr, nullptr ) );
    ID3D11RenderTargetView *outputs[2]{};
    ComPtr<ID3D11DepthStencilView> paired;
    context->OMGetRenderTargets( 2, outputs, &paired );
    EXPECT_EQ( nullptr, outputs[0] );
    EXPECT_NE( nullptr, outputs[1] );
    EXPECT_EQ( dsv.Get(), paired.Get() );
    for ( auto *output : outputs ) if ( output ) output->Release();

    // ShutdownDepthTextureShadows destroys the dummy before the depth cache.
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), dummy ) );
    EXPECT_EQ( nullptr, store.Describe( dummy ) );
    EXPECT_EQ( S_FALSE, store.Destroy( context.Get(), dummy ) );
    ComPtr<ID3D11DepthStencilView> kept;
    context->OMGetRenderTargets( 0, nullptr, &kept );
    EXPECT_EQ( dsv.Get(), kept.Get() );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { dummy }, depth, nullptr, nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { color }, NoTarget, nullptr, nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), {}, NoTarget ) );
    std::array<std::uint16_t, 64> expected;
    expected.fill( 0xffff );
    ExpectBytes( depth, 0, 0, 8, std::as_bytes( std::span{ expected } ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), depth ) );
    EXPECT_EQ( nullptr, Input( PS, 0 ).Get() );
}

TEST_F( NativeTexture, NullTargetValidatesLogicalSizeBeforeChangingAnyBinding )
{
    int dummy = 0, smallTarget = 0, depth = 0, invalid = 42;
    TextureDesc desc{ 8, 8, 1, IMAGE_FORMAT_NV_NULL };
    EXPECT_EQ( E_INVALIDARG, store.Create( device.Get(), desc, invalid ) );
    EXPECT_EQ( 0, invalid );
    desc.renderTarget = true;
    desc.cube = true;
    EXPECT_EQ( E_INVALIDARG, store.Create( device.Get(), desc, invalid ) );
    desc.cube = false;
    desc.levels = 2;
    EXPECT_EQ( E_INVALIDARG, store.Create( device.Get(), desc, invalid ) );
    desc.levels = 1;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, dummy ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 8, 1, IMAGE_FORMAT_RGBA8888, false, true }, smallTarget ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 4, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 2, depth, false ) );
    auto input = Input( VS, 2 );
    ASSERT_NE( nullptr, input.Get() );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { smallTarget }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { dummy }, depth, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( input.Get(), Input( VS, 2 ).Get() );
    ComPtr<ID3D11RenderTargetView> prior;
    context->OMGetRenderTargets( 1, &prior, nullptr );
    EXPECT_NE( nullptr, prior.Get() );

    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { dummy }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 1, { smallTarget }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 1, { dummy }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { dummy }, dummy, nullptr, nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), dummy ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { smallTarget }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( input.Get(), Input( VS, 2 ).Get() );
}

TEST_F( NativeTexture, CompleteTargetSetSwitchesFromMrtToSmallerShadowAndBack )
{
    int first = 0, second = 0, dummy = 0, depth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 16, 16, 1, IMAGE_FORMAT_ARGB8888, false, true }, first ) );
    ASSERT_EQ( IMAGE_FORMAT_BGRA8888, store.Describe( first )->format );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 16, 16, 1, IMAGE_FORMAT_RGBA8888, false, true }, second ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_NV_NULL, false, true }, dummy ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 16, 16, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    const ColorTarget mrt[] = { { first }, { second } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), mrt, depth ) );
    ComPtr<ID3D11RenderTargetView> oldSecond;
    ComPtr<ID3D11DepthStencilView> oldDepth;
    context->OMGetRenderTargets( 0, nullptr, &oldDepth );
    ID3D11RenderTargetView *outputs[2]{};
    context->OMGetRenderTargets( 2, outputs, nullptr );
    if ( outputs[0] ) outputs[0]->Release();
    oldSecond.Attach( outputs[1] );
    ASSERT_NE( nullptr, oldSecond.Get() );
    const auto saved = store.CurrentTargets( context.Get() );
    auto shadow = saved;
    ASSERT_EQ( S_OK, shadow.Set( 0, { dummy }, depth ) );
    for ( UINT slot = 1; slot < 4; ++slot ) ASSERT_EQ( S_OK, shadow.Set( slot, { -1 }, NoTarget ) );
    ASSERT_EQ( S_OK, store.CommitTargets( context.Get(), shadow, nullptr, nullptr, nullptr ) );
    ComPtr<ID3D11DepthStencilView> current;
    context->OMGetRenderTargets( 2, outputs, &current );
    EXPECT_EQ( oldDepth.Get(), current.Get() );
    for ( auto *output : outputs )
    {
        EXPECT_EQ( nullptr, output );
        if ( output ) output->Release();
    }
    ASSERT_EQ( S_OK, store.CommitTargets( context.Get(), saved, nullptr, nullptr, nullptr ) );
    context->OMGetRenderTargets( 2, outputs, nullptr );
    EXPECT_NE( nullptr, outputs[0] );
    EXPECT_EQ( oldSecond.Get(), outputs[1] );
    for ( auto *output : outputs ) if ( output ) output->Release();
}

TEST_F( NativeTexture, SupportedShadowFallbackUsesBgr565Storage )
{
    UINT support = 0;
    constexpr UINT required = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_RENDER_TARGET;
    if ( FAILED( device->CheckFormatSupport( DXGI_FORMAT_B5G6R5_UNORM, &support ) ) || ( support & required ) != required )
        GTEST_SKIP() << "Optional 565 render target unavailable";
    int target = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 1, IMAGE_FORMAT_RGB565, false, true, false, false }, target ) );
    EXPECT_EQ( IMAGE_FORMAT_BGR565, store.Describe( target )->format );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { target }, NoTarget, nullptr, nullptr, nullptr ) );
    ComPtr<ID3D11RenderTargetView> view;
    context->OMGetRenderTargets( 1, &view, nullptr );
    ASSERT_NE( nullptr, view.Get() );
    D3D11_RENDER_TARGET_VIEW_DESC desc{};
    view->GetDesc( &desc );
    EXPECT_EQ( DXGI_FORMAT_B5G6R5_UNORM, desc.Format );
}

TEST( NativeUploadLayout, CompressedTailAndPaddedRowsUseBytesPerBlock )
{
    std::array<std::byte, 128> bytes{};
    TextureUpload upload;
    for ( auto fmt : { IMAGE_FORMAT_DXT1, IMAGE_FORMAT_DXT1_ONEBITALPHA, IMAGE_FORMAT_DXT3,
                       IMAGE_FORMAT_DXT5, IMAGE_FORMAT_ATI1N, IMAGE_FORMAT_ATI2N } )
    {
        const UINT block = fmt == IMAGE_FORMAT_DXT1 || fmt == IMAGE_FORMAT_DXT1_ONEBITALPHA ||
                           fmt == IMAGE_FORMAT_ATI1N ? 8u : 16u;
        ASSERT_TRUE( MakeTextureUpload( upload, 3, 0, 0, 0, 0, 1, 1, fmt, 0, bytes.data() ) );
        EXPECT_EQ( block, upload.bytes.size() );
        ASSERT_TRUE( MakeTextureUpload( upload, 0, 0, 0, 0, 0, 8, 8, fmt, 40, bytes.data() ) );
        EXPECT_EQ( 40 + 2 * block, upload.bytes.size() );
        EXPECT_FALSE( MakeTextureUpload( upload, 0, 0, 0, 0, 0, 8, 8, fmt, 15, bytes.data() ) );
    }
    EXPECT_FALSE( MakeTextureUpload( upload, 0, 0, 0, 0, 0, INT_MAX, 1, IMAGE_FORMAT_RGBA8888, 0, bytes.data() ) );
}

TEST_F( NativeTexture, SystemMemoryLocksAndCopiesSubDRectangleToOrigin )
{
    int src[1]{}, dst[1]{};
    ASSERT_EQ( S_OK, store.CreateFrames( device.Get(), src, 4, 3, 0, IMAGE_FORMAT_RGBA32323232F,
                                        1, 1, TEXTURE_CREATE_SYSMEM, "SubD", nullptr ) );
    ASSERT_EQ( S_OK, store.CreateFrames( device.Get(), dst, 2, 2, 0, IMAGE_FORMAT_RGBA32323232F,
                                        1, 1, TEXTURE_CREATE_DEFAULT_POOL | TEXTURE_CREATE_VERTEXTEXTURE, "GPU", nullptr ) );
    EXPECT_FALSE( store.Describe( src[0] )->sampleable );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), VS, 0, src[0], false ) );
    void *pixels = nullptr;
    ASSERT_EQ( S_OK, store.LockSystem( src[0], pixels ) );
    ASSERT_NE( nullptr, pixels );
    std::array<float, 48> values{};
    for ( size_t i = 0; i < values.size(); ++i ) values[i] = float( i );
    std::memcpy( pixels, values.data(), sizeof values );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.LockSystem( src[0], pixels ) );
    EXPECT_EQ( nullptr, pixels );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.Destroy( context.Get(), src[0] ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.UpdateSurface( context.Get(), dst[0], src[0], 1, 1, 3, 3 ) );
    ASSERT_EQ( S_OK, store.UnlockSystem( src[0] ) );
    EXPECT_EQ( DXGI_ERROR_INVALID_CALL, store.UnlockSystem( src[0] ) );
    EXPECT_EQ( E_INVALIDARG, store.UpdateSurface( context.Get(), dst[0], src[0], 1, 1, 3, 4 ) );
    ASSERT_EQ( S_OK, store.UpdateSurface( context.Get(), dst[0], src[0], 1, 1, 3, 3 ) );
    const std::array<float, 16> expected{ 20,21,22,23,24,25,26,27,36,37,38,39,40,41,42,43 };
    ExpectBytes( dst[0], 0, 0, 2, std::as_bytes( std::span{ expected } ) );
    EXPECT_EQ( S_OK, store.Destroy( context.Get(), src[0] ) );
    EXPECT_EQ( E_INVALIDARG, store.LockSystem( src[0], pixels ) );
}

TEST_F( NativeTexture, InvalidFrameRequestsClearAllOutputHandles )
{
    int handles[]{ 1, 2 };
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.CreateFrames( device.Get(), handles, 4, 4, 0, IMAGE_FORMAT_BGRA8888,
                                                         1, 1, TEXTURE_CREATE_CUBEMAP | TEXTURE_CREATE_SYSMEM,
                                                         "invalid", nullptr ) );
    EXPECT_EQ( 0, handles[0] );
    EXPECT_EQ( 0, handles[1] );
    EXPECT_TRUE( store.Empty() );
}

TEST_F( NativeTexture, ReadPixelsUsesStoredSrgbBytesAndCallerPitch )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 2, 1, IMAGE_FORMAT_RGBA8888, false, true }, handle ) );
    const std::array<uint32_t, 8> pixels{ 0, 0xff123456, 0xffabcdef, 0, 0, 0xff204080, 0xff010203, 0 };
    TextureUpload upload{ 0, 0, 0, 0, 4, 2, IMAGE_FORMAT_RGBA8888, std::as_bytes( std::span{ pixels } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { handle, true }, NoTarget, nullptr, nullptr, nullptr ) );
    std::array<unsigned char, 16> dst;
    dst.fill( 0xcc );
    const DX11::CopyRect crop{ 1, 0, 2, 2 };
    EXPECT_EQ( E_INVALIDARG, store.ReadPixels( context.Get(), crop, 2, 2, dst.data(), IMAGE_FORMAT_BGR888, 5 ) );
    ASSERT_EQ( S_OK, store.ReadPixels( context.Get(), crop, 2, 2, dst.data(), IMAGE_FORMAT_BGR888, 8 ) );
    const std::array<unsigned char, 16> expected{ 0x12,0x34,0x56, 0xab,0xcd,0xef, 0xcc,0xcc,
                                                 0x20,0x40,0x80, 1,2,3, 0xcc,0xcc };
    EXPECT_EQ( expected, dst );
    ASSERT_EQ( S_OK, store.ReadPixels( context.Get(), { 1, 0, 1, 1 }, 2, 1, dst.data(), IMAGE_FORMAT_RGBA8888, 0 ) );
    EXPECT_TRUE( store.CurrentTargets( context.Get() ).colors[0].srgb );
}

TEST_F( NativeTexture, MsaaBackBufferClearsAndRoundTripsStoredColors )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 4;
    desc.ArraySize = desc.MipLevels = 1;
    desc.SampleDesc.Count = 4;
    for ( auto format : { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT } )
    {
        UINT quality = 0;
        ASSERT_EQ( S_OK, device->CheckMultisampleQualityLevels( format, desc.SampleDesc.Count, &quality ) );
        if ( !quality ) GTEST_SKIP() << "4x unavailable for " << format;
    }
    desc.Format = DXGI_FORMAT_B8G8R8A8_TYPELESS;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> surface, depth;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &surface ) );
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &depth ) );
    ComPtr<ID3D11DepthStencilView> dsv;
    ASSERT_EQ( S_OK, device->CreateDepthStencilView( depth.Get(), nullptr, &dsv ) );
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
    view.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    ComPtr<ID3D11RenderTargetView> srgb;
    ASSERT_EQ( S_OK, device->CreateRenderTargetView( surface.Get(), &view, &srgb ) );
    const ColorTarget back[]{ { -1, true } };
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), back, -1, srgb.Get(), dsv.Get() ) );
    int post = 0, singleDepth = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_BGRA8888, false, true }, post ) );
    ASSERT_EQ( S_OK, store.CreatePairedDepth( device.Get(), singleDepth, IMAGE_FORMAT_BGRA8888, 4, 4, "test", false ) );
    const ColorTarget single[]{ { post } };
    EXPECT_EQ( E_INVALIDARG, store.SetTargets( context.Get(), back, singleDepth, srgb.Get() ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTargets( context.Get(), single, -1, nullptr, dsv.Get() ) );

    BufferClear clear{ { 0, 0, 4, 4 } };
    clear.color = clear.depth = clear.stencil = true;
    clear.rgba = { 32, 64, 128, 123 };
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, post ) );
    clear.viewport = { 1, 1, 2, 2 };
    clear.reverseDepth = true;
    clear.rgba = { 8, 16, 24, 40 };
    ASSERT_EQ( S_OK, store.ClearBuffers( context.Get(), clear ) );
    const DX11::CopyRect pixel{ 1, 1, 1, 1 };
    ASSERT_EQ( S_OK, store.CopyTextureToTarget( context.Get(), 0, post, &pixel, &pixel ) );
    std::array<uint32_t, 16> expected{}, actual{};
    expected.fill( 0x7b804020u );
    expected[6] = expected[9] = expected[10] = 0x28181008u;
    ASSERT_EQ( S_OK, store.ReadPixels( context.Get(), { 0, 0, 4, 4 }, 4, 4,
                                      reinterpret_cast<unsigned char *>( actual.data() ), IMAGE_FORMAT_RGBA8888, 0 ) );
    EXPECT_EQ( expected, actual );
    ComPtr<ID3D11RenderTargetView> boundColor;
    ComPtr<ID3D11DepthStencilView> boundDepth;
    context->OMGetRenderTargets( 1, &boundColor, &boundDepth );
    EXPECT_EQ( srgb.Get(), boundColor.Get() );
    EXPECT_EQ( dsv.Get(), boundDepth.Get() );
    ASSERT_EQ( S_OK, store.SetTargets( context.Get(), single, singleDepth ) );
}

TEST_F( NativeTexture, ReadPixelsResolvesMultisampleTargetWithoutDetachingIt )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 4;
    desc.ArraySize = desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 4;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    UINT quality = 0;
    ASSERT_EQ( S_OK, device->CheckMultisampleQualityLevels( desc.Format, desc.SampleDesc.Count, &quality ) );
    if ( !quality ) GTEST_SKIP() << "4x MSAA unavailable";
    ComPtr<ID3D11Texture2D> surface;
    ASSERT_EQ( S_OK, device->CreateTexture2D( &desc, nullptr, &surface ) );
    ComPtr<ID3D11RenderTargetView> view;
    ASSERT_EQ( S_OK, device->CreateRenderTargetView( surface.Get(), nullptr, &view ) );
    const float green[]{ 0,1,0,1 };
    context->ClearRenderTargetView( view.Get(), green );
    context->OMSetRenderTargets( 1, view.GetAddressOf(), nullptr );
    // Full resolve to a typeless default texture, then a partial resolve
    // which must keep the surrounding pixels from the original copy.
    int texture = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_RGBA8888 }, texture ) );
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture ) );
    std::array<uint32_t, 16> resolved;
    resolved.fill( 0xff00ff00u );
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ resolved } ) );
    const float red[]{ 1,0,0,1 };
    context->ClearRenderTargetView( view.Get(), red );
    const DX11::CopyRect corner{ 0, 0, 1, 1 };
    ASSERT_EQ( S_OK, store.CopyTargetToTexture( context.Get(), 0, texture, &corner, &corner ) );
    resolved[0] = 0xff0000ffu;
    ExpectBytes( texture, 0, 0, 4, std::as_bytes( std::span{ resolved } ) );
    context->ClearRenderTargetView( view.Get(), green );
    std::array<unsigned char, 3> pixel{};
    ASSERT_EQ( S_OK, store.ReadPixels( context.Get(), { 0,0,4,4 }, 1, 1, pixel.data(), IMAGE_FORMAT_RGB888, 0 ) );
    const std::array<unsigned char, 3> expected{ 0,255,0 };
    EXPECT_EQ( expected, pixel );
    ComPtr<ID3D11RenderTargetView> bound;
    context->OMGetRenderTargets( 1, &bound, nullptr );
    EXPECT_EQ( view.Get(), bound.Get() );
}

TEST_F( NativeTexture, PaddedBc1CanBeDecodedIntoUncompressedMip )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 8, 1, IMAGE_FORMAT_BGRA8888 }, handle ) );
    // Index zero selects an opaque white endpoint, then an opaque black endpoint.
    const std::array<unsigned char, 20> bytes{ 255,255,0,0,0,0,0,0, 1,2,3,4, 0,0,0,0,0,0,0,0 };
    TextureUpload upload;
    ASSERT_TRUE( MakeTextureUpload( upload, 0, 0, 0, 0, 0, 4, 8, IMAGE_FORMAT_DXT1, 12, bytes.data() ) );
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    std::array<uint32_t, 32> expected;
    expected.fill( 0xff000000 );
    std::fill_n( expected.begin(), 16, 0xffffffff );
    ExpectBytes( handle, 0, 0, 8, std::as_bytes( std::span{ expected } ) );
}
}
