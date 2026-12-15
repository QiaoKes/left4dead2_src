#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <d3d11.h>
#include <wrl/client.h>
#include "materialsystem/imaterialsystem.h"
#include "native_render_context.h"

namespace DX11
{
// Public batching limits are independent of the size of an upload.
constexpr int VertexCapacity( int bytes, int stride )
{
    if ( stride <= 0 || bytes <= 0 ) return 0;
    return bytes / stride > 65535 ? 65535 : bytes / stride;
}

constexpr int UntilFlush( int capacity, int written )
{
    return written >= capacity ? capacity : capacity - written;
}

// Full initialized ranges, not allocation capacities. Keep original offsets
// into these spans. minVertex is DX9 MinVertexIndex, not BaseVertexIndex.
struct MeshUpload
{
    std::span<const std::byte> vertices;
    std::span<const uint16_t> indices;
    uint32_t stride;
    uint32_t minVertex = 0;
};

class DynamicMeshBuffers final
{
public:
    static HRESULT Validate( const SourceMeshDraw &draw, const MeshUpload &upload );
    // Caller has selected the pass, shaders and matching single-stream layout.
    HRESULT Submit( ID3D11DeviceContext *context, const SourceMeshDraw &draw, const MeshUpload &upload );
    HRESULT BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state );
    void ReleaseBindings( ID3D11DeviceContext *context );
    void Reset();

private:
    void SelectDevice( ID3D11Device *device );
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertices, m_indices, m_vsConstants, m_psConstants;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
};
}
