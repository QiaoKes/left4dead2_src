#include "dx11_backend.h"
#include "dx11_mesh.h"
#include "dx11_shader.h"
#include "dx11_unlit.h"
#include "dx11_world.h"
#include "dx11_post.h"
#include "dx11_model.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include "tier0/dbg.h"
#include "dx11_texture.h"

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;

struct Snapshot
{
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    bool current = false;
};

struct Renderer
{
    HWND window = nullptr;
    int adapter = -1;
    int width = 0, height = 0;
    bool vsync = false;
    bool firstFrame = true;
    bool resolved = false;
    bool mainTarget = false;
    Snapshot sceneCopy, depthCopy;
    ComPtr<ID3D11SamplerState> copySampler;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11BlendState> alpha, additive, modulate;
    ComPtr<ID3D11DepthStencilState> depthStates[3];
    ComPtr<ID3D11RasterizerState> raster[2];
};
Renderer renderer;

bool Failure( const char *operation, HRESULT hr )
{
    Warning( "DX11: %s failed (HRESULT 0x%08lX)\n", operation, static_cast<unsigned long>( hr ) );
    if ( renderer.device && ( hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET ) )
        Warning( "DX11: device removed reason 0x%08lX\n",
                 static_cast<unsigned long>( renderer.device->GetDeviceRemovedReason() ) );
    return false;
}

bool DrivesMonitor( IDXGIAdapter1 *adapter, HMONITOR monitor )
{
    for ( UINT i = 0; ; ++i )
    {
        ComPtr<IDXGIOutput> output;
        if ( FAILED( adapter->EnumOutputs( i, &output ) ) )
            return false;
        DXGI_OUTPUT_DESC desc{};
        if ( SUCCEEDED( output->GetDesc( &desc ) ) && desc.Monitor == monitor )
            return true;
    }
}

// All adapter indices exposed to the engine use the same hardware-only ordering.
struct Adapters
{
    ComPtr<IDXGIFactory2> factory;
    ComPtr<IDXGIAdapter1> selected;
    int count = 0;
    int index = -1;

    bool Enumerate( int requested, HWND window = nullptr )
    {
        HRESULT hr = CreateDXGIFactory1( IID_PPV_ARGS( &factory ) );
        if ( FAILED( hr ) )
            return Failure( "CreateDXGIFactory1", hr );

        HMONITOR monitor = window ? MonitorFromWindow( window, MONITOR_DEFAULTTONEAREST ) : nullptr;
        for ( UINT i = 0; ; ++i )
        {
            ComPtr<IDXGIAdapter1> adapter;
            hr = factory->EnumAdapters1( i, &adapter );
            if ( hr == DXGI_ERROR_NOT_FOUND )
                return true;
            if ( FAILED( hr ) )
                return Failure( "EnumAdapters1", hr );

            DXGI_ADAPTER_DESC1 desc{};
            hr = adapter->GetDesc1( &desc );
            if ( FAILED( hr ) )
                return Failure( "GetDesc1", hr );
            if ( desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE )
                continue;

            const int current = count++;
            if ( current == requested || ( requested < 0 && monitor && DrivesMonitor( adapter.Get(), monitor ) ) )
            {
                selected = adapter;
                index = current;
                return true;
            }
            // Headless and remote displays may have no matching DXGI output.
            if ( requested < 0 && window && !selected )
            {
                selected = adapter;
                index = current;
            }
        }
    }
};

bool Describe( IDXGIAdapter1 *adapter, AdapterInfo &out )
{
    DXGI_ADAPTER_DESC1 desc{};
    const HRESULT hr = adapter->GetDesc1( &desc );
    if ( FAILED( hr ) )
        return Failure( "GetDesc1", hr );

    out = {};
    WideCharToMultiByte( CP_UTF8, 0, desc.Description, -1, out.name, sizeof( out.name ), nullptr, nullptr );
    out.vendorId = desc.VendorId;
    out.deviceId = desc.DeviceId;
    out.subSysId = desc.SubSysId;
    out.revision = desc.Revision;
    out.videoMemory = desc.DedicatedVideoMemory;
    LARGE_INTEGER version{};
    if ( SUCCEEDED( adapter->CheckInterfaceSupport( __uuidof( IDXGIDevice ), &version ) ) )
        out.driverVersion = version.QuadPart;
    return true;
}

