// Hardware selection and Present statistics retained from 491f7e1 (Windows x64).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_perf_detail.h"
#include "native_api_trace.h"
#include "native_fault_trace.h"
#include "tier0/perf_trace.h"
#include "native_resource_trace.h"
#include "mod_memory_budget.h"
#include "tier0/client_trace.h"
#include "tier0/replay_trace.h"
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <utility>
#include "native_device.h"
#include "native_msaa.h"
#include "native_gpu_capture.h"
#include "native_backend.h"
#include "native_commands.h"
#include "native_mesh.h"
#include "native_sync.h"
#include "native_device_base.h"
#include "tier0/vcrmode.h"
#include "tier1/convar.h"
#include "native_formats.h"
#include <vector>
#include "native_textures.h"
#include "dx11_timing.h"
#include "tier0/icommandline.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;
struct DeviceState
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<IDXGIAdapter3> statsAdapter;
    ModMemory::Pressure pressure;
    ULONGLONG nextBudgetCheck = 0;
    ComPtr<IDXGIOutput> output;
    DXGI_GAMMA_CONTROL originalGamma{};
    bool gammaChanged = false;
    DisplaySurface surface;
    HWND window = nullptr;
    int adapter = -1;
    UINT chainFlags = 0;
    bool vsync = false, firstFrame = true;
    LARGE_INTEGER previous{}, frequency{};
    double intervals[300]{};
    unsigned samples = 0;
} renderer;
struct GammaSettings
{
    float gamma, minimum, maximum, exponent;
    bool tv, requested;
} ramp{};
std::atomic<bool> deviceFailed{ false };
TextureStore textures;
DynamicMeshBuffers meshBuffers;
FrameSync syncObjects;
ConVar syncEnabled( "mat_frame_sync_enable", "1", FCVAR_CHEAT );
ConVar syncTexture( "mat_frame_sync_force_texture", "0", FCVAR_CHEAT, "Force frame syncing to lock a managed texture." );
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
        if ( SUCCEEDED( output->GetDesc( &desc ) ) && desc.AttachedToDesktop && ( !monitor || desc.Monitor == monitor ) )
            return true;
    }
}

// Keep adapter indices stable from InitAdapterInfo through SetMode, including
// display queries. A new factory and ordering are acquired after manager shutdown.
struct AdapterList
{
    ComPtr<IDXGIFactory2> factory;
    struct Entry
    {
        ComPtr<IDXGIAdapter1> adapter;
        unsigned sampleMask = 0;
    };
    std::vector<Entry> entries;
    bool Ensure()
    {
        if ( factory ) return true;
#ifdef LAB_RENDERDOC_DLL
        LoadGpuCapture();
#endif
        ComPtr<IDXGIFactory2> next;
        HRESULT hr = CreateDXGIFactory1( IID_PPV_ARGS( &next ) );
        if ( FAILED( hr ) ) return Failure( "CreateDXGIFactory1", hr );
        std::vector<Entry> found;
        for ( UINT i = 0; ; ++i )
        {
            ComPtr<IDXGIAdapter1> adapter;
            hr = next->EnumAdapters1( i, &adapter );
            if ( hr == DXGI_ERROR_NOT_FOUND ) break;
            if ( FAILED( hr ) ) return Failure( "EnumAdapters1", hr );
            DXGI_ADAPTER_DESC1 desc{};
            hr = adapter->GetDesc1( &desc );
            if ( FAILED( hr ) ) return Failure( "GetDesc1", hr );
            if ( !( desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ) && DrivesMonitor( adapter.Get(), nullptr ) )
                found.push_back( { std::move( adapter ) } );
        }
        entries = std::move( found );
        factory = std::move( next );
        return true;
    }
    IDXGIAdapter1 *Get( int index )
    {
        return index >= 0 && Ensure() && size_t( index ) < entries.size() ? entries[index].adapter.Get() : nullptr;
    }
} adapters;

bool OpenDevice( IDXGIAdapter1 *adapter, ComPtr<ID3D11Device> &device )
{
    constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL featureLevel{};
    HRESULT hr = D3D11CreateDevice( adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                    D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE( levels ),
                                    D3D11_SDK_VERSION, &device, &featureLevel, nullptr );
    if ( hr == E_INVALIDARG )
        hr = D3D11CreateDevice( adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels + 1, 1, D3D11_SDK_VERSION,
                                &device, &featureLevel, nullptr );
    if ( FAILED( hr ) )
    {
        Failure( "D3D11CreateDevice (requires FL 11_0)", hr );
        return false;
    }

    return true;
}

