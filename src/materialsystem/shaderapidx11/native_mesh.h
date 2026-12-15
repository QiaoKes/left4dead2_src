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

struct MeshStream
{
    std::span<const std::byte> vertices;
    uint32_t stride = 0;
    VertexFormat_t format = 0;
    uint32_t offset = 0;
    uint64_t revision = 0;
};

// Full initialized ranges, not allocation capacities. Keep original offsets
// into these spans. minVertex is DX9 MinVertexIndex, not BaseVertexIndex.
struct MeshUpload
{
    std::span<const std::byte> vertices;
    std::span<const uint16_t> indices;
    uint32_t stride;
    uint32_t minVertex = 0;
    MeshStream color{}, flex{};
    bool vertexID = false;
    std::span<const uint32_t> indices32{};
    // Nonzero revisions identify immutable data until the next write.
    uint64_t vertexRevision = 0, indexRevision = 0;
};

struct MeshSubmission
{
    SourceMeshDraw draw;
    MeshUpload upload;
    VertexFormat_t format;
    const MeshInstanceData_t *instance;
};

void DiscardDynamicRanges();
struct MatrixClipPlanes;
class DynamicMeshBuffers final
{
public:
    static HRESULT Validate( const SourceMeshDraw &draw, const MeshUpload &upload );
    // Caller has selected the pass, shaders and matching stream layout.
    HRESULT Submit( ID3D11DeviceContext *context, const SourceMeshDraw &draw, const MeshUpload &upload );
    HRESULT BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state, const MatrixClipPlanes *planes = nullptr );
    void ReleaseBindings( ID3D11DeviceContext *context );
    void Reset();

private:
    void SelectDevice( ID3D11Device *device );
    struct StreamKey
    {
        uint64_t revision = 0;
        const std::byte *data = nullptr;
        size_t size = 0;
        bool operator==( const StreamKey & ) const = default;
    };
    // Each slot can reuse its last initialized, unchanged static range.
    // Dynamic ranges always map with DISCARD, even on address reuse.
    StreamKey m_vbKey, m_ibKey, m_colorKey, m_flexKey;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertices, m_indices, m_color, m_flex, m_vsConstants, m_psConstants, m_planes;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
};
}
