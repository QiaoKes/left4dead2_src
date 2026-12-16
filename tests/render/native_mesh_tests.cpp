#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_mesh.h"
#include "../../src/materialsystem/shaderapidx11/native_pass_bindings.h"
#include "../../src/materialsystem/shaderapidx11/native_static_mesh.h"
#include <array>
#include <cstring>
#include <vector>

namespace
{
using DX11::DynamicMeshBuffers;

TEST( NativeMesh, InstanceBindingsReuseOnlyWithinPass )
{
    DX11::SourceRenderContext state;
    ShaderStencilState_t stencil;
    DX11::LayoutKey key{ 0, 0, 32, 0, 0 };
    DX11::PassBindings bindings;
    auto select = [&] { bindings.Select( state, key, stencil ); };
    select();
    EXPECT_TRUE( bindings.programs && bindings.fixed && bindings.views && bindings.samplers );
    bindings.first = false;
    bindings.comparisonMask = 2;

    // Skinning, wound and tint constants require a new upload without
    // invalidating the shaders, views or fixed state.
    const float color[4]{ 1.f, .5f, .25f, 1.f };
    ASSERT_TRUE( state.SetPixelConstants( 5, color, 1 ) );
    select();
    EXPECT_FALSE( bindings.programs || bindings.fixed || bindings.views || bindings.samplers );
    EXPECT_EQ( bindings.comparisonMask, 2u );

    state.BindTexture( Sampler_t( 1 ), 71 );
    select();
    EXPECT_TRUE( bindings.views && bindings.samplers );
    EXPECT_FALSE( bindings.programs || bindings.fixed );
    state.Pipeline().point[1] = true;
    select();
    EXPECT_TRUE( bindings.samplers );
    EXPECT_FALSE( bindings.views );
    state.BindVertexTexture( VertexTextureSampler_t( 0 ), 19 );
    select();
    EXPECT_TRUE( bindings.views && bindings.samplers );
    state.UnbindTexture( 71 );
    select();
    EXPECT_TRUE( bindings.views && bindings.samplers );

    stencil.m_nReferenceValue = 8;
    select();
    EXPECT_TRUE( bindings.fixed );
    EXPECT_FALSE( bindings.programs || bindings.views || bindings.samplers );
    stencil.m_nWriteMask = 1;
    select();
    EXPECT_TRUE( bindings.fixed );

    key.flexStride = 16;
    select();
    EXPECT_TRUE( bindings.programs && bindings.views && bindings.samplers );
    EXPECT_EQ( bindings.comparisonMask, 0u );
    state.SetPixelIndex( state.PixelIndex() + 1 );
    select();
    EXPECT_TRUE( bindings.programs && bindings.views && bindings.samplers );
    DX11::PassBindings next;
    next.Select( state, key, stencil );
    EXPECT_TRUE( next.programs && next.fixed && next.views && next.samplers );
}

TEST( NativeMesh, BatchLimitsRespectStrideAndIndependentWrap )
{
    EXPECT_EQ( DX11::VertexCapacity( 1536 * 1024, 16 ), 65535 );
    EXPECT_EQ( DX11::VertexCapacity( 1536 * 1024, 32 ), 49152 );
    EXPECT_EQ( DX11::VertexCapacity( 384 * 1024, 32 ), 12288 );
    EXPECT_EQ( DX11::VertexCapacity( 384 * 1024, 0 ), 0 );
    EXPECT_EQ( DX11::UntilFlush( 65535, 65534 ), 1 );
    EXPECT_EQ( DX11::UntilFlush( 32768, 32768 ), 32768 );
    EXPECT_EQ( DX11::UntilFlush( 0, 0 ), 0 );
}

TEST( NativeMesh, BindsSeparateConstantBanksAndRestoresAfterRelease )
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                      D3D11_SDK_VERSION, &device, nullptr, &context ) );
    DX11::SourceRenderContext state;
    DynamicMeshBuffers buffers;
    const float vs[] = { 1, 2, 3, 4 }, ps[] = { 5, 6, 7, 8 };
    ASSERT_TRUE( state.SetVertexConstants( 4, vs, 1 ) );
    ASSERT_TRUE( state.SetPixelConstants( 4, ps, 1 ) );
    auto check = [&]( ID3D11Buffer *buffer, const float *expected, UINT first ) {
        ASSERT_NE( buffer, nullptr );
        D3D11_BUFFER_DESC desc{};
        buffer->GetDesc( &desc );
        ASSERT_TRUE( desc.ByteWidth == DX11::SourceRenderContext::MaxConstantRegisters * 16u || desc.ByteWidth == 65536u );
        ASSERT_LE( first + DX11::SourceRenderContext::MaxConstantRegisters, desc.ByteWidth / 16 );
        ASSERT_EQ( first % 16, 0u );
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> readback;
        ASSERT_EQ( S_OK, device->CreateBuffer( &desc, nullptr, &readback ) );
        context->CopyResource( readback.Get(), buffer );
        D3D11_MAPPED_SUBRESOURCE mapped{};
        ASSERT_EQ( S_OK, context->Map( readback.Get(), 0, D3D11_MAP_READ, 0, &mapped ) );
        for ( int i = 0; i < 4; ++i )
            EXPECT_FLOAT_EQ( static_cast<const float *>( mapped.pData )[first * 4 + 16 + i], expected[i] );
        context->Unmap( readback.Get(), 0 );
    };
    ComPtr<ID3D11DeviceContext1> context1;
    D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
    const bool ranges = SUCCEEDED( context.As( &context1 ) ) &&
        SUCCEEDED( device->CheckFeatureSupport( D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof( options ) ) ) &&
        options.ConstantBufferOffsetting && options.MapNoOverwriteOnDynamicConstantBuffer;
    ComPtr<ID3D11Buffer> firstPage;
    for ( int i = 0; i < 2051; ++i )
    {
        const float changed[]{ float(i+1), 2, 3, 4 };
        ASSERT_TRUE( state.SetVertexConstants( 4, changed, 1 ) );
        ASSERT_EQ( S_OK, buffers.BindConstants( context.Get(), state ) );
        EXPECT_FALSE( state.VertexConstantsDirty() );
        EXPECT_FALSE( state.PixelConstantsDirty() );
        ComPtr<ID3D11Buffer> vertex, pixel;
        UINT v = 0, p = 0, count = 0;
        if ( ranges )
        {
            context1->VSGetConstantBuffers1( 0, 1, &vertex, &v, &count );
            if ( i == 2 ) firstPage = vertex;
            if ( i == 18 ) EXPECT_NE( firstPage.Get(), vertex.Get() );
            if ( i == 2050 ) EXPECT_EQ( firstPage.Get(), vertex.Get() );
            EXPECT_EQ( v, UINT( i < 2 ? i : ( i - 2 ) % 16 ) * 256 );
            EXPECT_EQ( count, 256u );
            context1->PSGetConstantBuffers1( 0, 1, &pixel, &p, &count );
            EXPECT_EQ( p, 0u );
            EXPECT_EQ( count, 256u );
        }
        else
        {
            context->VSGetConstantBuffers( 0, 1, &vertex );
            context->PSGetConstantBuffers( 0, 1, &pixel );
        }
        EXPECT_NE( vertex.Get(), pixel.Get() );
        if ( i < 20 || i == 2050 )
        {
            check( vertex.Get(), changed, v );
            check( pixel.Get(), ps, p );
        }
        if ( i == 1 )
        {
            buffers.ReleaseBindings( context.Get() );
            context->VSGetConstantBuffers( 0, 1, vertex.ReleaseAndGetAddressOf() );
            context->PSGetConstantBuffers( 0, 1, pixel.ReleaseAndGetAddressOf() );
            EXPECT_EQ( vertex.Get(), nullptr );
            EXPECT_EQ( pixel.Get(), nullptr );
        }
        context->ClearState();
    }
}

