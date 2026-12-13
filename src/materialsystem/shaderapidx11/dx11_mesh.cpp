#include "dx11_mesh.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <bit>
#include <cstring>
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
struct Stream
{
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    UINT capacity = 0;
    UINT cursor = 0;

    bool Append( ID3D11Device *device, ID3D11DeviceContext *context, UINT bind,
                 const void *data, UINT bytes, UINT &offset )
    {
        if ( bytes > capacity )
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = bytes <= 65536 ? 65536u : std::bit_ceil( bytes );
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = bind;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            Microsoft::WRL::ComPtr<ID3D11Buffer> replacement;
            HRESULT hr = device->CreateBuffer( &desc, nullptr, &replacement );
            if ( FAILED( hr ) )
            {
                Warning( "DX11: CreateBuffer(bind=%u, bytes=%u) failed (0x%08lX)\n",
                         bind, desc.ByteWidth, static_cast<unsigned long>( hr ) );
                return false;
            }
            buffer.Swap( replacement );
            capacity = desc.ByteWidth;
            cursor = 0;
        }

        // Never overwrite an in-flight draw. Discard on wrap, otherwise use
        // untouched space. Pad 16-bit index batches for subsequent 32-bit draws.
        offset = bytes <= capacity - cursor ? cursor : 0;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr = context->Map( buffer.Get(), 0, offset ? D3D11_MAP_WRITE_NO_OVERWRITE
                                                          : D3D11_MAP_WRITE_DISCARD, 0, &mapped );
        if ( FAILED( hr ) )
        {
            Warning( "DX11: Map(mesh bind=%u) failed (0x%08lX)\n", bind, static_cast<unsigned long>( hr ) );
            return false;
        }
        std::memcpy( static_cast<unsigned char *>( mapped.pData ) + offset, data, bytes );
        context->Unmap( buffer.Get(), 0 );
        cursor = ( offset + bytes + 3u ) & ~3u;
        return true;
    }
};

Stream vertexStream, indexStream;
const MeshScope *active = nullptr;
unsigned long long cacheHits, uploadedBytes, rigidBatches, rigidInstances;
struct Submissions
{
    unsigned long long indexed, fullscreen, dynamicBytes, textureBytes;
    unsigned long long staticStart, hitStart, batchStart, instanceStart;
    unsigned frames;
};
Submissions stats{};

bool BindStream( ID3D11Device *device, ID3D11DeviceContext *context, UINT bind, Stream &ring,
                 StaticStream *cache, const void *data, UINT bytes, ID3D11Buffer *&buffer, UINT &offset )
{
    const auto delta = reinterpret_cast<uintptr_t>( data ) - reinterpret_cast<uintptr_t>( cache ? cache->base : nullptr );
    if ( cache && bytes <= cache->size && delta <= cache->size - bytes )
    {
        if ( cache->buffer && cache->owner != device )
        {
            cache->buffer->Release();
            cache->buffer = nullptr;
        }
        if ( !cache->buffer )
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = cache->size;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = bind;
            D3D11_SUBRESOURCE_DATA initial{ cache->base };
            const HRESULT hr = device->CreateBuffer( &desc, &initial, &cache->buffer );
            if ( FAILED( hr ) )
            {
                Warning( "DX11: static buffer allocation failed (0x%08lX)\n", hr );
                return false;
            }
            cache->owner = device;
            uploadedBytes += cache->size;
        }
        else
            ++cacheHits;
        buffer = cache->buffer;
        offset = static_cast<UINT>( delta );
        return true;
    }
    if ( !ring.Append( device, context, bind, data, bytes, offset ) )
        return false;
    buffer = ring.buffer.Get();
    stats.dynamicBytes += bytes;
    return true;
}
}

void StaticStream::Reset()
{
    if ( buffer )
        buffer->Release();
    buffer = nullptr;
    owner = nullptr;
    base = nullptr;
    size = 0;
}

