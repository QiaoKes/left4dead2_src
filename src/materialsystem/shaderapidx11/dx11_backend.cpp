#include "dx11_backend.h"
#include "dx11_timing.h"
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
#include <dxgi1_5.h>
#ifdef L4D2_RENDERDOC_CAPTURE
#include <renderdoc_app.h>
#endif
#include "dx11_order.h"
#include "dx11_scene.h"
#include "dx11_reprojection.h"
#include "materialsystem/dx11_test.h"
#include "SceneCompositePS.inc"
#include "GtaoPS.inc"
#include "SsgiPS.inc"
#include "SsrPS.inc"
#include "WorldScenePS.inc"
#include "WorldPbrScenePS.inc"
#include "ModelScenePS.inc"
#include "ModelPbrScenePS.inc"
#include <algorithm>
#include "tier0/icommandline.h"
#include <wrl/client.h>
#include <unordered_map>
#include "PostVS.inc"
#include "GlowPS.inc"
#include "ClearVS.inc"
#include "ClearPS.inc"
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
    ComPtr<IDXGIAdapter3> statsAdapter;
    LARGE_INTEGER previous{}, frequency{};
    double intervals[300]{};
    unsigned samples = 0;
    HWND window = nullptr;
    int adapter = -1;
    int width = 0, height = 0;
    bool vsync = false;
    UINT chainFlags = 0;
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
    Environment environment{};
    Stencil stencil{};
    ComPtr<ID3D11Buffer> environmentBuffer, clearBuffer;
    ComPtr<ID3D11VertexShader> glowVS;
    ComPtr<ID3D11PixelShader> glowPS;
    ComPtr<ID3D11Buffer> glowBuffer;
    ComPtr<ID3D11VertexShader> clearVS;
    ComPtr<ID3D11PixelShader> clearPS;
    ComPtr<ID3D11BlendState> clearMask[4];
    std::unordered_map<unsigned long long, ComPtr<ID3D11DepthStencilState>> depthStates;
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

    if ( CommandLine()->FindParm( "-dx11stats" ) )
    {
        adapters.selected.As( &renderer.statsAdapter );
        QueryPerformanceFrequency( &renderer.frequency );
    }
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
    ComPtr<IDXGIFactory5> factory5;
    BOOL tearing = FALSE;
    if ( !vsync && SUCCEEDED( adapters.factory.As( &factory5 ) ) &&
         SUCCEEDED( factory5->CheckFeatureSupport( DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof( tearing ) ) ) && tearing )
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    renderer.chainFlags = desc.Flags;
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
    StartGpuTiming();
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
    const auto &st = renderer.stencil;
    // Reference is dynamic. Cache only the immutable test, masks and operations.
    unsigned long long key = static_cast<unsigned>( depth );
    if ( st.enabled )
    {
        key |= 4ull | ( 1ull * st.fail << 3 ) | ( 1ull * st.zFail << 7 ) | ( 1ull * st.pass << 11 ) |
               ( 1ull * st.compare << 15 ) | ( 1ull * st.readMask << 19 ) | ( 1ull * st.writeMask << 27 );
    }
    auto &ds = renderer.depthStates[key];
    if ( !ds )
    {
        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = depth != DepthMode::Disabled;
        desc.DepthWriteMask = ( depth == DepthMode::ReadWrite || depth == DepthMode::Clear ) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = depth == DepthMode::Clear ? D3D11_COMPARISON_ALWAYS : D3D11_COMPARISON_LESS_EQUAL;
        if ( st.enabled )
        {
            desc.StencilEnable = TRUE;
            desc.StencilReadMask = st.readMask;
            desc.StencilWriteMask = st.writeMask;
            desc.FrontFace = { D3D11_STENCIL_OP( st.fail ), D3D11_STENCIL_OP( st.zFail ),
                               D3D11_STENCIL_OP( st.pass ), D3D11_COMPARISON_FUNC( st.compare ) };
            desc.BackFace = desc.FrontFace;
        }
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
    Context()->OMSetDepthStencilState( ds.Get(), st.reference );
    Context()->RSSetState( rs.Get() );
    if ( clip )
    {
        D3D11_RECT rect{ clip->left, clip->top, clip->right, clip->bottom };
        Context()->RSSetScissorRects( 1, &rect );
    }
    return true;
}

void SetStencil( Stencil state ) { renderer.stencil = state; }

static bool MakeConstants( unsigned size, ID3D11Buffer **out )
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = size;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return SUCCEEDED( Device()->CreateBuffer( &desc, nullptr, out ) );
}

