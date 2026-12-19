#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <memory>
#include <unordered_map>
#include "bitmap/imageformat.h"
#include "native_blit.h"

class CPixelWriter;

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
    bool sampleable = true; // NV_NULL is always a write-discard color target, never an SRV.
    UINT depth = 1; // depth > 1 selects a volume, including its one-slice tail mips.
    UINT copies = 1;
};

// The PC query and allocation paths use different filter flags. Preserve the
// original lookup dimensions even though FL11 shares VS/PS sampling support.
struct TextureIdentity
{
    std::string name, group;
    int flags = 0, frames = 1, frame = 0;
};

struct TextureUsage
{
    bool vertex = false;
    bool renderTarget = false;
    bool filter = true;
};

class TextureFormats
{
public:
    HRESULT Probe( ID3D11Device *device );
    ImageFormat Nearest( ImageFormat requested, TextureUsage usage = {} ) const;
    bool SupportsCompression() const;
private:
    friend class TextureStore;
    ImageFormat Resolve( ImageFormat requested, TextureUsage usage, const TextureDesc *allocation ) const;
    struct Capabilities { UINT linear = 0, views = 0; };
    std::array<Capabilities, NUM_IMAGE_FORMATS> m_support{};
    bool m_ready = false;
};

struct TextureUpload
{
    UINT level = 0, face = 0;
    UINT x = 0, y = 0, width = 0, height = 0;
    ImageFormat format = IMAGE_FORMAT_UNKNOWN;
    std::span<const std::byte> bytes;
    UINT pitch = 0; // zero means tightly packed, including compressed blocks
    UINT z = 0, depth = 1, slicePitch = 0;
};

bool MakeTextureUpload( TextureUpload &upload, int level, int face, int x, int y, int z,
                        int width, int height, ImageFormat format, int stride, const void *data );

struct BufferClear
{
    CopyRect viewport{};
    const CopyRect *scissor = nullptr; // null when the committed scissor test is disabled
    std::array<unsigned char, 4> rgba{ 0, 0, 0, 255 };
    bool color = false, depth = false, stencil = false;
    bool reverseDepth = false, linearFramebuffer = false;
};

enum class TextureStage { Vertex, Pixel };

struct ColorTarget
{
    int handle = -2; // ShaderRenderTarget_t: -2 none, -1 default, >0 texture
    bool srgb = false;
};

// CommitRenderTargetAndViewport issues separate SetRenderTargetEx calls.
// Keep the requested bindings together until the next operation observes them.
struct TargetBindings
{
    std::array<ColorTarget, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> colors{};
    int depth = -2;
    HRESULT Set( UINT slot, ColorTarget color, int depthHandle );
};

// All operations are serialized by the immediate-context owner. ClearState must
// precede Reset on device teardown. No context or swap-chain view is retained.
class TextureStore
{
public:
    TextureStore() = default;
    TextureStore( const TextureStore & ) = delete;
    TextureStore &operator=( const TextureStore & ) = delete;

