#pragma once

#include <d3d11.h>
#include <atomic>
#include <cstdint>
#include <new>
#include "tier0/dbg.h"
#include "tier0/perf_events.h"

namespace DX11::ResourceTrace
{
// Payload estimates exclude driver padding, swap-chain buffers and system staging.
// DXGI usage includes other allocations and is sampled independently.
struct Interval
{
    unsigned created = 0, released = 0, dropped = 0, uploads = 0;
    uint64_t createdBytes = 0, releasedBytes = 0, largest = 0, uploadBytes = 0;
    char name[128] = "-";
};
struct Snapshot
{
    unsigned textures = 0, buffers = 0;
    uint64_t textureBytes = 0, bufferBytes = 0, peak = 0;
    long long usage = -1, budget = -1;
    Interval delta;
};
inline std::atomic<bool> enabled{ false };
inline SRWLOCK lock = SRWLOCK_INIT;
inline Snapshot totals;
inline std::atomic<unsigned> frame{ 1 };
inline std::atomic<uint64_t> serial{ 1 };

inline void Event( unsigned f, uint64_t id, const char *op, bool buffer, uint64_t size,
                   const char *name, unsigned count = 1 )
{
    PerfTrace::Emit( "PERF_RESOURCE frame=%u id=%llu op=%s kind=%s bytes=%llu name=%s count=%u\n",
                     f, id, op, buffer ? "buffer" : "texture", size, name, count );
}

inline bool Enabled() { return enabled.load( std::memory_order_relaxed ); }

inline void Budget( bool valid, uint64_t usage, uint64_t budget )
{
    if ( !Enabled() ) return;
    AcquireSRWLockExclusive( &lock );
    totals.usage = valid ? static_cast<long long>( usage ) : -1;
    totals.budget = valid ? static_cast<long long>( budget ) : -1;
    ReleaseSRWLockExclusive( &lock );
}

inline void Enable( bool on )
{
    enabled.store( on, std::memory_order_relaxed );
    if ( on ) Budget( false, 0, 0 );
}

inline Snapshot Drain()
{
    AcquireSRWLockExclusive( &lock );
    const auto result = totals;
    totals.delta = {};
    ReleaseSRWLockExclusive( &lock );
    return result;
}

inline void TextureUpload( uint64_t bytes )
{
    AcquireSRWLockExclusive( &lock );
    ++totals.delta.uploads;
    totals.delta.uploadBytes += bytes;
    ReleaseSRWLockExclusive( &lock );
}

// The resource owns this marker. The marker never owns a device, view or
// resource. D3D may release private data on a different thread, long after
// the engine handle disappeared. Never call D3D or log while holding lock.
class Lifetime final : public IUnknown
{
    std::atomic<ULONG> refs{ 1 };
    uint64_t bytes = 0;
    bool buffer = false;
    uint64_t number = 0;
    char label[256]{};
    static constexpr GUID id{ 0x52f805fb, 0xf468, 0x46a6, { 0xbf, 0xaf, 0x82, 0x65, 0x9a, 0x33, 0xb3, 0xf0 } };
    static Lifetime *Lookup( ID3D11Resource *resource )
    {
        Lifetime *tag = nullptr;
        UINT len = sizeof tag;
        return resource && SUCCEEDED( resource->GetPrivateData( id, &len, &tag ) ) ? tag : nullptr;
    }

public:
    HRESULT STDMETHODCALLTYPE QueryInterface( REFIID iid, void **out ) override
    {
        if ( !out ) return E_POINTER;
        *out = nullptr;
        if ( iid != __uuidof( IUnknown ) ) return E_NOINTERFACE;
        *out = static_cast<IUnknown *>( this );
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG count = --refs;
        if ( count ) return count;
        if ( bytes )
        {
            AcquireSRWLockExclusive( &lock );
            --( buffer ? totals.buffers : totals.textures );
            ( buffer ? totals.bufferBytes : totals.textureBytes ) -= bytes;
            ++totals.delta.released;
            totals.delta.releasedBytes += bytes;
            ReleaseSRWLockExclusive( &lock );
            Event( frame.load(), number, "release", buffer, bytes, label );
        }
        delete this;
        return 0;
    }

    static uint64_t Number( ID3D11Resource *resource )
    {
        auto *tag = Lookup( resource );
        if ( !tag ) return 0;
        const auto result = tag->number;
        tag->Release();
        return result;
    }

    static void Upload( ID3D11Resource *resource, uint64_t size )
    {
        if ( !Enabled() ) return;
        if ( auto *tag = Lookup( resource ) )
        {
            Event( frame.load(), tag->number, "upload", tag->buffer, size, tag->label );
            tag->Release();
        }
    }

