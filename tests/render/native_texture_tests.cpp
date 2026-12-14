#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include "../../src/materialsystem/shaderapidx11/native_textures.h"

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
};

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
    invalid = upload; invalid.format = IMAGE_FORMAT_BGRA8888;
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Upload( context.Get(), handle, invalid ) );
    ExpectBytes( handle, 1, 5, 4, std::as_bytes( std::span{ expected } ) );
}

TEST_F( NativeTexture, CompressedTailUsesOneWholeBlock )
{
    int handle = 0;
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 8, 0, IMAGE_FORMAT_DXT1 }, handle ) );
    const std::array<uint8_t, 8> block{ 0x12, 0x34, 0x56, 0x78, 1, 2, 3, 4 };
    TextureUpload upload{ 3, 0, 0, 0, 1, 1, IMAGE_FORMAT_DXT1, std::as_bytes( std::span{ block } ) };
    ASSERT_EQ( S_OK, store.Upload( context.Get(), handle, upload ) );
    ExpectBytes( handle, 3, 0, 1, upload.bytes );
    upload.level = 0;
    upload.x = 1;
    upload.width = upload.height = 4;
    EXPECT_EQ( E_INVALIDARG, store.Upload( context.Get(), handle, upload ) );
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
    int first = 0, second = 0, small = 0, depth = 0;
    TextureDesc desc{ 4, 4, 1, IMAGE_FORMAT_RGBA8888, false, true };
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, first ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, second ) );
    desc.width = desc.height = 2;
    ASSERT_EQ( S_OK, store.Create( device.Get(), desc, small ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 4, 1, IMAGE_FORMAT_NV_DST16, false, false, true, false }, depth ) );
    EXPECT_EQ( DXGI_ERROR_UNSUPPORTED, store.Bind( context.Get(), PS, 1, depth, false ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), PS, 2, small, false ) );
    const ColorTarget valid[]{ { first }, { second } };
    const ColorTarget mismatch[]{ { small }, { second } };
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
    int dummy = 0, small = 0, depth = 0, invalid = 42;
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
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 4, 8, 1, IMAGE_FORMAT_RGBA8888, false, true }, small ) );
    ASSERT_EQ( S_OK, store.Create( device.Get(), { 8, 4, 1, IMAGE_FORMAT_NV_DST24, false, false, true }, depth ) );
    ASSERT_EQ( S_OK, store.Bind( context.Get(), VS, 2, depth, false ) );
    auto input = Input( VS, 2 );
    ASSERT_NE( nullptr, input.Get() );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { small }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { dummy }, depth, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( input.Get(), Input( VS, 2 ).Get() );
    ComPtr<ID3D11RenderTargetView> prior;
    context->OMGetRenderTargets( 1, &prior, nullptr );
    EXPECT_NE( nullptr, prior.Get() );

    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 0, { dummy }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 1, { small }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 1, { dummy }, NoTarget, nullptr, nullptr, nullptr ) );
    EXPECT_EQ( E_INVALIDARG, store.SetTarget( context.Get(), 0, { dummy }, dummy, nullptr, nullptr, nullptr ) );
    ASSERT_EQ( S_OK, store.Destroy( context.Get(), dummy ) );
    ASSERT_EQ( S_OK, store.SetTarget( context.Get(), 1, { small }, NoTarget, nullptr, nullptr, nullptr ) );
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
    const auto saved = store.CurrentTargets();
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
}