bool Describe( IDXGIAdapter1 *adapter, AdapterInfo &out )
{
    DXGI_ADAPTER_DESC1 desc{};
    const HRESULT hr = adapter->GetDesc1( &desc );
    if ( FAILED( hr ) )
        return Failure( "GetDesc1", hr );

    out = {};
    if ( !WideCharToMultiByte( CP_UTF8, 0, desc.Description, -1, out.name, sizeof( out.name ), nullptr, nullptr ) )
        return Failure( "adapter name conversion", HRESULT_FROM_WIN32( GetLastError() ) );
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

bool CreateViews( UINT samples )
{
    ComPtr<ID3D11Texture2D> buffer;
    HRESULT hr = renderer.chain->GetBuffer( 0, IID_PPV_ARGS( &buffer ) );
    if ( FAILED( hr ) ) return Failure( "GetBuffer", hr );
    hr = renderer.surface.Create( Device(), buffer.Get(), samples );
    if ( FAILED( hr ) ) return Failure( "back buffer color/depth views", hr );
    Msg( "DX11: display %dx%d, color/depth %ux, flip 1x\n", Width(), Height(), samples );
    return true;
}
}
int AdapterCount()
{
    return adapters.Ensure() ? int( adapters.entries.size() ) : 0;
}

void ReleaseAdapters() { adapters = {}; ramp = {}; }

bool AdapterSupportsSamples( int index, int samples )
{
    if ( samples == 0 || samples == 1 ) return true;
    return ( samples == 2 || samples == 4 || samples == 8 ) && index >= 0 && size_t( index ) < adapters.entries.size() &&
           ( adapters.entries[index].sampleMask & ( 1u << samples ) ) != 0;
}

bool ProbeAdapter( int index, AdapterInfo &out, FormatSupport &formats )
{
    auto *adapter = adapters.Get( index );
    if ( !adapter || !Describe( adapter, out ) ) return false;
    // Probes never retain a reference to a device after the capability query.
    ComPtr<ID3D11Device> device;
    if ( !OpenDevice( adapter, device ) ) return false;
    // Video configuration queries run before the swap chain exists.
    unsigned mask = 0;
    for ( int samples : { 2, 4, 8 } )
        if ( SupportsSamples( device.Get(), samples ) ) mask |= 1u << samples;
    adapters.entries[index].sampleMask = mask;
    auto supports = [&]( DXGI_FORMAT format, UINT required ) {
        UINT flags = 0;
        const HRESULT status = device->CheckFormatSupport( format, &flags );
        return SUCCEEDED( status ) && ( flags & required ) == required;
    };
    constexpr UINT sample = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
    constexpr UINT target = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_RENDER_TARGET;
    constexpr UINT depth = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_DEPTH_STENCIL;
    formats.bc1Srgb = supports( DXGI_FORMAT_BC1_UNORM_SRGB, sample );
    formats.bgraSrgb = supports( DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, sample | target );
    formats.vertexR32 = supports( DXGI_FORMAT_R32_FLOAT, sample );
    formats.rgba16 = supports( DXGI_FORMAT_R16G16B16A16_UNORM, sample );
    formats.rgba16f = supports( DXGI_FORMAT_R16G16B16A16_FLOAT, sample );
    formats.blend16f = supports( DXGI_FORMAT_R16G16B16A16_FLOAT, target | D3D11_FORMAT_SUPPORT_BLENDABLE );
    formats.blend32f = supports( DXGI_FORMAT_R32G32B32A32_FLOAT, target | D3D11_FORMAT_SUPPORT_BLENDABLE );
    formats.rgb565 = supports( DXGI_FORMAT_B5G6R5_UNORM, target );
    formats.depth16 = supports( DXGI_FORMAT_D16_UNORM, depth ) && supports( DXGI_FORMAT_R16_UNORM, sample );
    formats.depth24 = supports( DXGI_FORMAT_D24_UNORM_S8_UINT, depth ) && supports( DXGI_FORMAT_R24_UNORM_X8_TYPELESS, sample );
    const HRESULT reason = device->GetDeviceRemovedReason();
    return SUCCEEDED( reason ) || Failure( "device removed during format probe", reason );
}