bool CreateViews()
{
    ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT hr = renderer.chain->GetBuffer( 0, IID_PPV_ARGS( &backBuffer ) );
    if ( FAILED( hr ) )
        return Failure( "GetBuffer", hr );
    D3D11_TEXTURE2D_DESC desc{};
    backBuffer->GetDesc( &desc );
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    hr = renderer.device->CreateRenderTargetView( backBuffer.Get(), &view, &renderer.color );
    if ( FAILED( hr ) )
        return Failure( "CreateRenderTargetView", hr );

    desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> depthTexture;
    hr = renderer.device->CreateTexture2D( &desc, nullptr, &depthTexture );
    if ( FAILED( hr ) )
        return Failure( "CreateTexture2D(depth)", hr );
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    hr = renderer.device->CreateDepthStencilView( depthTexture.Get(), &dsv, &renderer.depth );
    if ( FAILED( hr ) )
        return Failure( "CreateDepthStencilView", hr );

    renderer.width = static_cast<int>( desc.Width );
    renderer.height = static_cast<int>( desc.Height );
    SetViewport( 0, 0, Width(), Height(), 0, 1 );
    renderer.resolved = false;
    if ( !CreatePost( Width(), Height() ) )
        return false;
    BindTarget( nullptr, nullptr, true );
    constexpr float initialColor[4] = { 0.025f, 0.18f, 0.28f, 1.0f };
    Clear( true, true, true, initialColor );
    return true;
}
}

int AdapterCount()
{
    Adapters adapters;
    return adapters.Enumerate( -1 ) ? adapters.count : 0;
}

bool GetAdapterInfo( int index, AdapterInfo &out )
{
    Adapters adapters;
    return index >= 0 && adapters.Enumerate( index ) && adapters.selected && Describe( adapters.selected.Get(), out );
}

bool GetDisplayName( int index, wchar_t *name, int count )
{
    if ( !name || count <= 0 )
        return false;
    name[0] = 0;
    Adapters adapters;
    if ( index < 0 || !adapters.Enumerate( index ) || !adapters.selected )
        return false;
    for ( UINT i = 0; ; ++i )
    {
        ComPtr<IDXGIOutput> output;
        if ( FAILED( adapters.selected->EnumOutputs( i, &output ) ) )
            return false;
        DXGI_OUTPUT_DESC desc{};
        if ( SUCCEEDED( output->GetDesc( &desc ) ) && desc.AttachedToDesktop )
        {
            if ( lstrlenW( desc.DeviceName ) >= count )
                return false;
            lstrcpyW( name, desc.DeviceName );
            return true;
        }
    }
}