MeshScope::MeshScope( StaticStream *v, StaticStream *i ) : vertices( v ), indices( i ), previous( active )
{
    active = this;
}

MeshScope::~MeshScope() { active = previous; }

bool DrawTriangles( ID3D11Device *device, ID3D11DeviceContext *context,
                    const void *vertices, unsigned vertexCount, unsigned stride,
                    const void *indices, unsigned indexCount, IndexFormat format, unsigned instances )
{
    constexpr UINT maxBytes = D3D11_REQ_RESOURCE_SIZE_IN_MEGABYTES_EXPRESSION_C_TERM * 1024u * 1024u;
    const UINT indexSize = format == IndexFormat::UInt16 ? 2 : 4;
    if ( !device || !context || !vertices || !indices || !vertexCount || !indexCount ||
         indexCount % 3 || !stride || stride > D3D11_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES ||
         vertexCount > maxBytes / stride || indexCount > maxBytes / indexSize )
        return false;

    UINT vertexOffset, indexOffset;
    ID3D11Buffer *vb, *ib;
    if ( !BindStream( device, context, D3D11_BIND_VERTEX_BUFFER, vertexStream, active ? active->vertices : nullptr,
                      vertices, vertexCount * stride, vb, vertexOffset ) ||
         !BindStream( device, context, D3D11_BIND_INDEX_BUFFER, indexStream, active ? active->indices : nullptr,
                      indices, indexCount * indexSize, ib, indexOffset ) )
        return false;

    context->IASetVertexBuffers( 0, 1, &vb, &stride, &vertexOffset );
    context->IASetIndexBuffer( ib, indexSize == 2 ? DXGI_FORMAT_R16_UINT
                                                                      : DXGI_FORMAT_R32_UINT, indexOffset );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    ++stats.indexed;
    if ( instances > 1 )
    {
        ++rigidBatches;
        rigidInstances += instances;
        context->DrawIndexedInstanced( indexCount, instances, 0, 0, 0 );
        static bool reported = false;
        if ( !reported ) Msg( "DX11: first rigid batch %u instances, %u indices\n", instances, indexCount );
        reported = true;
    }
    else
        context->DrawIndexed( indexCount, 0, 0 );
    return true;
}

bool DrawIndexed( ID3D11Device *device, ID3D11DeviceContext *context,
                  const Vertex *vertices, unsigned vertexCount,
                  const unsigned short *indices, unsigned indexCount )
{
    return DrawTriangles( device, context, vertices, vertexCount, sizeof( Vertex ),
                          indices, indexCount, IndexFormat::UInt16 );
}

void CountFullscreenDraw() { ++stats.fullscreen; }
void CountTextureUpload( unsigned long long bytes ) { stats.textureBytes += bytes; }

void ReportSubmissions()
{
    if ( ++stats.frames < 300 ) return;
    Msg( "PERF_SUBMIT frames=300 draws=%llu fullscreen=%llu instanced=%llu instances=%llu static_bytes=%llu dynamic_bytes=%llu texture_bytes=%llu cache_hits=%llu\n",
         stats.indexed + stats.fullscreen, stats.fullscreen, rigidBatches - stats.batchStart, rigidInstances - stats.instanceStart,
         uploadedBytes - stats.staticStart, stats.dynamicBytes, stats.textureBytes, cacheHits - stats.hitStart );
    stats = { 0, 0, 0, 0, uploadedBytes, cacheHits, rigidBatches, rigidInstances, 0 };
}

void ReleaseMeshes()
{
    if ( uploadedBytes )
        Msg( "DX11: static uploads %llu bytes, stream cache hits %llu\n", uploadedBytes, cacheHits );
    if ( rigidBatches )
        Msg( "DX11: rigid instances %llu in %llu draws\n", rigidInstances, rigidBatches );
    rigidBatches = rigidInstances = 0;
    uploadedBytes = cacheHits = 0;
    stats = {};
    vertexStream = {};
    indexStream = {};
}
}