static bool Display( int index, DXGI_OUTPUT_DESC &desc, ComPtr<IDXGIOutput> *selected = nullptr )
{
    auto *adapter = adapters.Get( index );
    if ( !adapter ) return false;
    for ( UINT i = 0; ; ++i )
    {
        ComPtr<IDXGIOutput> output;
        if ( FAILED( adapter->EnumOutputs( i, &output ) ) ) return false;
        if ( SUCCEEDED( output->GetDesc( &desc ) ) && desc.AttachedToDesktop )
        {
            if ( selected ) *selected = output;
            return true;
        }
    }
}

bool DesktopSize( int index, int &width, int &height )
{
    DXGI_OUTPUT_DESC desc{};
    MONITORINFO info{};
    info.cbSize = sizeof( info );
    if ( !Display( index, desc ) || !GetMonitorInfoW( desc.Monitor, &info ) ) return false;
    width = info.rcMonitor.right - info.rcMonitor.left;
    height = info.rcMonitor.bottom - info.rcMonitor.top;
    return width > 0 && height > 0;
}

bool GetDisplayName( int index, wchar_t *name, int count )
{
    if ( !name || count <= 0 )
        return false;
    name[0] = 0;
    DXGI_OUTPUT_DESC desc{};
    if ( !Display( index, desc ) || lstrlenW( desc.DeviceName ) >= count ) return false;
    lstrcpyW( name, desc.DeviceName );
    return true;
}

ID3D11Device *Device() { return renderer.device.Get(); }
ID3D11DeviceContext *Context() { return renderer.context.Get(); }
int Width() { return renderer.surface.width; }
int Height() { return renderer.surface.height; }
int CurrentAdapter() { return renderer.adapter; }
TextureStore &Textures() { return textures; }
ID3D11RenderTargetView *BackBuffer( bool srgb ) { return srgb ? renderer.surface.srgb.Get() : renderer.surface.color.Get(); }
ID3D11DepthStencilView *DepthBuffer() { return renderer.surface.depth.Get(); }
static void RestoreGamma()
{
    if ( !renderer.gammaChanged ) return;
    BOOL exclusive = FALSE;
    if ( renderer.chain->GetFullscreenState( &exclusive, nullptr ) == S_OK && exclusive )
    {
        const HRESULT hr = renderer.output->SetGammaControl( &renderer.originalGamma );
        if ( FAILED( hr ) ) Failure( "restore output gamma", hr );
    }
    // DXGI itself restores desktop calibration when exclusive ownership ends.
    renderer.gammaChanged = false;
}

static void ApplyGamma()
{
    if ( deviceFailed || !renderer.output || !ramp.requested || CommandLine()->FindParm( "-nogammaramp" ) ) return;
    BOOL exclusive = FALSE;
    if ( renderer.chain->GetFullscreenState( &exclusive, nullptr ) != S_OK || !exclusive ) return;
    DXGI_GAMMA_CONTROL_CAPABILITIES caps{};
    HRESULT hr = renderer.output->GetGammaControlCapabilities( &caps );
    if ( FAILED( hr ) || !caps.NumGammaControlPoints || caps.NumGammaControlPoints > ARRAYSIZE( caps.ControlPointPositions ) )
    {
        Failure( "output gamma capabilities", FAILED( hr ) ? hr : DXGI_ERROR_UNSUPPORTED );
        return;
    }
    if ( !renderer.gammaChanged )
    {
        hr = renderer.output->GetGammaControl( &renderer.originalGamma );
        if ( FAILED( hr ) )
        {
            Failure( "save output gamma", hr );
            return;
        }
    }
    DXGI_GAMMA_CONTROL control{};
    control.Scale = { 1.f, 1.f, 1.f };
    // 491f7e1 CShaderDeviceDx8::SetHardwareGammaRamp, sampled at DXGI's
    // (potentially nonuniform) control points instead of 256 uniform steps.
    for ( UINT i = 0; i < caps.NumGammaControlPoints; ++i )
    {
        const float x = (std::clamp)( caps.ControlPointPositions[i], 0.f, 1.f );
        float y = std::pow( x, ramp.gamma / 2.2f );
        if ( ramp.tv )
            y = ( std::pow( y, 2.2f / ramp.exponent ) * ( ramp.maximum - ramp.minimum ) + ramp.minimum ) / 255.f;
        y = (std::clamp)( y, 0.f, 1.f );
        control.GammaCurve[i] = { y, y, y };
    }
    hr = renderer.output->SetGammaControl( &control );
    renderer.gammaChanged = true;
    if ( FAILED( hr ) )
    {
        Failure( "apply output gamma", hr );
        RestoreGamma();
    }
}