bool Init( void *hwnd, int adapter, int width, int height, bool vsync )
{
    Shutdown();
    const HWND window = static_cast<HWND>( hwnd );
    if ( !IsWindow( window ) || width < 0 || height < 0 )
        return Failure( "invalid window or dimensions", E_INVALIDARG );

    Adapters adapters;
    if ( !adapters.Enumerate( adapter, window ) )
        return false;
    if ( !adapters.selected )
        return Failure( "hardware adapter selection", DXGI_ERROR_NOT_FOUND );
    AdapterInfo info{};
    if ( !Describe( adapters.selected.Get(), info ) )
        return false;
    Msg( "DX11: adapter %d %s (%04X:%04X), %llu MiB, driver %u.%u.%u.%u\n",
         adapters.index, info.name, info.vendorId, info.deviceId, info.videoMemory >> 20,
         unsigned( info.driverVersion >> 48 ), unsigned( info.driverVersion >> 32 ) & 65535,
         unsigned( info.driverVersion >> 16 ) & 65535, unsigned( info.driverVersion ) & 65535 );

    constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL featureLevel{};
    HRESULT hr = D3D11CreateDevice( adapters.selected.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                    D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE( levels ),
                                    D3D11_SDK_VERSION, &renderer.device, &featureLevel, &renderer.context );
    if ( FAILED( hr ) )
        return Failure( "D3D11CreateDevice (requires FL 11_0)", hr );

    renderer.window = window;
    renderer.adapter = adapters.index;
    renderer.vsync = vsync;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hr = adapters.factory->CreateSwapChainForHwnd( renderer.device.Get(), window, &desc, nullptr, nullptr, &renderer.chain );
    if ( FAILED( hr ) )
    {
        Shutdown();
        return Failure( "CreateSwapChainForHwnd", hr );
    }
    // Source owns window mode changes, including Alt+Enter.
    hr = adapters.factory->MakeWindowAssociation( window, DXGI_MWA_NO_ALT_ENTER );
    if ( FAILED( hr ) || !CreateViews() )
    {
        Shutdown();
        return FAILED( hr ) ? Failure( "MakeWindowAssociation", hr ) : false;
    }
    Msg( "DX11: feature level 11_%d, swap chain %dx%d, vsync %d\n",
         featureLevel == D3D_FEATURE_LEVEL_11_1 ? 1 : 0, Width(), Height(), int( vsync ) );
    return true;
}

ID3D11Device *Device() { return renderer.device.Get(); }
ID3D11DeviceContext *Context() { return renderer.context.Get(); }

bool BindState( bool translucent, DepthMode depth, const ClipRect *clip, bool additive, bool modulate )
{
    if ( !Ready() )
        return false;
    HRESULT hr;
    auto &blend = modulate ? renderer.modulate : additive ? renderer.additive : renderer.alpha;
    if ( ( translucent || additive || modulate ) && !blend )
    {
        D3D11_BLEND_DESC desc{};
        auto &rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
        rt.DestBlend = additive ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA;
        rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        if ( modulate )
        {
            rt.SrcBlend = D3D11_BLEND_DEST_COLOR;
            rt.DestBlend = D3D11_BLEND_SRC_COLOR;
            rt.SrcBlendAlpha = D3D11_BLEND_ZERO;
            rt.DestBlendAlpha = D3D11_BLEND_ONE;
        }
        rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        hr = Device()->CreateBlendState( &desc, &blend );
        if ( FAILED( hr ) )
            return Failure( "CreateBlendState", hr );
    }
    auto &ds = renderer.depthStates[static_cast<unsigned>( depth )];
    if ( !ds )
    {
        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = depth != DepthMode::Disabled;
        desc.DepthWriteMask = depth == DepthMode::ReadWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        hr = Device()->CreateDepthStencilState( &desc, &ds );
        if ( FAILED( hr ) )
            return Failure( "CreateDepthStencilState", hr );
    }
    auto &rs = renderer.raster[clip != nullptr];
    if ( !rs )
    {
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = D3D11_CULL_NONE;
        desc.DepthClipEnable = TRUE;
        desc.ScissorEnable = clip != nullptr;
        hr = Device()->CreateRasterizerState( &desc, &rs );
        if ( FAILED( hr ) )
            return Failure( "CreateRasterizerState", hr );
    }
    Context()->OMSetBlendState( ( translucent || additive || modulate ) ? blend.Get() : nullptr, nullptr, ~0u );
    Context()->OMSetDepthStencilState( ds.Get(), 0 );
    Context()->RSSetState( rs.Get() );
    if ( clip )
    {
        D3D11_RECT rect{ clip->left, clip->top, clip->right, clip->bottom };
        Context()->RSSetScissorRects( 1, &rect );
    }
    return true;
}

bool Ready() { return renderer.color && renderer.depth; }
int CurrentAdapter() { return renderer.adapter; }
int Width() { return renderer.width; }
int Height() { return renderer.height; }