TEST( NativeMesh, StaticSlicesSurviveAlternationAndDynamicWrites )
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                      D3D11_SDK_VERSION, &device, nullptr, &context ) );
    DynamicMeshBuffers buffers;
    std::array<std::byte, 72> vertices{};
    std::array<uint16_t, 3> indices{0, 1, 2};
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 3, 3, 1 };
    auto submit = [&]( size_t start, uint64_t revision ) {
        DX11::MeshUpload upload{ std::span( vertices ).subspan( start, 36 ), indices, 12 };
        upload.vertexRevision = revision;
        upload.indexRevision = 9;
        EXPECT_EQ( S_OK, buffers.Submit( context.Get(), draw, upload ) );
        ComPtr<ID3D11Buffer> buffer;
        UINT stride, offset;
        context->IAGetVertexBuffers( 0, 1, &buffer, &stride, &offset );
        return buffer;
    };
    auto a = submit( 0, 1 );
    ASSERT_NE( a.Get(), nullptr );
    EXPECT_NE( a.Get(), submit( 36, 1 ).Get() );
    EXPECT_NE( a.Get(), submit( 0, 0 ).Get() );
    EXPECT_EQ( a.Get(), submit( 0, 1 ).Get() );
    auto revised = submit( 0, 2 );
    EXPECT_NE( a.Get(), revised.Get() );
    buffers.ReleaseBindings( context.Get() );
    EXPECT_NE( revised.Get(), submit( 0, 2 ).Get() );
}