void SetGamma( float gamma, float minimum, float maximum, float exponent, bool tv )
{
    if ( !( gamma > 0 ) || !std::isfinite( gamma ) || ( tv && ( !( exponent > 0 ) || !std::isfinite( exponent ) ||
         !std::isfinite( minimum ) || !std::isfinite( maximum ) || minimum > maximum ) ) ) return;
    ramp = { gamma, minimum, maximum, exponent, tv, true };
    ApplyGamma();
}

static bool LeaveFullscreen()
{
    if ( !renderer.output ) return true;
    RestoreGamma();
    const HRESULT hr = renderer.chain->SetFullscreenState( FALSE, nullptr );
    if ( hr != S_OK ) return Failure( "leave fullscreen", hr );
    renderer.output.Reset();
    return true;
}

static UINT BufferCount( const ShaderDeviceInfo_t &mode )
{
    return mode.m_nBackBufferCount == 2 ? 3u : 2u;
}

static bool ConfigureDisplay( const ShaderDeviceInfo_t &mode )
{
    const auto &display = mode.m_DisplayMode;
    RestoreGamma();
    if ( mode.m_bWindowed )
    {
        if ( !LeaveFullscreen() ) return false;
    }
    else
    {
        DXGI_OUTPUT_DESC desc{};
        if ( !renderer.output && !Display( renderer.adapter, desc, std::addressof( renderer.output ) ) )
            return Failure( "fullscreen output", DXGI_ERROR_NOT_FOUND );
        HRESULT hr = renderer.chain->SetFullscreenState( TRUE, renderer.output.Get() );
        if ( hr != S_OK ) return Failure( "enter fullscreen", hr );
        DXGI_MODE_DESC target{};
        target.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        target.Width = display.m_nWidth;
        target.Height = display.m_nHeight;
        target.RefreshRate.Numerator = display.m_nRefreshRateNumerator;
        target.RefreshRate.Denominator = display.m_nRefreshRateDenominator;
        hr = renderer.chain->ResizeTarget( &target );
        if ( hr != S_OK ) return Failure( "fullscreen ResizeTarget", hr );
    }
    // Flip presentation requires fresh buffers after a fullscreen transition,
    // even when both modes have identical dimensions.
    const HRESULT hr = renderer.chain->ResizeBuffers( BufferCount( mode ), display.m_nWidth, display.m_nHeight,
                                                       DXGI_FORMAT_UNKNOWN, renderer.chainFlags );
    return hr == S_OK || Failure( "ResizeBuffers", hr );
}

static void DeviceLost()
{
    if ( ResourceTrace::Enabled() && Device() ) FaultTrace::Dump( Device()->GetDeviceRemovedReason() );
    deviceFailed = true;
    Backend().PublishFailure();
    RestoreGamma();
}

bool DeviceFailed()
{
    if ( !deviceFailed && renderer.output )
    {
        BOOL exclusive = FALSE;
        if ( renderer.chain->GetFullscreenState( &exclusive, nullptr ) != S_OK || !exclusive )
        {
            DeviceLost();
            Warning( "DX11: exclusive output lost, device replacement required.\n" );
        }
    }
    if ( !deviceFailed && Device() )
    {
        const HRESULT reason = Device()->GetDeviceRemovedReason();
        if ( FAILED( reason ) )
        {
            DeviceLost();
            Failure( "device removal", reason );
        }
    }
    return deviceFailed;
}
bool Ready() { return !deviceFailed && BackBuffer() && DepthBuffer(); }