void SetViewport( int x, int y, int width, int height, float minZ, float maxZ )
{
    if ( !Ready() || width <= 0 || height <= 0 )
        return;
    const D3D11_VIEWPORT viewport{ float( x ), float( y ), float( width ), float( height ), minZ, maxZ };
    renderer.context->RSSetViewports( 1, &viewport );
}

void Shutdown()
{
    if ( renderer.context )
    {
        renderer.context->ClearState();
        ReleasePost();
        ReleasePreview();
        DX11::ReleaseMeshes();
        ReleaseWorld();
        ReleaseModels();
        DX11::ReleaseShaders();
        renderer.depth.Reset();
        renderer.color.Reset();
        renderer.chain.Reset();
        // Complete deferred destruction before creating another flip chain on this HWND.
        renderer.context->Flush();
    }
    renderer = {};
}

bool Resize( int width, int height )
{
    if ( !Ready() || width < 0 || height < 0 )
        return false;
    // A minimized window has no drawable area. Retain the current buffers.
    if ( !width || !height || ( width == Width() && height == Height() ) )
        return true;
    renderer.context->OMSetRenderTargets( 0, nullptr, nullptr );
    ReleasePost();
    renderer.sceneCopy = {};
    renderer.depthCopy = {};
    renderer.depth.Reset();
    renderer.color.Reset();
    HRESULT hr = renderer.chain->ResizeBuffers( 0, width, height, DXGI_FORMAT_UNKNOWN, 0 );
    if ( FAILED( hr ) || !CreateViews() )
    {
        if ( FAILED( hr ) )
            Failure( "ResizeBuffers", hr );
        Shutdown();
        return false;
    }
    Msg( "DX11: resized to %dx%d\n", Width(), Height() );
    return true;
}

void BindTarget( const Texture *color, const Texture *depth, bool useDepth )
{
    if ( !Ready() )
        return;
    renderer.mainTarget = !color && !depth;
    ID3D11RenderTargetView *target = color ? color->Target() : renderer.resolved ? renderer.color.Get() : SceneTarget();
    ID3D11DepthStencilView *z = depth ? depth->Depth() : renderer.depth.Get();
    if ( color )
    {
        // Unbind the sampled views before switching a texture to output.
        ID3D11ShaderResourceView *empty[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT]{};
        Context()->PSSetShaderResources( 0, ARRAYSIZE( empty ), empty );
    }
    Context()->OMSetRenderTargets( 1, &target, useDepth ? z : nullptr );
}

void Clear( bool color, bool depth, bool stencil, const float rgba[4], float depthValue, unsigned char stencilValue )
{
    if ( !Ready() )
        return;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depthView;
    Context()->OMGetRenderTargets( 1, &target, &depthView );
    if ( color && rgba && target )
        Context()->ClearRenderTargetView( target.Get(), rgba );
    const UINT flags = ( depth ? D3D11_CLEAR_DEPTH : 0 ) | ( stencil ? D3D11_CLEAR_STENCIL : 0 );
    if ( flags && depthView )
        renderer.context->ClearDepthStencilView( depthView.Get(), flags, depthValue, stencilValue );
}

// Snapshot once for all transparent batches in the current scene. Never bind
// an active render target as a shader resource or read it back through the CPU.
static bool BindSnapshot( unsigned slot, bool depth )
{
    if ( !Ready() || slot >= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT )
        return false;
    auto &copy = depth ? renderer.depthCopy : renderer.sceneCopy;
    if ( !copy.current )
    {
        ComPtr<ID3D11Resource> src;
        if ( depth )
            renderer.depth->GetResource( &src );
        else
            SceneTarget()->GetResource( &src );
        if ( !copy.view )
        {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = Width();
            desc.Height = Height();
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = depth ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_R16G16B16A16_FLOAT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
            srv.Format = depth ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS : desc.Format;
            srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srv.Texture2D.MipLevels = 1;
            if ( FAILED( Device()->CreateTexture2D( &desc, nullptr, &copy.texture ) ) ||
                 FAILED( Device()->CreateShaderResourceView( copy.texture.Get(), &srv, &copy.view ) ) )
            {
                copy = {};
                return false;
            }
        }
        ID3D11ShaderResourceView *empty = nullptr;
        Context()->PSSetShaderResources( slot, 1, &empty );
        Context()->CopyResource( copy.texture.Get(), src.Get() );
        copy.current = true;
    }
    if ( !renderer.copySampler )
    {
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        if ( FAILED( Device()->CreateSamplerState( &sampler, &renderer.copySampler ) ) )
            return false;
    }
    Context()->PSSetShaderResources( slot, 1, copy.view.GetAddressOf() );
    Context()->PSSetSamplers( slot, 1, renderer.copySampler.GetAddressOf() );
    return true;
}

