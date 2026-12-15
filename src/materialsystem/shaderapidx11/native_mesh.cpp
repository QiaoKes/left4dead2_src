#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_mesh.h"
#include "native_matrix.h"
#include <cstring>
#include <algorithm>

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;

HRESULT Upload( ID3D11Device *device, ID3D11DeviceContext *context, UINT bind,
                std::span<const std::byte> data, ComPtr<ID3D11Buffer> &buffer )
{
    D3D11_BUFFER_DESC desc{};
    if ( buffer ) buffer->GetDesc( &desc );
    if ( desc.ByteWidth < data.size() )
    {
        desc.ByteWidth = static_cast<UINT>( data.size() );
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = bind;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Buffer> replacement;
        const HRESULT hr = device->CreateBuffer( &desc, nullptr, &replacement );
        if ( FAILED( hr ) ) return hr;
        buffer.Swap( replacement );
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = context->Map( buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped );
    if ( FAILED( hr ) ) return hr;
    std::memcpy( mapped.pData, data.data(), data.size() );
    context->Unmap( buffer.Get(), 0 );
    return S_OK;
}
}

namespace
{
D3D11_PRIMITIVE_TOPOLOGY Topology( uint32_t type )
{
    switch ( type )
    {
    case MATERIAL_POINTS: return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    case MATERIAL_LINES: return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case MATERIAL_LINE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
    case MATERIAL_TRIANGLES: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    case MATERIAL_TRIANGLE_STRIP: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    default: return D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    }
}

bool ValidStream( const MeshStream &stream, uint64_t end )
{
    if ( stream.vertices.empty() ) return !stream.stride && !stream.offset;
    return stream.stride && stream.stride <= D3D11_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES &&
           stream.vertices.size() <= UINT32_MAX && stream.offset + end * stream.stride <= stream.vertices.size();
}
}

HRESULT DynamicMeshBuffers::Validate( const SourceMeshDraw &draw, const MeshUpload &upload )
{
    if ( !Topology( draw.primitiveType ) || draw.instanceCount != 1 ) return E_NOTIMPL;
    if ( !upload.stride || upload.stride > D3D11_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES ||
         upload.vertices.size() > UINT32_MAX || upload.vertices.size() % upload.stride ||
         upload.indices.empty() == upload.indices32.empty() ||
         upload.indices.size() > UINT32_MAX / sizeof( uint16_t ) ||
         upload.indices32.size() > UINT32_MAX / sizeof( uint32_t ) ||
         draw.vertexBase < 0 || draw.vertexCount <= 0 || draw.primitiveFirstIndex < 0 ||
         draw.indexCount <= 0 ||
         ( draw.primitiveType == MATERIAL_TRIANGLES && draw.indexCount % 3 ) ||
         ( draw.primitiveType == MATERIAL_LINES && draw.indexCount % 2 ) ||
         ( draw.primitiveType == MATERIAL_TRIANGLE_STRIP && draw.indexCount < 3 ) ||
         ( draw.primitiveType == MATERIAL_LINE_STRIP && draw.indexCount < 2 ) )
        return E_INVALIDARG;

    // CMeshDX8::RenderPass supplies both a vertex range and an independent
    // index segment. Dynamic indices can already include the first vertex.
    const uint64_t endVertex = uint64_t( upload.minVertex ) + draw.vertexCount;
    if ( endVertex + draw.vertexBase > upload.vertices.size() / upload.stride ||
         !ValidStream( upload.color, endVertex + draw.vertexBase ) ||
         !ValidStream( upload.flex, endVertex + draw.vertexBase ) ) return E_INVALIDARG;
    auto validate = [&]( auto indices ) {
        if ( uint64_t( draw.primitiveFirstIndex ) + draw.indexCount > indices.size() ) return E_INVALIDARG;
        for ( auto index : indices.subspan( draw.primitiveFirstIndex, draw.indexCount ) )
            if ( index < upload.minVertex || index >= endVertex ) return E_INVALIDARG;
        return S_OK;
    };
    return upload.indices.empty() ? validate( upload.indices32 ) : validate( upload.indices );
}