bool ForceHardwareSync( NativeDeviceBase &api )
{
    if ( !syncEnabled.GetInt() ) return true;
    if ( !Ready() ) return false;
    const bool texture = syncTexture.GetBool();
    if ( texture && syncObjects.HasTexture() ) api.SetDefaultState();
    if ( !texture ) VCRSetEnabled( false );
    const HRESULT hr = PerfDetail::Measure<PerfDetail::Sync>( [&] { return syncObjects.Advance( texture ); } );
    if ( hr == S_FALSE && PerfDetail::enabled.load( std::memory_order_relaxed ) ) ++PerfDetail::decisions.timeouts;
    if ( !texture ) VCRSetEnabled( true );
    if ( hr == S_FALSE ) Warning( "DX11: frame sync exceeded 200 ms per query.\n" );
    if ( SUCCEEDED( hr ) ) return true;
    DeviceLost();
    return Failure( "frame sync", hr );
}

void DrainFrameSync()
{
    const HRESULT hr = syncObjects.Release();
    if ( FAILED( hr ) ) Failure( "release frame sync", hr );
    if ( hr == S_FALSE ) Warning( "DX11: frame sync drain timed out.\n" );
}

DynamicMeshBuffers &MeshBuffers() { return meshBuffers; }

void ReleaseInternalTargets( bool managed )
{
    RestoreGamma();
    ReleaseExtraConstants( Context() );
    meshBuffers.ReleaseBindings( Context() );
    if ( !Context() ) return;
    const HRESULT hr = textures.UnbindTargets( Context() );
    if ( FAILED( hr ) ) Failure( "release internal targets", hr );
    if ( managed && !textures.Empty() )
        Warning( "DX11: material callbacks left textures allocated after full release.\n" );
}

bool RestoreDefaultTargetsAndSync()
{
    if ( !Ready() )
    {
        RestoreGamma();
        return false;
    }
    TargetBindings defaults;
    defaults.Set( 0, { -1, false }, -1 );
    HRESULT hr = textures.CommitTargets( Context(), defaults, BackBuffer(), BackBuffer( true ), DepthBuffer() );
    if ( FAILED( hr ) )
    {
        RestoreGamma();
        return Failure( "restore default targets", hr );
    }
    Backend().RenderContext().SetRenderTarget( SHADER_RENDERTARGET_BACKBUFFER, SHADER_RENDERTARGET_DEPTHBUFFER );
    Backend().RenderContext().SetViewportLimits( false, Width(), Height() );
    if ( !syncObjects.Allocated() )
    {
        hr = syncObjects.Allocate( Context() );
        if ( FAILED( hr ) )
        {
            RestoreGamma();
            return Failure( "allocate frame sync", hr );
        }
    }
    if ( !renderer.gammaChanged ) ApplyGamma();
    return true;
}