    HRESULT InitializeFormats( ID3D11Device *device );
    const TextureFormats &Formats() const { return m_formats; }
    HRESULT CreateFromSource( ID3D11Device *device, const TextureDesc &requested, int &handle,
                              bool vertexTexture = false, bool unfilterableOK = false, const char *traceName = nullptr );
    HRESULT CreateFrames( ID3D11Device *device, std::span<int> handles, int width, int height, int depth,
                          ImageFormat format, int levels, int copies, int flags, const char *name, const char *group );
    HRESULT CreatePairedDepth( ID3D11Device *device, int &handle, ImageFormat color, int width, int height,
                               const char *name, bool sampleable );
    const TextureIdentity *Identity( int handle ) const;
    uint64_t TraceId( int handle ) const;
    ImageFormat RequestedFormat( int handle ) const;
    // Allocate an already resolved physical format. Tests also exercise native RGBA storage directly.
    HRESULT Create( ID3D11Device *device, const TextureDesc &desc, int &handle, const char *traceName = nullptr );
    const TextureDesc *Describe( int handle ) const;
    HRESULT Modify( int handle );
    int ModifiedHandle() const { return m_modified; }
    HRESULT LockSystem( int handle, void *&pixels );
    HRESULT UnlockSystem( int handle );
    HRESULT UpdateSurface( ID3D11DeviceContext *context, int dst, int src, int left, int top, int right, int bottom );
    HRESULT UploadModified( ID3D11DeviceContext *context, TextureUpload data );
    HRESULT LockModified( ID3D11DeviceContext *context, UINT level, UINT face,
                          UINT x, UINT y, UINT width, UINT height, CPixelWriter &writer );
    HRESULT Upload( ID3D11DeviceContext *context, int handle, const TextureUpload &data );
    // The writer points at the lock rectangle until Unlock or Reset.
    HRESULT Lock( ID3D11DeviceContext *context, int handle, UINT level, UINT face,
                  UINT x, UINT y, UINT width, UINT height, CPixelWriter &writer );
    HRESULT Unlock( ID3D11DeviceContext *context );
    HRESULT BindRange( ID3D11DeviceContext *context, TextureStage stage, UINT first, std::span<const int> handles, UINT srgbMask );
    HRESULT Bind( ID3D11DeviceContext *context, TextureStage stage, UINT slot, int handle, bool srgb );
    // Only slot zero changes depth. Default views are borrowed for this call.
    HRESULT SetTarget( ID3D11DeviceContext *context, UINT slot, ColorTarget color, int depthHandle,
                       ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                       ID3D11DepthStencilView *defaultDepth );
    TargetBindings CurrentTargets( ID3D11DeviceContext *context ) const;
    HRESULT ApplySrgbWrite( ID3D11DeviceContext *context, bool enabled,
                            ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                            ID3D11DepthStencilView *defaultDepth );
    HRESULT CommitTargets( ID3D11DeviceContext *context, const TargetBindings &requested,
                           ID3D11RenderTargetView *linear, ID3D11RenderTargetView *srgb,
                           ID3D11DepthStencilView *defaultDepth );
    HRESULT UnbindTargets( ID3D11DeviceContext *context ); // commit pending color writes before ResizeBuffers
    // Complete OM binding with a matching linear/sRGB default view. NV_NULL
    // contributes its logical dimensions without occupying a physical RTV.
    HRESULT SetTargets( ID3D11DeviceContext *context, std::span<const ColorTarget> colors,
                        int depthHandle, ID3D11RenderTargetView *backBuffer = nullptr,
                        ID3D11DepthStencilView *defaultDepth = nullptr );
    HRESULT ClearBuffers( ID3D11DeviceContext *context, const BufferClear &clear );
    HRESULT ClearStencilRectangle( ID3D11DeviceContext *context, const BufferClear &state,
                                   const CopyRect &rectangle, UINT8 value );
    // Rect is the committed viewport or its intersection with the stencil rectangle.
    HRESULT ClearDepthStencil( ID3D11DeviceContext *context, const CopyRect &rect, UINT flags,
                               bool reverseDepth, UINT8 stencil = 0 );
    HRESULT ReadPixels( ID3D11DeviceContext *context, const CopyRect &source, int width, int height,
                        unsigned char *data, ImageFormat format, int stride );
    HRESULT CopyTargetToTexture( ID3D11DeviceContext *context, UINT slot, int handle,
                                 const CopyRect *src = nullptr, const CopyRect *dst = nullptr );
    HRESULT CopyTextureToTarget( ID3D11DeviceContext *context, UINT slot, int handle,
                                 const CopyRect *src = nullptr, const CopyRect *dst = nullptr );
    HRESULT Destroy( ID3D11DeviceContext *context, int handle );
    bool Empty() const { return m_entries.empty(); }
    // Only detached scratch surfaces can be reclaimed without losing content.
    void TrimIdleSurfaces()
    {
        m_spare = {};
        m_blitter.ReleaseScratch();
    }
    void Reset();

private:
    HRESULT CopyTarget( ID3D11DeviceContext *context, UINT slot, int handle, const CopyRect *src,
                        const CopyRect *dst, bool toTexture );
    TextureBlitter m_blitter;
    TextureFormats m_formats;
    struct Storage
    {
        Microsoft::WRL::ComPtr<ID3D11Resource> texture; // empty only for NV_NULL
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> samples[2];
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> colors[2];
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    };
    friend class NativeDebug;
    struct Entry : Storage
    {
        uint64_t lastBound = UINT64_MAX;
        int binds = 0, peak = 0;
        TextureDesc desc;
        TextureIdentity identity;
        ImageFormat requested = IMAGE_FORMAT_UNKNOWN;
        std::unique_ptr<Storage[]> spare;
        std::unique_ptr<std::byte[]> systemPixels;
        bool systemLocked = false;
        UINT nextSpare = 0;
        bool switchNeeded = false;
        void BeginWrite( ID3D11DeviceContext *context );
    };
    static HRESULT Allocate( ID3D11Device *device, const TextureDesc &desc, Storage &storage, const char *traceName );
    Entry *Find( int handle );
    const Entry *Find( int handle ) const;
    HRESULT Publish( ID3D11Device *device, Entry &&entry, int &handle );
    bool Owns( ID3D11DeviceContext *context ) const;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    std::unordered_map<int, Entry> m_entries;
    struct LockedRect
    {
        int handle = 0;
        UINT level = 0, face = 0, x = 0, y = 0, width = 0, height = 0, pitch = 0;
        std::unique_ptr<std::byte[]> pixels;
    } m_lock;
    // D3D11 requires equal physical dimensions. Keep the shared DSV itself
    // and expand only the active color mip, never the sampled texture.
    struct ExpandedColor
    {
        int handle = 0;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
    };
    std::array<ExpandedColor, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> m_expanded;
    // Only keep one detached shared-depth surface per slot, never a logical handle.
    decltype( m_expanded ) m_spare;
    void StoreColor( ID3D11DeviceContext *context, ExpandedColor &color );
    bool IsOutput( ID3D11DeviceContext *context, int handle, ID3D11Resource *resource );
    TargetBindings m_bound;
    int m_modified = 0;
    unsigned m_next = 1; // never alias a stale handle, including across Reset
};
}
