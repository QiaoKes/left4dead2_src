#pragma once
#include <d3d11.h>
#include <wrl/client.h>

namespace DX11
{
// One immediate context per allocation. Present and GPU telemetry do not advance the ring.
class FrameSync final
{
public:
    FrameSync() = default;
    FrameSync( const FrameSync & ) = delete;
    FrameSync &operator=( const FrameSync & ) = delete;
    bool HasTexture() const { return m_staging.Get() != nullptr; }
    bool Allocated() const { return m_context.Get() != nullptr; }
    HRESULT Allocate( ID3D11DeviceContext *context );
    HRESULT Advance( bool texture );
    HRESULT Release();
private:
    struct Slot
    {
        Microsoft::WRL::ComPtr<ID3D11Query> event;
        bool pending = false;
    };
    HRESULT Wait( Slot &slot, unsigned milliseconds );
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_staging, m_destination;
    Slot m_slots[2];
    unsigned m_current = 0;
};
}