namespace PerfDetail
{
struct Block
{
    double ms[Count]{};
    unsigned calls[Count]{};
    double interval = 0;
    unsigned samples = 0;
};
static unsigned frame;
static long long previous;
static double scale;

static void Begin()
{
    if ( !PerfTrace::TimingEnabled() ) return;
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency( &frequency );
    scale = 1000.0 / frequency.QuadPart;
    decisions = {};
    previous = 0;
    for ( auto &v : pending ) v.store( 0, std::memory_order_relaxed );
    ApiTrace::current = {};
    ApiTrace::workload.store( true, std::memory_order_relaxed );
    enabled.store( PerfTrace::Enabled(), std::memory_order_relaxed );
}

static void Log( const Block &b, bool slow )
{
    PerfTrace::Emit( "PERF_DX11_DETAIL frame=%u qpc=%lld interval_ms=%.4f samples=%u slow=%d "
         "tex_ms=%.4f tex_n=%u "
         "upload_ms=%.4f upload_n=%u "
         "cache_ms=%.4f cache_n=%u "
         "buffer_ms=%.4f buffer_n=%u "
         "map_ms=%.4f map_n=%u vb_ms=%.4f vb_n=%u ib_ms=%.4f ib_n=%u cb_ms=%.4f cb_n=%u "
         "vs_ms=%.4f vs_n=%u "
         "ps_ms=%.4f ps_n=%u "
         "layout_ms=%.4f layout_n=%u "
         "present_ms=%.4f present_n=%u\n",
         frame, previous, b.interval, b.samples, int( slow ),
         b.ms[Texture], b.calls[Texture],
         b.ms[Upload], b.calls[Upload],
         b.ms[Cache], b.calls[Cache],
         b.ms[Buffer], b.calls[Buffer],
         b.ms[VertexMap] + b.ms[IndexMap] + b.ms[ConstantMap],
         b.calls[VertexMap] + b.calls[IndexMap] + b.calls[ConstantMap],
         b.ms[VertexMap], b.calls[VertexMap], b.ms[IndexMap], b.calls[IndexMap],
         b.ms[ConstantMap], b.calls[ConstantMap],
         b.ms[VS], b.calls[VS],
         b.ms[PS], b.calls[PS],
         b.ms[Layout], b.calls[Layout],
         b.ms[Flip], b.calls[Flip] );
}

static void EndFrame( long long beginPresent, long long endPresent )
{
    if ( !ApiTrace::CountDraws() ) return;
    ++frame;
    const long long now = Now();
    const auto counts = decisions;
    decisions = {};
    if ( !enabled.load( std::memory_order_relaxed ) )
    {
        // Light mode deliberately skips the per-call CPU instrumentation.
        // Don't report those unmeasured fields as zero.
        PerfTrace::Emit( "PERF_DRAW qpc=%lld frame=%u host_frame=%d begin_qpc=%lld end_qpc=%lld\n",
                         now, frame, counts.hostFrame, beginPresent, endPresent );
        ApiTrace::ReportStages( frame, now );
        return;
    }
    Block one;
    one.samples = 1;
    one.interval = (now - previous) * scale;
    for ( int i = 0; i < Count; ++i )
    {
        const auto value = pending[i].exchange( 0, std::memory_order_relaxed );
        one.ms[i] = (value & TickMask) * scale;
        one.calls[i] = unsigned( value >> TickBits );
    }
    if ( !previous ) one.interval = 0;
    previous = now;
    Log( one, one.interval >= 1000.0 / 120 );
    PerfTrace::Emit( "PERF_DRAW qpc=%lld frame=%u host_frame=%d begin_qpc=%lld end_qpc=%lld batch_ms=%.4f prepare_ms=%.4f bind_ms=%.4f submit_ms=%.4f batches=%u passes=%u "
         "program_n=%u fixed_n=%u sampler_n=%u view_n=%u constant_upload_n=%u constant_reuse_n=%u constant_bytes=%llu "
         "sync_ms=%.4f sync_n=%u timeout_n=%u flush_n=%u flush_ms=%.4f query_flush_n=%u query_pending_n=%u\n",
         now, frame, counts.hostFrame, beginPresent, endPresent, one.ms[Batch], one.ms[Prepare], one.ms[Bind], one.ms[Submit], one.calls[Batch], counts.passes,
         counts.programs, counts.fixed, counts.samplers, counts.views, counts.uploads, counts.reused, counts.bytes,
         one.ms[Sync], one.calls[Sync], counts.timeouts, one.calls[Flush], one.ms[Flush], counts.queryFlush, counts.queryPending );
    ResourceTrace::Report( frame, now );
    ApiTrace::Report( frame, now );
    ApiTrace::ReportStages( frame, now );
}
}

void Shutdown()
{
    if ( Context() )
    {
        DrainFrameSync();
        PerfDetail::enabled.store( false, std::memory_order_relaxed );
        ApiTrace::workload.store( false, std::memory_order_relaxed );
        ReleaseGpuTiming();
        Context()->ClearState();
    }
    ReleaseExtraConstants( Context() );
    meshBuffers.Reset();
    textures.Reset();
    renderer.surface = {};
    LeaveFullscreen();
    renderer.chain.Reset();
    if ( Context() ) Context()->Flush();
    ResourceTrace::FlushUploads();
    ResourceTrace::Enable( false );
    renderer = {};
    deviceFailed = false;
    Backend().ClearDevice();
}