HRESULT DynamicMeshBuffers::Submit( ID3D11DeviceContext *context, const SourceMeshDraw &draw,
                                   const MeshUpload &upload )
{
    if ( !context || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE ) return E_INVALIDARG;
    HRESULT hr = Validate( draw, upload );
    if ( FAILED( hr ) ) return hr;

    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    SelectDevice( device.Get() );
    auto stream = [&]( UINT type, std::span<const std::byte> bytes, uint64_t revision, StreamKey &last,
                       ComPtr<ID3D11Buffer> &buffer ) -> HRESULT {
        const StreamKey key{ revision, bytes.data(), bytes.size() };
        if ( revision && key == last && buffer ) return S_OK;
        last = {};
        const HRESULT result = Upload( device.Get(), context, type, bytes, buffer );
        if ( SUCCEEDED( result ) && revision ) last = key;
        return result;
    };
    hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.vertices, upload.vertexRevision, m_vbKey, m_vertices );
    if ( FAILED( hr ) ) return hr;
    if ( !upload.color.vertices.empty() )
    {
        hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.color.vertices, upload.color.revision, m_colorKey, m_color );
        if ( FAILED( hr ) ) return hr;
    }
    if ( !upload.flex.vertices.empty() )
    {
        hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.flex.vertices, upload.flex.revision, m_flexKey, m_flex );
        if ( FAILED( hr ) ) return hr;
    }

    // 0xffff is a normal vertex index on DX9, a strip cut on DX11.
    std::vector<uint32_t> expanded;
    auto indices32 = upload.indices32;
    if ( indices32.empty() && ( draw.primitiveType == MATERIAL_TRIANGLE_STRIP || draw.primitiveType == MATERIAL_LINE_STRIP ) &&
         std::find( upload.indices.begin(), upload.indices.end(), UINT16_MAX ) != upload.indices.end() )
    {
        if ( upload.indices.size() > UINT32_MAX / 4 ) return E_INVALIDARG;
        expanded.assign( upload.indices.begin(), upload.indices.end() );
        indices32 = expanded;
    }
    auto data = indices32.empty() ? std::as_bytes( upload.indices ) : std::as_bytes( indices32 );
    hr = stream( D3D11_BIND_INDEX_BUFFER, data, expanded.empty() ? upload.indexRevision : 0, m_ibKey, m_indices );
    if ( FAILED( hr ) ) return hr;

    ID3D11Buffer *streams[]{ m_vertices.Get(), upload.color.vertices.empty() ? nullptr : m_color.Get(),
                             upload.flex.vertices.empty() ? nullptr : m_flex.Get() };
    const UINT strides[]{ upload.stride, upload.color.stride, upload.flex.stride };
    const UINT offsets[]{ 0, upload.color.offset, upload.flex.offset };
    context->IASetVertexBuffers( 0, 3, streams, strides, offsets );
    context->IASetIndexBuffer( m_indices.Get(), indices32.empty() ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT, 0 );
    context->IASetPrimitiveTopology( Topology( draw.primitiveType ) );
    context->DrawIndexed( draw.indexCount, draw.primitiveFirstIndex, draw.vertexBase );
    return S_OK;
}

void DynamicMeshBuffers::SelectDevice( ID3D11Device *device )
{
    if ( m_device.Get() == device ) return;
    Reset();
    m_device = device;
}

HRESULT DynamicMeshBuffers::BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state, const MatrixClipPlanes *planes )
{
    if ( !context || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE ) return E_INVALIDARG;
    ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    SelectDevice( device.Get() );
    // The offline shader binding contract reserves b0 independently per stage.
    auto bind = [&]( const auto &registers, bool dirty, ComPtr<ID3D11Buffer> &buffer ) -> HRESULT {
        if ( buffer && !dirty ) return S_OK;
        const HRESULT hr = Upload( device.Get(), context, D3D11_BIND_CONSTANT_BUFFER,
                                   std::as_bytes( std::span( registers ) ), buffer );
        if ( FAILED( hr ) ) buffer.Reset();
        return hr;
    };
    HRESULT hr = bind( state.VertexRegisters(), state.VertexConstantsDirty(), m_vsConstants );
    if ( FAILED( hr ) ) return hr;
    hr = bind( state.PixelRegisters(), state.PixelConstantsDirty(), m_psConstants );
    if ( FAILED( hr ) ) return hr;
    if ( planes )
    {
        static_assert( sizeof( MatrixClipPlanes ) % 16 == 0 );
        hr = Upload( device.Get(), context, D3D11_BIND_CONSTANT_BUFFER,
                     std::as_bytes( std::span( planes, 1 ) ), m_planes );
        if ( FAILED( hr ) ) return hr;
        context->VSSetConstantBuffers( 3, 1, m_planes.GetAddressOf() );
    }
    context->VSSetConstantBuffers( 0, 1, m_vsConstants.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, m_psConstants.GetAddressOf() );
    state.ClearConstantDirtyFlags();
    return S_OK;
}

void DynamicMeshBuffers::ReleaseBindings( ID3D11DeviceContext *context )
{
    if ( context )
    {
        ComPtr<ID3D11Buffer> bound;
        ID3D11Buffer *empty = nullptr;
        UINT stride = 0, offset = 0;
        ID3D11Buffer *owned[]{ m_vertices.Get(), m_color.Get(), m_flex.Get() };
        for ( UINT slot = 0; slot < 3; ++slot )
        {
            context->IAGetVertexBuffers( slot, 1, bound.ReleaseAndGetAddressOf(), &stride, &offset );
            if ( bound && bound.Get() == owned[slot] )
            {
                stride = offset = 0;
                context->IASetVertexBuffers( slot, 1, &empty, &stride, &offset );
            }
        }
        DXGI_FORMAT format;
        context->IAGetIndexBuffer( bound.ReleaseAndGetAddressOf(), &format, &offset );
        if ( bound && bound.Get() == m_indices.Get() ) context->IASetIndexBuffer( nullptr, DXGI_FORMAT_UNKNOWN, 0 );
        context->VSGetConstantBuffers( 0, 1, bound.ReleaseAndGetAddressOf() );
        if ( bound && bound.Get() == m_vsConstants.Get() ) context->VSSetConstantBuffers( 0, 1, &empty );
        context->VSGetConstantBuffers( 3, 1, bound.ReleaseAndGetAddressOf() );
        if ( bound && bound.Get() == m_planes.Get() ) context->VSSetConstantBuffers( 3, 1, &empty );
        context->PSGetConstantBuffers( 0, 1, bound.ReleaseAndGetAddressOf() );
        if ( bound && bound.Get() == m_psConstants.Get() ) context->PSSetConstantBuffers( 0, 1, &empty );
    }
    Reset();
}

void DynamicMeshBuffers::Reset()
{
    m_vbKey = m_ibKey = m_colorKey = m_flexKey = {};
    m_planes.Reset();
    m_vsConstants.Reset();
    m_psConstants.Reset();
    m_color.Reset();
    m_flex.Reset();
    m_indices.Reset();
    m_vertices.Reset();
    m_device.Reset();
}
}