TEST( NativeMesh, AppendPreservesByteOffsetsAndWrapsIndependently )
{
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ASSERT_EQ( S_OK, D3D11CreateDevice( nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &level, 1,
                                      D3D11_SDK_VERSION, &device, nullptr, &context ) );
    DynamicMeshBuffers buffers;
    std::vector<std::byte> bytes( 300000 );
    std::array<std::byte, 16> color{};
    std::array<uint16_t, 3> indices{0, 1, 2};
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 3, 3, 1 };
    for ( UINT i = 0; i < 4; ++i )
    {
        DX11::MeshUpload upload{ std::span( bytes ).first( i == 0 ? 36 : bytes.size() ), indices, 12 };
        upload.color = { color, 4, 0, 4 };
        ASSERT_EQ( S_OK, buffers.Submit( context.Get(), draw, upload ) );
        UINT offsets[2]{}, strides[2]{}, ib = 0;
        ID3D11Buffer *vb[2]{};
        context->IAGetVertexBuffers( 0, 2, vb, strides, offsets );
        EXPECT_EQ( offsets[0], i == 1 ? 48u : 0u );
        EXPECT_EQ( offsets[1], i * 16 + 4 );
        for ( auto *v : vb ) if ( v ) v->Release();
        ComPtr<ID3D11Buffer> index;
        DXGI_FORMAT fmt;
        context->IAGetIndexBuffer( &index, &fmt, &ib );
        EXPECT_EQ( ib, i * 16 );
        EXPECT_EQ( fmt, DXGI_FORMAT_R16_UINT );
    }
}

TEST( NativeMesh, ValidatesOnlySelectedIndicesAndAddsVertexBaseOnce )
{
    std::array<std::byte, 8 * 12> vertices{};
    std::array<uint16_t, 5> indices{ 999, 2, 3, 4, 999 };
    DX11::MeshUpload upload{ vertices, indices, 12, 2 };
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 3, 1, 3, 3, 1 };
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), S_OK );
    indices[1] = 1;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    indices[1] = 5;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    indices[1] = 2;
    draw.vertexBase++;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
}

TEST( NativeMesh, ChecksUnsignedIndicesInUnalignedBlocksAndTail )
{
    std::array<std::byte, 65536> vertices{};
    std::array<uint16_t, 20> indices{};
    indices.fill( 65535 );
    indices.front() = indices.back() = 0;
    DX11::MeshUpload upload{ vertices, indices, 1, 32768 };
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 1, 32768, 18, 1 };
    ASSERT_EQ( S_OK, DynamicMeshBuffers::Validate( draw, upload ) );
    for ( unsigned i = 1; i <= 18; ++i )
    {
        indices[i] = 32767;
        EXPECT_EQ( E_INVALIDARG, DynamicMeshBuffers::Validate( draw, upload ) );
        indices[i] = 32768;
    }
    draw.vertexCount--;
    indices[8] = 65535;
    EXPECT_EQ( E_INVALIDARG, DynamicMeshBuffers::Validate( draw, upload ) );
}