bool Resize( const ShaderDeviceInfo_t &mode )
{
    const int width = mode.m_DisplayMode.m_nWidth, height = mode.m_DisplayMode.m_nHeight;
    const bool vsync = mode.m_bWaitForVSync;
    if ( deviceFailed || !renderer.chain || width <= 0 || height <= 0 )
        return Failure( "ResizeBuffers dimensions or device", E_INVALIDARG );
    const HRESULT unbind = textures.UnbindTargets( Context() );
    if ( FAILED( unbind ) )
    {
        RestoreGamma();
        return Failure( "ResizeBuffers unbind", unbind );
    }
    renderer.surface = {};
    if ( ConfigureDisplay( mode ) && CreateViews( mode.m_nAASamples ) )
    {
        renderer.vsync = vsync;
        Backend().PublishResize( Width(), Height(), IMAGE_FORMAT_BGRA8888 );
        return true;
    }
    if ( !LeaveFullscreen() ) DeviceLost();
    // Keep the old handle table alive until the material release callbacks run.
    return false;
}
bool Init( void *hwnd, int adapter, const ShaderDeviceInfo_t &mode )
{
    const int width = mode.m_DisplayMode.m_nWidth, height = mode.m_DisplayMode.m_nHeight;
    const bool vsync = mode.m_bWaitForVSync;
    if ( Device() ) return Failure( "Init requires prior device shutdown", E_UNEXPECTED );
    const HWND window = static_cast<HWND>( hwnd );
    if ( !IsWindow( window ) || width < 0 || height < 0 )
        return Failure( "invalid window or dimensions", E_INVALIDARG );

    if ( adapter < 0 )
    {
        const auto monitor = MonitorFromWindow( window, MONITOR_DEFAULTTONEAREST );
        const int count = AdapterCount();
        adapter = 0;
        for ( int i = 0; i < count; ++i )
            if ( DrivesMonitor( adapters.Get( i ), monitor ) ) { adapter = i; break; }
    }
    auto *selected = adapters.Get( adapter );
    if ( !selected )
        return Failure( "hardware adapter selection", DXGI_ERROR_NOT_FOUND );
    AdapterInfo info{};
    if ( !Describe( selected, info ) )
        return false;
    Msg( "DX11: adapter %d %s (%04X:%04X), %llu MiB, driver %u.%u.%u.%u\n",
         adapter, info.name, info.vendorId, info.deviceId, info.videoMemory >> 20,
         unsigned( info.driverVersion >> 48 ), unsigned( info.driverVersion >> 32 ) & 65535,
         unsigned( info.driverVersion >> 16 ) & 65535, unsigned( info.driverVersion ) & 65535 );

    if ( !OpenDevice( selected, renderer.device ) ) return false;
    ResourceTrace::Enable( PerfTrace::Enabled() );
    renderer.device->GetImmediateContext( &renderer.context );
    const D3D_FEATURE_LEVEL featureLevel = renderer.device->GetFeatureLevel();
    HRESULT hr = textures.InitializeFormats( Device() );
    if ( FAILED( hr ) || !textures.Formats().SupportsCompression() )
    {
        Failure( "required DXT1/DXT3/DXT5 texture support", FAILED( hr ) ? hr : DXGI_ERROR_UNSUPPORTED );
        Shutdown();
        return false;
    }
    selected->QueryInterface( IID_PPV_ARGS( &renderer.statsAdapter ) );
    if ( CommandLine()->FindParm( "-dx11stats" ) )
    {
        QueryPerformanceFrequency( &renderer.frequency );
    }
    renderer.window = window;
    renderer.adapter = adapter;
    renderer.vsync = vsync;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    // StretchRect can sample the flip buffer directly instead of copying
    // every pixel into a temporary texture before a scaled/converted blit.
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;
    desc.BufferCount = BufferCount( mode );
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGIFactory5> factory5;
    BOOL tearing = FALSE;
    if ( SUCCEEDED( adapters.factory.As( &factory5 ) ) &&
         SUCCEEDED( factory5->CheckFeatureSupport( DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof( tearing ) ) ) && tearing )
        desc.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    renderer.chainFlags = desc.Flags;
    hr = adapters.factory->CreateSwapChainForHwnd( renderer.device.Get(), window, &desc, nullptr, nullptr, &renderer.chain );
    if ( hr == DXGI_ERROR_UNSUPPORTED || hr == E_INVALIDARG || hr == DXGI_ERROR_INVALID_CALL )
    {
        // Render-target-only chains keep the snapshot path in TextureBlitter.
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        hr = adapters.factory->CreateSwapChainForHwnd( renderer.device.Get(), window, &desc, nullptr, nullptr,
                                                      renderer.chain.ReleaseAndGetAddressOf() );
    }
    if ( FAILED( hr ) )
    {
        Failure( "CreateSwapChainForHwnd", hr );
        Shutdown();
        return false;
    }
    // Source owns window mode changes, including Alt+Enter.
    hr = adapters.factory->MakeWindowAssociation( window, DXGI_MWA_NO_ALT_ENTER );
    if ( FAILED( hr ) || ( !mode.m_bWindowed && !ConfigureDisplay( mode ) ) || !CreateViews( mode.m_nAASamples ) )
    {
        if ( FAILED( hr ) ) Failure( "MakeWindowAssociation", hr );
        Shutdown();
        return false;
    }
    Msg( "DX11: feature level 11_%d, swap chain %dx%d, vsync %d\n",
         featureLevel == D3D_FEATURE_LEVEL_11_1 ? 1 : 0, Width(), Height(), int( vsync ) );
    if ( !RestoreDefaultTargetsAndSync() )
    {
        Shutdown();
        return false;
    }
    Backend().PublishDevice( adapter, Width(), Height(), IMAGE_FORMAT_BGRA8888 );
    PerfDetail::Begin();
    StartGpuTiming();
    return true;
}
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

