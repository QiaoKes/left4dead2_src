#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_mesh.h"
#include <cstring>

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

HRESULT DynamicMeshBuffers::Validate( const SourceMeshDraw &draw, const MeshUpload &upload )
{
    if ( draw.primitiveType != MATERIAL_TRIANGLES || draw.instanceCount != 1 )
        return E_NOTIMPL;
    if ( !upload.stride || upload.stride > D3D11_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES ||
         upload.vertices.size() > UINT32_MAX || upload.vertices.size() % upload.stride ||
         upload.indices.size() > UINT32_MAX / sizeof( uint16_t ) ||
         draw.vertexBase < 0 || draw.vertexCount <= 0 || draw.primitiveFirstIndex < 0 ||
         draw.indexCount <= 0 || draw.indexCount % 3 )
        return E_INVALIDARG;

    // CMeshDX8::RenderPass supplies both a vertex range and an independent
    // index segment. Dynamic indices can already include the first vertex.
    const uint64_t endVertex = uint64_t( upload.minVertex ) + draw.vertexCount;
    if ( endVertex + draw.vertexBase > upload.vertices.size() / upload.stride ||
         uint64_t( draw.primitiveFirstIndex ) + draw.indexCount > upload.indices.size() )
        return E_INVALIDARG;
    for ( uint16_t index : upload.indices.subspan( draw.primitiveFirstIndex, draw.indexCount ) )
        if ( index < upload.minVertex || index >= endVertex ) return E_INVALIDARG;
    return S_OK;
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
    hr = Upload( device.Get(), context, D3D11_BIND_VERTEX_BUFFER, upload.vertices, m_vertices );
    if ( FAILED( hr ) ) return hr;
    hr = Upload( device.Get(), context, D3D11_BIND_INDEX_BUFFER, std::as_bytes( upload.indices ), m_indices );
    if ( FAILED( hr ) ) return hr;

    const UINT offset = 0, stride = upload.stride;
    context->IASetVertexBuffers( 0, 1, m_vertices.GetAddressOf(), &stride, &offset );
    context->IASetIndexBuffer( m_indices.Get(), DXGI_FORMAT_R16_UINT, 0 );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    context->DrawIndexed( draw.indexCount, draw.primitiveFirstIndex, draw.vertexBase );
    return S_OK;
}

void DynamicMeshBuffers::SelectDevice( ID3D11Device *device )
{
    if ( m_device.Get() == device ) return;
    Reset();
    m_device = device;
}

HRESULT DynamicMeshBuffers::BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state )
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
        context->IAGetVertexBuffers( 0, 1, &bound, &stride, &offset );
        if ( bound && bound.Get() == m_vertices.Get() )
        {
            stride = offset = 0;
            context->IASetVertexBuffers( 0, 1, &empty, &stride, &offset );
        }
        DXGI_FORMAT format;
        context->IAGetIndexBuffer( bound.ReleaseAndGetAddressOf(), &format, &offset );
        if ( bound && bound.Get() == m_indices.Get() ) context->IASetIndexBuffer( nullptr, DXGI_FORMAT_UNKNOWN, 0 );
        context->VSGetConstantBuffers( 0, 1, bound.ReleaseAndGetAddressOf() );
        if ( bound && bound.Get() == m_vsConstants.Get() ) context->VSSetConstantBuffers( 0, 1, &empty );
        context->PSGetConstantBuffers( 0, 1, bound.ReleaseAndGetAddressOf() );
        if ( bound && bound.Get() == m_psConstants.Get() ) context->PSSetConstantBuffers( 0, 1, &empty );
    }
    Reset();
}

void DynamicMeshBuffers::Reset()
{
    m_vsConstants.Reset();
    m_psConstants.Reset();
    m_indices.Reset();
    m_vertices.Reset();
    m_device.Reset();
}
}