TEST( NativeMesh, RejectsInvalidRangesAndUnsupportedCombinations )
{
    std::array<std::byte, 36> vertices{};
    std::array<uint16_t, 3> indices{ 0, 1, 2 };
    DX11::MeshUpload upload{ vertices, indices, 12 };
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 3, 3, 1 };
    for ( int first : { -1, 1, INT32_MAX } )
    {
        draw.primitiveFirstIndex = first;
        EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    }
    draw.primitiveFirstIndex = 0;
    draw.indexCount = 2;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    draw.indexCount = 3;
    upload.minVertex = UINT32_MAX;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    upload.minVertex = 0;
    upload.stride = 0;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    upload.stride = 11;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    upload.stride = 12;
    draw.instanceCount = 2;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_NOTIMPL );
    draw.instanceCount = 1;
    draw.primitiveType = MATERIAL_TRIANGLE_STRIP;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), S_OK );
    draw.primitiveType = MATERIAL_HETEROGENOUS;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_NOTIMPL );
}

TEST( NativeMesh, RawStaticPropLightingSurvivesZeroBuilderCursor )
{
    std::array<std::byte, 36> vertices{};
    std::array<uint16_t, 3> indices{ 2, 0, 1 };
    DX11::MeshUpload upload{ vertices, indices, 12 };
    const DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 3, 3, 1 };
    for ( unsigned stride : { 4u, 12u } )
    {
        DX11::VertexStorage color;
        color.stride = stride;
        color.format = stride == 4 ? VERTEX_SPECULAR : VERTEX_NORMAL;
        color.bytes.resize( 4 * stride );
        auto *target = color.bytes.data();
        // CColorMeshData writes directly, so End() reports zero advances.
        std::memset( target, 0x9c, color.bytes.size() );
        color.FinishMeshWrite( false, false, 0, 17 );
        ASSERT_EQ( color.bytes.size(), 4 * stride );
        EXPECT_EQ( target, color.bytes.data() );
        EXPECT_EQ( color.bytes.back(), 0x9c );
        EXPECT_EQ( color.revision, 17u );
        upload.color = { std::as_bytes( std::span( color.bytes ) ), stride, color.format, stride, color.revision };
        EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), S_OK );
        upload.color.offset += stride;
        EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    }
}

TEST( NativeMesh, DynamicMeshStillTrimsUnusedReservation )
{
    DX11::VertexStorage vb;
    vb.stride = 12;
    vb.bytes.resize( 8 * vb.stride );
    vb.FinishMeshWrite( true, false, 5, 0 );
    EXPECT_EQ( vb.bytes.size(), 5 * 12u );
    vb.FinishMeshWrite( true, false, 0, 0 );
    EXPECT_TRUE( vb.bytes.empty() );
}

TEST( NativeMesh, IndependentColorStreamAndWideIndicesHaveCheckedBounds )
{
    std::array<std::byte, 36> vertices{};
    std::array<std::byte, 16> colors{};
    std::array<uint32_t, 3> indices{ 2, 0, 1 };
    DX11::MeshUpload upload{ vertices, {}, 12 };
    upload.indices32 = indices;
    upload.color = { colors, 4, VERTEX_SPECULAR, 4 };
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 3, 3, 1 };
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), S_OK );
    upload.color.offset++;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
    upload.color.offset = 0;
    indices[2] = 65537;
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
}

TEST( NativeMesh, AllowsInitializedRangesAbovePreviewLimit )
{
    std::vector<std::byte> vertices( 32769 * 12 );
    std::vector<uint16_t> indices( 32769 );
    indices.back() = 32768;
    DX11::MeshUpload upload{ vertices, indices, 12 };
    DX11::SourceMeshDraw draw{ MATERIAL_TRIANGLES, 0, 0, 32769, 32769, 1 };
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), S_OK );
    upload.vertices = upload.vertices.first( 32768 * 12 );
    EXPECT_EQ( DynamicMeshBuffers::Validate( draw, upload ), E_INVALIDARG );
}
}
