#include "dx11_backend.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;

struct Renderer
{
    HWND window = nullptr;
    int adapter = -1;
    int width = 0, height = 0;
    bool vsync = false;
    bool firstFrame = true;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11DepthStencilView> depth;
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
    hr = renderer.device->CreateRenderTargetView( backBuffer.Get(), nullptr, &renderer.color );
    if ( FAILED( hr ) )
        return Failure( "CreateRenderTargetView", hr );

    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> depthTexture;
    hr = renderer.device->CreateTexture2D( &desc, nullptr, &depthTexture );
    if ( FAILED( hr ) )
        return Failure( "CreateTexture2D(depth)", hr );
    hr = renderer.device->CreateDepthStencilView( depthTexture.Get(), nullptr, &renderer.depth );
    if ( FAILED( hr ) )
        return Failure( "CreateDepthStencilView", hr );

    renderer.width = static_cast<int>( desc.Width );
    renderer.height = static_cast<int>( desc.Height );
    SetViewport( 0, 0, Width(), Height(), 0, 1 );
    renderer.context->OMSetRenderTargets( 1, renderer.color.GetAddressOf(), renderer.depth.Get() );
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

void Clear( bool color, bool depth, bool stencil, const float rgba[4], float depthValue, unsigned char stencilValue )
{
    if ( !Ready() )
        return;
    if ( color && rgba )
        renderer.context->ClearRenderTargetView( renderer.color.Get(), rgba );
    const UINT flags = ( depth ? D3D11_CLEAR_DEPTH : 0 ) | ( stencil ? D3D11_CLEAR_STENCIL : 0 );
    if ( flags )
        renderer.context->ClearDepthStencilView( renderer.depth.Get(), flags, depthValue, stencilValue );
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
    // Resize after submitting the completed frame, before drawing the next one.
    if ( client.right != Width() || client.bottom != Height() )
        return Resize( client.right, client.bottom );
    // A flip-model Present unbinds the previous back buffer from the output merger.
    renderer.context->OMSetRenderTargets( 1, renderer.color.GetAddressOf(), renderer.depth.Get() );
    return true;
}
}
