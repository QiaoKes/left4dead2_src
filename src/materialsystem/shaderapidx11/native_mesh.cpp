#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_perf_detail.h"
#include "native_mesh.h"
#include "native_resource_trace.h"
#include "native_api_trace.h"
#include "native_matrix.h"
#include <cstring>
#include <algorithm>
#include <emmintrin.h>

namespace DX11
{
using Microsoft::WRL::ComPtr;

HRESULT DynamicMeshBuffers::Upload( ID3D11Device *device, ID3D11DeviceContext *context, UINT bind,
                                    std::span<const std::byte> data, ComPtr<ID3D11Buffer> &buffer, Page *page )
{
    D3D11_BUFFER_DESC desc{};
    // Each stream owns its page. All rotated constant banks are the same
    // size. Standalone constant buffers have a fixed register/plane layout.
    if ( buffer ) desc.ByteWidth = page ? page->capacity : UINT( data.size() );
    if ( desc.ByteWidth < data.size() )
    {
        // One independent append page per stream. Never wrap a sibling's
        // pending slice when it is bound for the same draw.
        desc.ByteWidth = static_cast<UINT>( data.size() );
        if ( page ) desc.ByteWidth = (std::max)( desc.ByteWidth, page->size );
        desc.Usage = D3D11_USAGE_DYNAMIC;
        desc.BindFlags = bind;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        ComPtr<ID3D11Buffer> replacement;
        const HRESULT hr = PerfDetail::Measure<PerfDetail::Buffer>( [&] { return device->CreateBuffer( &desc, nullptr, &replacement ); } );
        if ( FAILED( hr ) ) return hr;
        ResourceTrace::Buffer( replacement.Get(), desc );
        buffer.Swap( replacement );
        if ( page )
        {
            page->end = 0;
            page->capacity = desc.ByteWidth;
        }
    }

    // Constant buffer ranges require 256-byte alignment. IA offsets are bytes.
    const UINT mask = bind == D3D11_BIND_CONSTANT_BUFFER ? 255u : 15u;
    const uint64_t aligned = page ? ( uint64_t( page->end ) + mask ) & ~uint64_t( mask ) : 0;
    const bool append = aligned && aligned + data.size() <= desc.ByteWidth;
    const UINT start = append ? UINT( aligned ) : 0;
    const auto mode = append ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr;
    {
        PerfDetail::Scope sample( bind == D3D11_BIND_CONSTANT_BUFFER ? PerfDetail::ConstantMap :
                                  bind == D3D11_BIND_INDEX_BUFFER ? PerfDetail::IndexMap : PerfDetail::VertexMap );
        hr = context->Map( buffer.Get(), 0, mode, 0, &mapped );
    }
    if ( FAILED( hr ) ) return hr;
    std::memcpy( static_cast<std::byte *>( mapped.pData ) + start, data.data(), data.size() );
    context->Unmap( buffer.Get(), 0 );
    if ( ApiTrace::Enabled() )
    {
        auto &f = ApiTrace::current;
        ++( append ? f.append : f.discard );
        ( append ? f.appendBytes : f.discardBytes ) += data.size();
        ResourceTrace::BufferUpload( buffer.Get(), data.size() );
    }
    if ( page )
    {
        page->offset = start;
        page->end = start + UINT( data.size() );
    }
    return S_OK;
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

HRESULT DynamicMeshBuffers::Validate( const SourceMeshDraw &draw, const MeshUpload &upload, IndexValidationCache *cache )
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
        indices = indices.subspan( draw.primitiveFirstIndex, draw.indexCount );
        // Every draw still checks its own streams, vertex base, topology and
        // initialized lengths. Only static writes have unique revision IDs.
        IndexValidationCache::Slice *slot = nullptr;
        const IndexValidationCache::Slice key{ upload.indexRevision, reinterpret_cast<uintptr_t>( indices.data() ),
            sizeof( indices[0] ), uint32_t( draw.indexCount ), upload.minVertex, uint32_t( draw.vertexCount ) };
        if ( cache && key.revision )
        {
            const uint64_t hash = key.revision * 0x9e3779b97f4a7c15ull ^ ( key.address >> 1 ) ^ key.count;
            slot = &cache->m_slices[hash % cache->m_slices.size()];
            if ( *slot == key )
            {
                ++cache->m_hits;
                return S_OK;
            }
        }
        if constexpr ( sizeof( indices[0] ) == 2 )
        {
            if ( upload.minVertex > UINT16_MAX ) return E_INVALIDARG;
            if ( !upload.minVertex && endVertex > UINT16_MAX ) return S_OK;
            // SSE2 unsigned saturating subtraction detects either bound violation.
            const auto lo = _mm_set1_epi16( short( upload.minVertex ) );
            const auto hi = _mm_set1_epi16( short( std::min<uint64_t>( endVertex - 1, UINT16_MAX ) ) );
            auto bad = _mm_setzero_si128();
            while ( indices.size() >= 8 )
            {
                const auto v = _mm_loadu_si128( reinterpret_cast<const __m128i *>( indices.data() ) );
                bad = _mm_or_si128( bad, _mm_or_si128( _mm_subs_epu16( lo, v ), _mm_subs_epu16( v, hi ) ) );
                indices = indices.subspan( 8 );
            }
            if ( _mm_movemask_epi8( _mm_cmpeq_epi8( bad, _mm_setzero_si128() ) ) != 0xffff ) return E_INVALIDARG;
        }
        for ( auto index : indices )
            if ( index < upload.minVertex || index >= endVertex ) return E_INVALIDARG;
        if ( slot ) *slot = key;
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
    if ( !SelectContext( context ) ) return E_INVALIDARG;
    return SubmitValidated( context, draw, upload );
}

HRESULT DynamicMeshBuffers::SubmitValidated( ID3D11DeviceContext *context, const SourceMeshDraw &draw,
                                            const MeshUpload &upload )
{
    HRESULT hr;
    // Submit and RenderPass::BindConstants have already selected this context.
    UINT starts[4]{};
    auto stream = [&]( UINT type, std::span<const std::byte> bytes, uint64_t revision, unsigned slot,
                       ComPtr<ID3D11Buffer> &buffer ) -> HRESULT {
        // SourceMesh issues a new serial for every static write. Check the
        // span as well: the same index storage can be submitted at different offsets.
        constexpr size_t budget = 256u << 20;
        const StreamKey key{ revision, reinterpret_cast<uintptr_t>( bytes.data() ), bytes.size(), type };
        if ( revision && bytes.size() <= budget )
        {
            auto found = m_resident.find( key );
            if ( found != m_resident.end() )
            {
                if ( ApiTrace::Enabled() ) ++ApiTrace::current.cacheHits;
                m_recent.splice( m_recent.begin(), m_recent, found->second );
                buffer = found->second->buffer;
                return S_OK;
            }
            if ( ApiTrace::Enabled() ) ++ApiTrace::current.cacheMisses;
            while ( m_residentBytes + bytes.size() > budget || m_recent.size() >= 8192 )
            {
                m_residentBytes -= m_recent.back().key.size;
                m_resident.erase( m_recent.back().key );
                if ( ApiTrace::Enabled() ) ++ApiTrace::current.evicted;
                m_recent.pop_back();
            }
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = UINT( bytes.size() );
            desc.BindFlags = type;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            D3D11_SUBRESOURCE_DATA initial{ bytes.data() };
            ComPtr<ID3D11Buffer> created;
            if ( SUCCEEDED( PerfDetail::Measure<PerfDetail::Cache>( [&] { return m_device->CreateBuffer( &desc, &initial, &created ); } ) ) )
            {
                ResourceTrace::Buffer( created.Get(), desc );
                ResourceTrace::BufferUpload( created.Get(), desc.ByteWidth );
                m_recent.push_front( { key, created } );
                m_resident.emplace( key, m_recent.begin() );
                m_residentBytes += bytes.size();
                buffer = created;
                return S_OK;
            }
        }
        auto &page = m_pages[slot];
        page.size = slot == 0 ? 512u << 10 : 128u << 10;
        const HRESULT result = Upload( m_device.Get(), context, type, bytes, m_dynamic[slot], &page );
        if ( SUCCEEDED( result ) )
        {
            buffer = m_dynamic[slot];
            starts[slot] = page.offset;
        }
        return result;
    };
    hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.vertices, upload.vertexRevision, 0, m_vertices );
    if ( FAILED( hr ) ) return hr;
    if ( !upload.color.vertices.empty() )
    {
        hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.color.vertices, upload.color.revision, 1, m_color );
        if ( FAILED( hr ) ) return hr;
    }
    if ( !upload.flex.vertices.empty() )
    {
        hr = stream( D3D11_BIND_VERTEX_BUFFER, upload.flex.vertices, upload.flex.revision, 2, m_flex );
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
    hr = stream( D3D11_BIND_INDEX_BUFFER, data, expanded.empty() ? upload.indexRevision : 0, 3, m_indices );
    if ( FAILED( hr ) ) return hr;

    ID3D11Buffer *streams[]{ m_vertices.Get(), upload.color.vertices.empty() ? nullptr : m_color.Get(),
                             upload.flex.vertices.empty() ? nullptr : m_flex.Get() };
    const UINT strides[]{ upload.stride, upload.color.stride, upload.flex.stride };
    const UINT offsets[]{ starts[0], starts[1] + upload.color.offset, starts[2] + upload.flex.offset };
    if ( ApiTrace::Enabled() )
    {
        uintptr_t key = 0;
        for ( int i = 0; i < 3; ++i )
            key = ApiTrace::Mix( ApiTrace::Mix( ApiTrace::Mix( key, uintptr_t( streams[i] ) ), strides[i] ), offsets[i] );
        ApiTrace::current.state[ApiTrace::VB].Record( key );
        ApiTrace::Bind( ApiTrace::IB, m_indices.Get(), ApiTrace::Mix( starts[3], indices32.empty() ) );
    }
    context->IASetVertexBuffers( 0, 3, streams, strides, offsets );
    context->IASetIndexBuffer( m_indices.Get(), indices32.empty() ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT, starts[3] );
    context->IASetPrimitiveTopology( Topology( draw.primitiveType ) );
    if ( ApiTrace::CountDraws() )
        ApiTrace::current.Draw( draw.primitiveType == MATERIAL_TRIANGLES ? draw.indexCount / 3 :
            draw.primitiveType == MATERIAL_TRIANGLE_STRIP && draw.indexCount >= 3 ? draw.indexCount - 2 : 0 );
    context->DrawIndexed( draw.indexCount, draw.primitiveFirstIndex, draw.vertexBase );
    return S_OK;
}