    static void Attach( ID3D11Resource *resource, uint64_t size, bool isBuffer, const char *name )
    {
        if ( !Enabled() || !resource || !size ) return;
        if ( Number( resource ) ) return;
        auto *tag = new ( std::nothrow ) Lifetime;
        const bool attached = tag && SUCCEEDED( resource->SetPrivateDataInterface( id, tag ) );
        AcquireSRWLockExclusive( &lock );
        auto &delta = totals.delta;
        if ( !attached ) ++delta.dropped;
        else
        {
            tag->number = serial.fetch_add( 1, std::memory_order_relaxed );
            if ( !name || !*name ) name = "unnamed";
            for ( size_t i = 0; i + 1 < sizeof tag->label && name[i]; ++i )
                tag->label[i] = static_cast<unsigned char>( name[i] ) <= 32 || name[i] == '=' ? '_' : name[i];
            tag->buffer = isBuffer;
            tag->bytes = size;
            ++( isBuffer ? totals.buffers : totals.textures );
            ( isBuffer ? totals.bufferBytes : totals.textureBytes ) += size;
            const auto total = totals.textureBytes + totals.bufferBytes;
            if ( total > totals.peak ) totals.peak = total;
            ++delta.created;
            delta.createdBytes += size;
            if ( size > delta.largest )
            {
                delta.largest = size;
                memcpy( delta.name, tag->label, sizeof delta.name - 1 );
                delta.name[sizeof delta.name - 1] = 0;
            }
        }
        ReleaseSRWLockExclusive( &lock );
        if ( attached ) Event( frame.load(), tag->number, "create", isBuffer, size, tag->label );
        if ( tag ) tag->Release();
    }
};

inline void Surface( ID3D11Texture2D *resource, const D3D11_TEXTURE2D_DESC &desc, const char *name )
{
    if ( !Enabled() ) return;
    const auto format = desc.Format;
    const unsigned stride = format <= DXGI_FORMAT_R32G32B32A32_SINT ? 16 :
                            format <= DXGI_FORMAT_R32G32B32_SINT ? 12 :
                            format <= DXGI_FORMAT_X32_TYPELESS_G8X24_UINT ? 8 :
                            format == DXGI_FORMAT_A8_UNORM ? 1 :
                            format == DXGI_FORMAT_B5G6R5_UNORM || format == DXGI_FORMAT_B5G5R5A1_UNORM ||
                            ( format >= DXGI_FORMAT_R8G8_TYPELESS && format <= DXGI_FORMAT_R16_SINT ) ? 2 : 4;
    Lifetime::Attach( resource, uint64_t( desc.Width ) * desc.Height * stride * desc.SampleDesc.Count, false, name );
}

inline void Buffer( ID3D11Buffer *resource, const D3D11_BUFFER_DESC &desc )
{
    Lifetime::Attach( resource, desc.ByteWidth, true, desc.BindFlags & D3D11_BIND_CONSTANT_BUFFER ? "constant" :
                      desc.BindFlags & D3D11_BIND_INDEX_BUFFER ? "index" : "vertex" );
}

// The immediate context can upload the same dynamic bank thousands of times
// per Present. Keep a bounded, render-thread-only sum per resource, and evict
// a colliding slot with a complete partial sum.
struct Writes
{
    uint64_t id{}, bytes{};
    unsigned count{};
    void Flush()
    {
        if ( count ) Event( frame.load(), id, "upload", true, bytes, "buffer", count );
        *this = {};
    }
};
inline Writes writes[256];
inline void BufferUpload( ID3D11Buffer *buffer, uint64_t size )
{
    if ( !Enabled() ) return;
    const auto number = Lifetime::Number( buffer );
    if ( !number ) return;
    auto &slot = writes[number % 256];
    if ( slot.id != number ) slot.Flush();
    slot.id = number;
    slot.bytes += size;
    ++slot.count;
}
inline void FlushUploads()
{
    for ( auto &slot : writes ) if ( slot.count ) slot.Flush();
}

inline void Report( unsigned frame, long long qpc )
{
    if ( !Enabled() ) return;
    FlushUploads();
    ResourceTrace::frame.store( frame + 1 );
    const auto s = Drain();
    const auto &d = s.delta;
    PerfTrace::Emit( "PERF_RES frame=%u qpc=%lld texture_n=%u texture_bytes=%llu buffer_n=%u buffer_bytes=%llu "
         "peak_bytes=%llu created_n=%u created_bytes=%llu released_n=%u released_bytes=%llu "
         "vram_bytes=%lld budget_bytes=%lld dropped=%u texture_upload_n=%u texture_upload_bytes=%llu "
         "largest_bytes=%llu largest_name=%s\n",
         frame, qpc, s.textures, s.textureBytes, s.buffers, s.bufferBytes, s.peak,
         d.created, d.createdBytes, d.released, d.releasedBytes, s.usage, s.budget,
         d.dropped, d.uploads, d.uploadBytes, d.largest, d.name );
}
}
