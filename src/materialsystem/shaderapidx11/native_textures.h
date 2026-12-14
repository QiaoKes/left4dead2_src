#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstddef>
#include <span>
#include <unordered_map>
#include "bitmap/imageformat.h"

namespace DX11
{
// A resource, not a sampler. Shadow selects the linear/sRGB view per binding.
struct TextureDesc
{
    UINT width = 0, height = 0, levels = 1; // zero levels requests the full chain
    ImageFormat format = IMAGE_FORMAT_UNKNOWN;
    bool cube = false;
    bool renderTarget = false;
    bool depthStencil = false;
    bool sampleable = true;
};

struct TextureUpload
{
    UINT level = 0, face = 0;
    UINT x = 0, y = 0, width = 0, height = 0;
    ImageFormat format = IMAGE_FORMAT_UNKNOWN;
    std::span<const std::byte> bytes;
    UINT pitch = 0; // zero means tightly packed, including compressed blocks
};

enum class TextureStage { Vertex, Pixel };

struct ColorTarget
{
    int handle = -2; // ShaderRenderTarget_t: -2 none, -1 default, >0 texture
    bool srgb = false;
};

// All operations are serialized by the immediate-context owner. ClearState must
// precede Reset on device teardown. No context or swap-chain view is retained.
class TextureStore
{
public:
    TextureStore() = default;
    TextureStore( const TextureStore & ) = delete;
    TextureStore &operator=( const TextureStore & ) = delete;

    HRESULT Create( ID3D11Device *device, const TextureDesc &desc, int &handle );
    const TextureDesc *Describe( int handle ) const;
    HRESULT Upload( ID3D11DeviceContext *context, int handle, const TextureUpload &data );
    HRESULT Bind( ID3D11DeviceContext *context, TextureStage stage, UINT slot, int handle, bool srgb );
    // Only slot zero changes depth. Default views are borrowed for this call.
    HRESULT SetTarget( ID3D11DeviceContext *context, UINT slot, ColorTarget color, int depthHandle,
                       ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                       ID3D11DepthStencilView *defaultDepth );
    void ForgetTargets(); // after an external OM unbind, including ResizeBuffers
    // Complete OM binding with a matching linear/sRGB default view.
    HRESULT SetTargets( ID3D11DeviceContext *context, std::span<const ColorTarget> colors,
                        int depthHandle, ID3D11RenderTargetView *backBuffer = nullptr,
                        ID3D11DepthStencilView *defaultDepth = nullptr );
    HRESULT Destroy( ID3D11DeviceContext *context, int handle );
    void Reset();

private:
    struct Entry
    {
        TextureDesc desc;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> samples[2];
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> colors[2];
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    };
    const Entry *Find( int handle ) const;
    bool Owns( ID3D11DeviceContext *context ) const;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    std::unordered_map<int, Entry> m_entries;
    std::array<ColorTarget, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> m_colors{};
    int m_depth = -2;
    unsigned m_next = 1; // never alias a stale handle, including across Reset
};
}