bool DynamicMeshBuffers::SelectContext( ID3D11DeviceContext *context )
{
    if ( !context ) return false;
    if ( m_immediate.Get() == context ) return true;
    if ( context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE ) return false;
    Reset();
    m_immediate = context;
    context->GetDevice( &m_device );
    D3D11_FEATURE_DATA_D3D11_OPTIONS options{};
    if ( SUCCEEDED( m_device->CheckFeatureSupport( D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof( options ) ) ) &&
         options.ConstantBufferOffsetting && options.MapNoOverwriteOnDynamicConstantBuffer )
    {
        m_immediate.As( &m_ranges );
    }
    return true;
}

HRESULT DynamicMeshBuffers::BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state,
                                           const MatrixClipPlanes *planes, bool continuePass )
{
    if ( !SelectContext( context ) ) return E_INVALIDARG;
    // Within one RenderPass only this function writes b0 and VS b3. Rebind
    // unconditionally at every pass boundary (including after an external blit).
    const bool setVS = !continuePass || !m_vsConstants || state.VertexConstantsDirty();
    const bool setPS = !continuePass || !m_psConstants || state.PixelConstantsDirty();
    // The offline shader binding contract reserves b0 independently per stage.
    auto bind = [&]( std::span<const std::byte> data, bool dirty, ComPtr<ID3D11Buffer> &buffer, Page &page, BankPool &pool ) -> HRESULT {
        if ( buffer && !dirty ) { PerfDetail::Constant( 0 ); return S_OK; }
        page.size = 65536;
        if ( m_ranges && page.end + data.size() > page.size )
        {
            buffer.Swap( pool.spare[pool.next] );
            pool.next = ( pool.next + 1 ) % std::size( pool.spare );
            page.end = 0;
        }
        const HRESULT hr = Upload( m_device.Get(), context, D3D11_BIND_CONSTANT_BUFFER,
                                   data, buffer, m_ranges ? &page : nullptr );
        if ( FAILED( hr ) ) buffer.Reset();
        else PerfDetail::Constant( UINT( data.size() ) );
        return hr;
    };
    HRESULT hr = bind( std::as_bytes( std::span( state.VertexRegisters() ) ), state.VertexConstantsDirty(), m_vsConstants, m_pages[4], m_banks[0] );
    if ( FAILED( hr ) ) return hr;
    hr = bind( std::as_bytes( std::span( state.PixelRegisters() ) ), state.PixelConstantsDirty(), m_psConstants, m_pages[5], m_banks[1] );
    if ( FAILED( hr ) ) return hr;
    constexpr UINT pixelCount = SourceRenderContext::MaxConstantRegisters;
    if ( planes )
    {
        static_assert( sizeof( MatrixClipPlanes ) % 16 == 0 );
        const bool changed = !m_planes || std::memcmp( &m_lastPlanes, planes, sizeof( *planes ) );
        if ( changed )
        {
            hr = Upload( m_device.Get(), context, D3D11_BIND_CONSTANT_BUFFER,
                         std::as_bytes( std::span( planes, 1 ) ), m_planes );
            if ( FAILED( hr ) ) { m_planes.Reset(); return hr; }
            m_lastPlanes = *planes;
        }
        PerfDetail::Constant( changed ? sizeof( *planes ) : 0 );
        if ( changed || !continuePass ) ApiTrace::Bind( ApiTrace::VCb, m_planes.Get(), 3 );
        if ( changed || !continuePass ) context->VSSetConstantBuffers( 3, 1, m_planes.GetAddressOf() );
    }
    if ( m_ranges )
    {
        constexpr UINT bank = SourceRenderContext::MaxConstantRegisters;
        const UINT vs = m_pages[4].offset / 16, ps = m_pages[5].offset / 16;
        if ( setVS ) ApiTrace::Bind( ApiTrace::VCb, m_vsConstants.Get(), ApiTrace::Mix( 0, vs ) );
        if ( setVS ) m_ranges->VSSetConstantBuffers1( 0, 1, m_vsConstants.GetAddressOf(), &vs, &bank );
        if ( setPS ) ApiTrace::Bind( ApiTrace::PCb, m_psConstants.Get(), ApiTrace::Mix( pixelCount, ps ) );
        if ( setPS ) m_ranges->PSSetConstantBuffers1( 0, 1, m_psConstants.GetAddressOf(), &ps, &pixelCount );
    }
    else
    {
        if ( setVS ) ApiTrace::Bind( ApiTrace::VCb, m_vsConstants.Get(), 0 );
        if ( setVS ) context->VSSetConstantBuffers( 0, 1, m_vsConstants.GetAddressOf() );
        if ( setPS ) ApiTrace::Bind( ApiTrace::PCb, m_psConstants.Get(), 0 );
        if ( setPS ) context->PSSetConstantBuffers( 0, 1, m_psConstants.GetAddressOf() );
    }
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
    m_validated = {};
    m_resident.clear();
    m_recent.clear();
    m_residentBytes = 0;
    for ( auto &buffer : m_dynamic ) buffer.Reset();
    m_planes.Reset();
    m_vsConstants.Reset();
    m_psConstants.Reset();
    m_color.Reset();
    m_flex.Reset();
    m_indices.Reset();
    m_vertices.Reset();
    for ( auto &page : m_pages ) page = {};
    for ( auto &pool : m_banks ) pool = {};
    m_ranges.Reset();
    m_immediate.Reset();
    m_device.Reset();
}
}