static void CheckLocalBudget()
{
    const auto now = GetTickCount64();
    if ( !renderer.statsAdapter || now < renderer.nextBudgetCheck ) return;
    renderer.nextBudgetCheck = now + 1000;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    const bool valid = SUCCEEDED( renderer.statsAdapter->QueryVideoMemoryInfo( 0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info ) );
    ResourceTrace::Budget( valid, info.CurrentUsage, info.Budget );
    if ( !valid ||
         !renderer.pressure.Enter( info.CurrentUsage, info.Budget ) ) return;
    Textures().TrimIdleSurfaces();
    ComPtr<IDXGIDevice3> dxgi;
    if ( SUCCEEDED( renderer.device.As( &dxgi ) ) )
    {
        dxgi->Trim();
        DevMsg( "DX11: trimmed idle allocations at %llu/%llu MiB local usage\n",
                info.CurrentUsage >> 20, info.Budget >> 20 );
    }
}

bool Present()
{
    if ( !Ready() ) return Failure( "Present without valid views", E_UNEXPECTED );
    // Stop on the submission thread. The writer can stop mid-frame; only
    // this thread may close or release the outstanding immediate-context queries.
    if ( ApiTrace::CountDraws() && !PerfTrace::TimingEnabled() )
    {
        PerfDetail::enabled.store( false, std::memory_order_relaxed );
        ApiTrace::workload.store( false, std::memory_order_relaxed );
        ResourceTrace::Enable( false );
        ReleaseGpuTiming();
    }
    const auto targets = textures.CurrentTargets( Context() );
    GpuStage( Stage::Resolve );
    renderer.surface.Resolve( Context() );
    EndGpuTiming( PerfDetail::frame + 1 );
    const UINT flags = !renderer.output && !renderer.vsync && ( renderer.chainFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING ) ? DXGI_PRESENT_ALLOW_TEARING : 0;
    const bool timing = ApiTrace::CountDraws();
    long long beginPresent = 0, endPresent = 0;
    const HRESULT hr = PerfDetail::Measure<PerfDetail::Flip>( [&] {
        REPLAY_SCOPE( Present );
        CLIENT_TRACE_ZONE( "DX11.Present" );
        if ( timing ) beginPresent = PerfDetail::Now();
        const HRESULT result = renderer.chain->Present( renderer.vsync ? 1 : 0, flags );
        if ( timing ) endPresent = PerfDetail::Now();
        return result;
    } );
    if ( FAILED( hr ) )
    {
        DeviceLost();
        Failure( "Present", hr );
        return false;
    }
    if ( hr == S_OK )
    {
        // Flip presentation detaches buffer zero. Preserve the preceding
        // linear/sRGB selection, secondary slots and depth across the flip.
        if ( targets.colors[0].handle == -1 )
        {
            const HRESULT bind = textures.CommitTargets( Context(), targets, BackBuffer(), BackBuffer( true ), DepthBuffer() );
            if ( FAILED( bind ) )
            {
                DeviceLost();
                return Failure( "rebind after Present", bind );
            }
        }
        CheckLocalBudget();
        if ( renderer.frequency.QuadPart ) RecordInterval();
        if ( renderer.firstFrame ) Msg( "DX11: first Present succeeded (%dx%d)\n", Width(), Height() );
        renderer.firstFrame = false;
    }
    PerfDetail::EndFrame( beginPresent, endPresent );
    BeginGpuTiming();
    return true;
}
}