bool BindSceneCopy( unsigned slot ) { return BindSnapshot( slot, false ); }
bool BindDepthCopy( unsigned slot ) { return BindSnapshot( slot, true ); }

bool IsMainTarget() { return renderer.mainTarget; }

bool FinishScene( bool effects, float bloomScale )
{
    if ( renderer.resolved )
        return true;
    if ( !Ready() || !ResolvePost( renderer.color.Get(), effects, bloomScale ) )
        return false;
    renderer.resolved = true;
    BindTarget( nullptr, nullptr, true );
    return true;
}

bool ReadBackBGRA( unsigned char *pixels, unsigned pitch )
{
    if ( !Ready() || !pixels || pitch < 4u * Width() )
        return false;
    if ( !FinishScene( false ) )
        return false;
    ComPtr<ID3D11Texture2D> source, staging;
    HRESULT hr = renderer.chain->GetBuffer( 0, IID_PPV_ARGS( &source ) );
    if ( FAILED( hr ) )
        return Failure( "GetBuffer(readback)", hr );
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc( &desc );
    desc.BindFlags = desc.MiscFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    hr = Device()->CreateTexture2D( &desc, nullptr, &staging );
    if ( FAILED( hr ) )
        return Failure( "CreateTexture2D(readback)", hr );
    Context()->CopyResource( staging.Get(), source.Get() );
    D3D11_MAPPED_SUBRESOURCE mapped{};
    hr = Context()->Map( staging.Get(), 0, D3D11_MAP_READ, 0, &mapped );
    if ( FAILED( hr ) )
        return Failure( "Map(readback)", hr );
    for ( int y = 0; y < Height(); ++y )
        memcpy( pixels + y * pitch, static_cast<const unsigned char *>( mapped.pData ) + y * mapped.RowPitch, Width() * 4 );
    Context()->Unmap( staging.Get(), 0 );
    return true;
}

bool Present()
{
    if ( !Ready() )
        return false;
    RECT client{};
    if ( !GetClientRect( renderer.window, &client ) )
        return Failure( "GetClientRect", HRESULT_FROM_WIN32( GetLastError() ) );
    if ( !client.right || !client.bottom || IsIconic( renderer.window ) )
        return true;

    if ( !FinishScene( false ) )
        return false;
    const HRESULT hr = renderer.chain->Present( renderer.vsync ? 1 : 0, 0 );
    if ( FAILED( hr ) )
    {
        Failure( "Present", hr );
        Shutdown();
        return false;
    }
    if ( renderer.firstFrame && hr == S_OK )
    {
        Msg( "DX11: first Present succeeded (%dx%d)\n", Width(), Height() );
        renderer.firstFrame = false;
    }
    renderer.resolved = false;
    renderer.sceneCopy.current = renderer.depthCopy.current = false;
    // Resize after submitting the completed frame, before drawing the next one.
    if ( client.right != Width() || client.bottom != Height() )
        return Resize( client.right, client.bottom );
    // Flip-discard leaves the next image undefined. Until every sky and
    // background shader is available, uncovered pixels must not trail.
    BindTarget( nullptr, nullptr, true );
    constexpr float black[] = { 0, 0, 0, 1 };
    Clear( true, true, true, black );
    return true;
}
}
