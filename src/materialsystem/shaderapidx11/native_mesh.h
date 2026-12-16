#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <list>
#include <unordered_map>
#include <d3d11_1.h>
#include <wrl/client.h>
#include "materialsystem/imaterialsystem.h"
#include "native_render_context.h"
#include "native_matrix.h"

namespace DX11
{
// Accommodate 65535 vertices at strides up to 128 bytes. Preserve
// 16-bit batch counts and offsets used by Source callers.
constexpr int DynamicVertexBytes = 8 * 1024 * 1024;
constexpr int DynamicIndexCount = 65535;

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

// Only a successful index-value scan can be reused. Addresses identify
// slices within a revision and are never dereferenced by the cache.
class IndexValidationCache
{
    friend class DynamicMeshBuffers;
    struct Slice
    {
        uint64_t revision;
        uintptr_t address;
        uint32_t width, count, minVertex, vertexCount;
        bool operator==( const Slice & ) const = default;
    };
    std::array<Slice, 1024> m_slices{};
    uint64_t m_hits = 0;
public:
    uint64_t Hits() const { return m_hits; }
};

class DynamicMeshBuffers final
{
public:
    static HRESULT Validate( const SourceMeshDraw &draw, const MeshUpload &upload, IndexValidationCache *cache = nullptr );
    // Caller has selected the pass, shaders and matching stream layout.
    HRESULT Submit( ID3D11DeviceContext *context, const SourceMeshDraw &draw, const MeshUpload &upload );
    HRESULT BindConstants( ID3D11DeviceContext *context, SourceRenderContext &state, const MatrixClipPlanes *planes = nullptr,
                           bool continuePass = false );
    void ReleaseBindings( ID3D11DeviceContext *context );
    void Reset();

private:
    friend class NativeDeviceBase;
    IndexValidationCache m_validated;
    HRESULT SubmitValidated( ID3D11DeviceContext *context, const SourceMeshDraw &draw, const MeshUpload &upload );
    bool SelectContext( ID3D11DeviceContext *context );
    struct StreamKey
    {
        uint64_t revision = 0;
        uintptr_t address = 0;
        size_t size = 0;
        UINT bind = 0;
        bool operator==( const StreamKey & ) const = default;
    };
    struct StreamHash
    {
        size_t operator()( const StreamKey &key ) const noexcept
        {
            return key.revision * 0x9e3779b97f4a7c15ull ^ key.address ^ ( key.size << 8 ) ^ key.bind;
        }
    };
    struct Resident
    {
        StreamKey key;
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    };
    std::list<Resident> m_recent;
    std::unordered_map<StreamKey, std::list<Resident>::iterator, StreamHash> m_resident;
    MatrixClipPlanes m_lastPlanes{};
    size_t m_residentBytes = 0;
    struct Page
    {
        UINT end = 0, offset = 0;
        UINT size = 0, capacity = 0;
    };
    static HRESULT Upload( ID3D11Device *device, ID3D11DeviceContext *context, UINT bind,
                           std::span<const std::byte> data, Microsoft::WRL::ComPtr<ID3D11Buffer> &buffer,
                           Page *page = nullptr );
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_immediate;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> m_ranges;
    Page m_pages[6]{};
    // Rotate the active 64 KiB bank through 127 lazily allocated spares.
    // DISCARD still protects in-flight draws even if the GPU falls behind.
    struct BankPool
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> spare[127];
        UINT next = 0;
    };
    BankPool m_banks[2];
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_dynamic[4];
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertices, m_indices, m_color, m_flex, m_vsConstants, m_psConstants, m_planes;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
};
}
