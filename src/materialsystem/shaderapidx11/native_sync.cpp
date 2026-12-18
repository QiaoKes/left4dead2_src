#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_sync.h"
#include "native_resource_trace.h"
#include "tier0/threadtools.h"
#include "tier0/dbg.h"

namespace DX11
{
HRESULT FrameSync::Allocate( ID3D11DeviceContext *context )
{
    if ( !context || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE ) return E_INVALIDARG;
    if ( m_context ) return E_UNEXPECTED;
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    context->GetDevice( &device );
    Slot slots[2];
    const D3D11_QUERY_DESC query{ D3D11_QUERY_EVENT, 0 };
    for ( auto &slot : slots )
    {
        const HRESULT hr = device->CreateQuery( &query, &slot.event );
        if ( FAILED( hr ) ) return hr;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> destination, staging;
    HRESULT hr = device->CreateTexture2D( &desc, nullptr, &destination );
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
    const UINT zero = 0;
    const D3D11_SUBRESOURCE_DATA data{ &zero, sizeof( zero ), 0 };
    if ( SUCCEEDED( hr ) ) hr = device->CreateTexture2D( &desc, &data, &staging );
    if ( FAILED( hr ) )
    {
        const HRESULT reason = device->GetDeviceRemovedReason();
        if ( FAILED( reason ) ) return reason;
        destination.Reset();
        Warning( "DX11: optional frame sync texture unavailable (0x%08lX).\n", static_cast<unsigned long>( hr ) );
    }
    ResourceTrace::Lifetime::Attach( staging.Get(), 4, false, "sync_staging" );
    ResourceTrace::Lifetime::Attach( destination.Get(), 4, false, "sync" );
    m_context = context;
    m_destination.Swap( destination );
    m_staging.Swap( staging );
    for ( unsigned i = 0; i < 2; ++i )
    {
        m_slots[i].event.Swap( slots[i].event );
        context->End( m_slots[i].event.Get() );
        m_slots[i].pending = true;
    }
    return S_OK;
}

HRESULT FrameSync::Wait( Slot &slot, unsigned milliseconds )
{
    if ( !slot.pending ) return S_OK;
    slot.pending = false;
    const double start = Plat_FloatTime();
    for ( ;; )
    {
        BOOL done = FALSE;
        const HRESULT hr = m_context->GetData( slot.event.Get(), &done, sizeof( done ), 0 );
        if ( FAILED( hr ) || ( hr == S_OK && done ) ) return hr;
        if ( ( Plat_FloatTime() - start ) * 1000.0 > milliseconds ) return S_FALSE;
        ThreadSleep( 1 );
    }
}

HRESULT FrameSync::Advance( bool texture )
{
    if ( !m_context ) return E_UNEXPECTED;
    if ( texture )
    {
        if ( !m_staging ) return S_OK; // Frozen force_texture returns immediately without a texture.
        // Map waits for the previous GPU read of this same texel. No OM or shader state changes.
        D3D11_MAPPED_SUBRESOURCE mapped{};
        HRESULT hr = m_context->Map( m_staging.Get(), 0, D3D11_MAP_READ_WRITE, 0, &mapped );
        if ( FAILED( hr ) ) return hr;
        ++*static_cast<UINT *>( mapped.pData );
        m_context->Unmap( m_staging.Get(), 0 );
        m_context->CopyResource( m_destination.Get(), m_staging.Get() );
        return S_OK;
    }
    // 491f7e1 shaderapidx8.cpp:4472, two slots with zero extra frames of latency.
    const unsigned previous = m_current;
    m_current ^= 1;
    const HRESULT prior = Wait( m_slots[previous], 200 );
    if ( FAILED( prior ) ) return prior;
    auto &slot = m_slots[m_current];
    const HRESULT current = Wait( slot, 200 );
    if ( FAILED( current ) ) return current;
    m_context->End( slot.event.Get() );
    slot.pending = true;
    return prior == S_FALSE ? S_FALSE : current;
}

HRESULT FrameSync::Release()
{
    m_staging.Reset();
    m_destination.Reset();
    HRESULT result = S_OK;
    for ( auto &slot : m_slots )
    {
        const HRESULT hr = Wait( slot, 2000 );
        if ( !FAILED( result ) && hr != S_OK ) result = hr;
        slot.event.Reset();
    }
    m_context.Reset();
    m_current = 0;
    return result;
}
}