void BindEnvironment( const Environment &env )
{
    if ( !Ready() ) return;
    if ( !renderer.environmentBuffer || memcmp( &env, &renderer.environment, sizeof( env ) ) )
    {
        if ( !renderer.environmentBuffer && !MakeConstants( sizeof( env ), &renderer.environmentBuffer ) )
            Error( "DX11: failed to allocate scene constants.\n" );
        renderer.environment = env;
        Context()->UpdateSubresource( renderer.environmentBuffer.Get(), 0, nullptr, &env, 0, 0 );
        Context()->PSSetConstantBuffers( 3, 1, renderer.environmentBuffer.GetAddressOf() );
        Context()->VSSetConstantBuffers( 3, 1, renderer.environmentBuffer.GetAddressOf() );
    }
}

bool DrawGlow( const Texture &source, GlowPass pass, float strength, float exponent )
{
    if ( !Ready() || !source.Target() ) return false;
    if ( !renderer.glowVS && FAILED( Device()->CreateVertexShader( g_PostVS, sizeof( g_PostVS ), nullptr, &renderer.glowVS ) ) )
        return false;
    if ( !renderer.glowPS && FAILED( Device()->CreatePixelShader( g_GlowPS, sizeof( g_GlowPS ), nullptr, &renderer.glowPS ) ) )
        return false;
    if ( !renderer.glowBuffer && !MakeConstants( 16, &renderer.glowBuffer ) ) return false;
    if ( !BindState( false, DepthMode::Disabled, nullptr, pass == GlowPass::Composite ) ) return false;
    auto *ctx = Context();
    const float params[4]{ float( pass ), strength, exponent, 0 };
    ctx->UpdateSubresource( renderer.glowBuffer.Get(), 0, nullptr, params, 0, 0 );
    ctx->IASetInputLayout( nullptr );
    ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    ctx->VSSetShader( renderer.glowVS.Get(), nullptr, 0 );
    ctx->PSSetShader( renderer.glowPS.Get(), nullptr, 0 );
    ctx->PSSetConstantBuffers( 0, 1, renderer.glowBuffer.GetAddressOf() );
    source.Bind( ctx, 0 );
    ctx->Draw( 3, 0 );
    CountFullscreenDraw();
    ID3D11ShaderResourceView *empty = nullptr;
    ctx->PSSetShaderResources( 0, 1, &empty );
    return true;
}

void MaskedClear( const float rgba[4], bool color, bool alpha, bool depth, const ClipRect *clip )
{
    if ( !Ready() ) return;
    if ( !renderer.clearVS && FAILED( Device()->CreateVertexShader( g_ClearVS, sizeof( g_ClearVS ), nullptr, &renderer.clearVS ) ) )
        Error( "DX11: failed to create clear VS.\n" );
    if ( !renderer.clearPS && FAILED( Device()->CreatePixelShader( g_ClearPS, sizeof( g_ClearPS ), nullptr, &renderer.clearPS ) ) )
        Error( "DX11: failed to create clear PS.\n" );
    if ( !renderer.clearBuffer && !MakeConstants( 16, &renderer.clearBuffer ) )
        Error( "DX11: failed to allocate clear constants.\n" );
    auto &mask = renderer.clearMask[color + 2 * alpha];
    if ( !mask )
    {
        D3D11_BLEND_DESC desc{};
        desc.RenderTarget[0].RenderTargetWriteMask = ( color ? 7 : 0 ) | ( alpha ? 8 : 0 );
        if ( FAILED( Device()->CreateBlendState( &desc, &mask ) ) ) Error( "DX11: clear mask failed.\n" );
    }
    if ( !BindState( false, depth ? DepthMode::Clear : DepthMode::Disabled, clip ) )
        Error( "DX11: clear state failed.\n" );
    auto *ctx = Context();
    ctx->UpdateSubresource( renderer.clearBuffer.Get(), 0, nullptr, rgba, 0, 0 );
    ctx->OMSetBlendState( mask.Get(), nullptr, ~0u );
    ctx->IASetInputLayout( nullptr );
    ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    ctx->VSSetShader( renderer.clearVS.Get(), nullptr, 0 );
    ctx->PSSetShader( renderer.clearPS.Get(), nullptr, 0 );
    ctx->PSSetConstantBuffers( 0, 1, renderer.clearBuffer.GetAddressOf() );
    ctx->Draw( 3, 0 );
    CountFullscreenDraw();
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
        ReleaseGpuTiming();
        renderer.context->ClearState();
        // Retire the final frame before tearing down the flip chain and its resources.
        // Never block device removal or wait during ordinary Present calls.
        ComPtr<ID3D11Query> fence;
        const D3D11_QUERY_DESC desc{ D3D11_QUERY_EVENT, 0 };
        if ( SUCCEEDED( Device()->CreateQuery( &desc, &fence ) ) )
        {
            Context()->End( fence.Get() );
            Context()->Flush();
            const ULONGLONG start = GetTickCount64();
            while ( Context()->GetData( fence.Get(), nullptr, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH ) == S_FALSE )
            {
                if ( GetTickCount64() - start >= 1000 )
                {
                    Warning( "DX11: timed out retiring the last frame.\n" );
                    break;
                }
                Sleep( 1 );
            }
        }
        ReleaseSceneBuffers();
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
    ReleaseGpuTiming();
    renderer.context->OMSetRenderTargets( 0, nullptr, nullptr );
    ID3D11ShaderResourceView *empty[D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT]{};
    Context()->PSSetShaderResources( 0, ARRAYSIZE( empty ), empty );
    ReleaseSceneBuffers();
    ReleasePost();
    renderer.sceneCopy = {};
    renderer.depthCopy = {};
    renderer.depth.Reset();
    renderer.color.Reset();
    HRESULT hr = renderer.chain->ResizeBuffers( 0, width, height, DXGI_FORMAT_UNKNOWN, renderer.chainFlags );
    if ( FAILED( hr ) || !CreateViews() )
    {
        if ( FAILED( hr ) )
            Failure( "ResizeBuffers", hr );
        Shutdown();
        return false;
    }
    Msg( "DX11: resized to %dx%d\n", Width(), Height() );
    StartGpuTiming();
    return true;
}

namespace { bool RestoreSceneLayers( bool useDepth ); }

void BindTarget( const Texture *color, const Texture *depth, bool useDepth )
{
    if ( !Ready() )
        return;
    renderer.mainTarget = !color && !depth;
    // A nested render target can be popped before opaque decals finish.
    if ( renderer.mainTarget && !renderer.resolved && RestoreSceneLayers( useDepth ) )
        return;
    ID3D11RenderTargetView *target = color ? color->Target() : renderer.resolved ? renderer.color.Get() : SceneTarget();
    ID3D11DepthStencilView *z = depth ? depth->Depth() : renderer.depth.Get();
    if ( color || depth )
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
    if ( renderer.mainTarget && ( color || depth ) ) renderer.sceneCopy.current = false;
    if ( depth && depthView.Get() == renderer.depth.Get() ) renderer.depthCopy.current = false;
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

#include "scene_buffers.inl"

bool IsMainTarget() { return renderer.mainTarget; }

bool FinishScene( bool effects, float bloomScale )
{
    if ( renderer.resolved )
        return true;
    const auto stencil = renderer.stencil;
    renderer.stencil = {};
    GpuStage( Stage::Post );
    const bool ok = Ready() && ResolvePost( renderer.color.Get(), effects, bloomScale );
    GpuStage( Stage::Other );
    renderer.stencil = stencil;
    if ( !ok )
        return false;
    renderer.resolved = true;
    OrderEvent( "resolve" );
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

// Present intervals include simulation, loading and vsync. Never wait for the GPU here.
static void RecordInterval()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter( &now );
    if ( renderer.previous.QuadPart )
        renderer.intervals[renderer.samples++] = 1000.0 * ( now.QuadPart - renderer.previous.QuadPart ) / renderer.frequency.QuadPart;
    renderer.previous = now;
    if ( renderer.samples != ARRAYSIZE( renderer.intervals ) ) return;
    auto *ms = renderer.intervals;
    std::sort( ms, ms + renderer.samples );
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    const bool available = renderer.statsAdapter && SUCCEEDED( renderer.statsAdapter->QueryVideoMemoryInfo(
        0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info ) );
    Msg( "DX11: 300 Present intervals p50=%.2f p99=%.2f ms, local VRAM=%lld MiB (-1 unavailable)\n",
         ( ms[149] + ms[150] ) * 0.5, ms[296], available ? static_cast<long long>( info.CurrentUsage >> 20 ) : -1LL );
    renderer.samples = 0;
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
    const UINT flags = ( renderer.chainFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING ) ? DXGI_PRESENT_ALLOW_TEARING : 0;
    OrderEvent( "present" );
    EndGpuTiming();
    const HRESULT hr = renderer.chain->Present( renderer.vsync ? 1 : 0, flags );
    if ( FAILED( hr ) )
    {
        Failure( "Present", hr );
        Shutdown();
        return false;
    }
    if ( renderer.frequency.QuadPart ) { RecordInterval(); ReportSubmissions(); }
    if ( renderer.firstFrame && hr == S_OK )
    {
        const auto &q = DX11Quality::Current();
        if ( DX11Quality::Parity() ) Msg( "DX11: parity active\n" );
        Msg( "DX11: quality=%d pbr=%d ibl=%d gtao=%d ssgi=%d ssr=%d smaa=%d\n",
             q.preset, q.pbr, q.ibl, q.gtao, q.ssgi, q.ssr, q.smaa );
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
    BeginGpuTiming();
    BindTarget( nullptr, nullptr, true );
    constexpr float black[] = { 0, 0, 0, 1 };
    Clear( true, true, true, black );
    return true;
}
}
