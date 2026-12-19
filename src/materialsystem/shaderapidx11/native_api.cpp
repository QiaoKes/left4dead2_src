#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <d3d11_1.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdarg>
#include <cstring>
#include "native_device.h"
#include "tier0/icommandline.h"
#include "dx11_timing.h"
#include "native_sm5.h"
#include "native_gpu_capture.h"
#ifdef L4D2_RENDER_CAPTURE
#include "../render_capture.h"
ConVar RenderCapture::ready( "mat_lab_capture_ready", "0", FCVAR_RELEASE | FCVAR_DONTRECORD );
#endif
#include "native_debug.h"
#include "native_device_base.h"
#include "native_perf_detail.h"
#include "native_mesh.h"
#include "native_profile.h"
#include "native_textures.h"
#include "shaderapi/ishaderutil.h"
#include "materialsystem/ishader.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imorph.h"
#include "materialsystem/materialsystem_config.h"
#include "tier1/interface.h"
#include "tier1/strtools.h"
#include "tier0/dbg.h"
#include "tier0/icommandline.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
{
// One device/API pair per shader DLL. The device always references this same
// API, including the interval between teardown and restoring a replacement.
class NativeAPI final : public NativeDeviceBase
{
public:
    NativeDeviceFacade &DeviceInterface() override { return m_device; }
private:
    NativeDeviceFacade m_device{ *this };
};
NativeAPI api;
NativeDeviceFacade &deviceFacade = api.DeviceInterface();

Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> Annotation()
{
    Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> events;
    if ( Context() ) Context()->QueryInterface( IID_PPV_ARGS( &events ) );
    return events;
}
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( NativeAPI, IShaderAPI, SHADERAPI_INTERFACE_VERSION, api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( NativeDeviceFacade, IShaderDevice, SHADER_DEVICE_INTERFACE_VERSION, deviceFacade )

bool NativeDeviceBase::OnDeviceInit()
{
    if ( !Ready() || !g_pShaderUtil ) return false;
    if ( !EnsureSM5() )
    {
        Warning( "DX11: failed to load shaders/dx11_sm5.bin. Check the installed shader package.\n" );
        return false;
    }
    ResetMatrices();
    ResetCommands();
    m_frame = m_draws = m_failedDraws = m_rejectedBatches = 0;
    m_failedPasses.clear();
    m_distinctFailures = 0;
    m_tracedPasses.clear();
    m_tracePasses = CommandLine()->FindParm( "-dx11tracepasses" ) != 0;
    m_time = 0;
    m_lighting.m_nLocalLightCount = 0;
    for ( auto &v : m_lighting.m_vecAmbientCube ) v.Init();
    m_lighting.m_vecLightingOrigin.Init();
    m_lightingOrigin.Init();
    m_floatParams.fill( 0 );
    m_intParams.fill( 0 );
    for ( auto &v : m_vectorParams ) v.Init();
    m_textureParams.fill( nullptr );
    RenderContext().Reset();
    TakeSnapshot();
    ResetRenderState( true );
    return !RenderContext().OutputBindingFailed() && RenderContext().FindSnapshot( 0 ) != nullptr;
}

void NativeDeviceBase::OnDeviceShutdown()
{
#ifdef LAB_RENDERDOC_DLL
    EndGpuCapture( Device(), m_frame );
#endif
    Msg( "DX11: device stopped, frames %llu, submitted %llu, failed %llu, distinct failures %zu, rejected batches %llu.\n",
         m_frame, m_draws, m_failedDraws, m_distinctFailures, m_rejectedBatches );
    ResetTextureInfo();
    ReleaseQueries();
    ReleasePipeline();
    m_textureParams.fill( nullptr );
    m_semantics.clear();
    m_selectionBuffer = nullptr;
    m_selectionSize = 0;
    m_selecting = false;
    m_selectionNames.clear();
    m_deformations.clear();
    m_gammaTable = m_gammaIdentity = 0;
    m_pixDepth = 0;
}

void NativeDeviceBase::ReleaseBuffers()
{
    DestroyVertexBuffers( m_exitingLevel );
    ReleaseQueries();
    m_material = nullptr;
    m_textureParams.fill( nullptr );
}
void NativeDeviceBase::RestoreBuffers()
{
    InvalidateMatrices();
    ShaderViewport_t viewport;
    viewport.Init( 0, 0, Width(), Height() );
    SetViewports( 1, &viewport );
}
void NativeDeviceBase::DiscardVertexBuffers()
{
    // WRITE_DISCARD renames each submitted range. Abandon an undrawn
    // dynamic range too, matching the per-frame reset in the mesh manager.
    DiscardDynamicRanges();
}

void NativeDeviceBase::ResetRenderState( bool full )
{
    auto &state = RenderContext();
    state.ResetDynamicState( full );
    InvalidateMatrices();
    m_hwMorph = false;
    m_fog = {};
    SetFogZ( 0 );
    m_localCubemapMask = 0;
    if ( full )
    {
        m_extraVS = {};
        m_extraPS = {};
    }
    SetDefaultState();
    SetStandardVertexShaderConstants( OVERBRIGHT );
    SetToneMappingScaleLinear( Vector( 1, 1, 1 ) );
    FogStart( 0 );
    FogEnd( 0 );
    FogMaxDensity( 1 );
    if ( !Ready() ) return;
    auto *ctx = Context();
    ctx->ClearState();
    if ( !RestoreDefaultTargetsAndSync() )
    {
        Warning( "DX11: could not restore targets in ResetRenderState.\n" );
        state.MarkTargetFailed( 0 );
        return;
    }
    ShaderViewport_t viewport;
    viewport.Init( 0, 0, Width(), Height() );
    SetViewports( 1, &viewport );
}

void NativeDeviceBase::SetDefaultState()
{
    MatrixMode( MATERIAL_MODEL );
    ShadeMode( SHADER_SMOOTH );
    SetVertexShaderIndex();
    SetPixelShaderIndex();
    MarkUnusedVertexFields( 0, 0, nullptr );
}

void NativeDeviceBase::SetStandardVertexShaderConstants( float overbright )
{
    const float math0[] = { 0, 1, 2, 0.5f };
    const float math1[] = { 1.0f / 2.2f, overbright, 1.0f / 3, 1.0f / overbright };
    const float zero[4]{};
    SetVertexShaderConstant( VERTEX_SHADER_MATH_CONSTANTS0, math0 );
    SetVertexShaderConstant( VERTEX_SHADER_MATH_CONSTANTS1, math1 );
    SetVertexShaderConstant( VERTEX_SHADER_FLEXSCALE, zero );
}

void NativeDeviceBase::GetCurrentRenderTargetDimensions( int &w, int &h ) const
{
    if ( auto *target = GetRenderTargetEx( 0 ) )
    {
        w = target->GetActualWidth();
        h = target->GetActualHeight();
    }
    else GetBackBufferDimensions( w, h );
}
void NativeDeviceBase::GetCurrentViewport( int &x, int &y, int &w, int &h ) const
{
    const auto &v = RenderContext().PassState().viewport;
    x = v.m_nTopLeftX; y = v.m_nTopLeftY;
    w = v.m_nWidth; h = v.m_nHeight;
}
void NativeDeviceBase::SetScreenSizeForVPOS( int reg )
{
    int w, h;
    GetCurrentRenderTargetDimensions( w, h );
    if ( w <= 0 || h <= 0 ) return;
    const float data[] = { 1.f / w, 1.f / h, 0.5f / w, 0.5f / h };
    SetPixelShaderConstant( reg, data, 1, true );
}

void NativeDeviceBase::UpdateGameTime( float time ) { m_time = time; }
double NativeDeviceBase::CurrentTime() const { return m_time; }
void NativeDeviceBase::GetLightmapDimensions( int *w, int *h ) { g_pShaderUtil->GetLightmapDimensions( w, h ); }
ITexture *NativeDeviceBase::GetRenderTargetEx( int index ) const { return g_pShaderUtil->GetRenderTargetEx( index ); }
bool NativeDeviceBase::InEditorMode() const { return g_pShaderUtil && g_pShaderUtil->InEditorMode(); }
void NativeDeviceBase::GetCurrentColorCorrection( ShaderColorCorrectionInfo_t *info )
{
    g_pShaderUtil->GetCurrentColorCorrection( info );
}
void NativeDeviceBase::GetSubDDimensions( int *w, int *h, int *geometry, int *tangents )
{
    g_pShaderUtil->GetSubDDimensions( w, h, geometry, tangents );
}
TessellationMode_t NativeDeviceBase::GetTessellationMode() const { return TESSELLATION_MODE_DISABLED; }
void NativeDeviceBase::SetFloatRenderingParameter( int index, float value )
{
    if ( unsigned( index ) < m_floatParams.size() ) m_floatParams[index] = value;
}
float NativeDeviceBase::GetFloatRenderingParameter( int index ) const
{
    return unsigned( index ) < m_floatParams.size() ? m_floatParams[index] : 0;
}
void NativeDeviceBase::SetIntRenderingParameter( int index, int value )
{
    if ( unsigned( index ) < m_intParams.size() ) m_intParams[index] = value;
}
int NativeDeviceBase::GetIntRenderingParameter( int index ) const
{
    return unsigned( index ) < m_intParams.size() ? m_intParams[index] : 0;
}
void NativeDeviceBase::SetVectorRenderingParameter( int index, const Vector &value )
{
    if ( unsigned( index ) < m_vectorParams.size() ) m_vectorParams[index] = value;
}
Vector NativeDeviceBase::GetVectorRenderingParameter( int index ) const
{
    return unsigned( index ) < m_vectorParams.size() ? m_vectorParams[index] : vec3_origin;
}
void NativeDeviceBase::SetTextureRenderingParameter( int index, ITexture *texture )
{
    if ( unsigned( index ) < m_textureParams.size() ) m_textureParams[index] = texture;
}
ITexture *NativeDeviceBase::GetTextureRenderingParameter( int index ) const
{
    return unsigned( index ) < m_textureParams.size() ? m_textureParams[index] : nullptr;
}

void NativeDeviceBase::SetLights( int count, const LightDesc_t *lights )
{
    const int maximum = (std::min)( int( MATERIAL_MAX_LIGHT_COUNT ), int( g_pHardwareConfig->Caps().m_MaxNumLights ) );
    m_lighting.m_nLocalLightCount = lights ? (std::clamp)( count, 0, maximum ) : 0;
    if ( m_lighting.m_nLocalLightCount )
        std::copy_n( lights, m_lighting.m_nLocalLightCount, m_lighting.m_pLocalLightDesc );
}
void NativeDeviceBase::SetLightingOrigin( Vector origin )
{
    m_lightingOrigin = m_lighting.m_vecLightingOrigin = origin;
}
void NativeDeviceBase::SetLightingState( const MaterialLightingState_t &state )
{
    if ( unsigned( state.m_nLocalLightCount ) > MATERIAL_MAX_LIGHT_COUNT )
    {
        Warning( "DX11: invalid local lighting count %d.\n", state.m_nLocalLightCount );
        return;
    }
    m_lighting = state;
    m_lightingOrigin = state.m_vecLightingOrigin;
    for ( int i = 0; i < state.m_nLocalLightCount; ++i )
    {
        auto &light = m_lighting.m_pLocalLightDesc[i];
        if ( !( light.m_Flags & LIGHTTYPE_OPTIMIZATIONFLAGS_DERIVED_VALUES_CALCED ) )
            light.RecalculateDerivedValues();
    }
}
void NativeDeviceBase::SetAmbientLightCube( Vector4D cube[6] )
{
    for ( int i = 0; i < 6; ++i ) m_lighting.m_vecAmbientCube[i] = cube[i].AsVector3D();
}
void NativeDeviceBase::DisableAllLocalLights() { m_lighting.m_nLocalLightCount = 0; }
void NativeDeviceBase::GetDX9LightState( LightState_t *state ) const
{
    *state = {};
    const float empty[18]{};
    for ( int i = 0; i < m_instanceCount; ++i )
    {
        const auto *instance = m_batch[i].instance;
        if ( !instance->m_pLightingState ) continue;
        const auto &lighting = *instance->m_pLightingState;
        state->m_nNumLights = std::max( state->m_nNumLights, lighting.m_nLocalLightCount );
        state->m_bStaticLight |= instance->m_pColorBuffer != nullptr;
        state->m_bAmbientLight |= std::memcmp( lighting.m_vecAmbientCube, empty, sizeof empty ) != 0;
    }
}
void NativeDeviceBase::EnableHWMorphing( bool enable ) { m_hwMorph = enable; }
bool NativeDeviceBase::IsHWMorphingEnabled() const { return m_hwMorph; }
void NativeDeviceBase::SetFlexWeights( int first, int count, const MorphWeight_t *weights )
{
    if ( g_pHardwareConfig->NumVertexShaderConstants() < VERTEX_SHADER_FLEX_WEIGHTS + VERTEX_SHADER_MAX_FLEX_WEIGHT_COUNT ||
         !weights || first < 0 || first >= VERTEX_SHADER_MAX_FLEX_WEIGHT_COUNT || count <= 0 ) return;
    count = (std::min)( count, VERTEX_SHADER_MAX_FLEX_WEIGHT_COUNT - first );
    static_assert( sizeof( MorphWeight_t ) == 4 * sizeof( float ) );
    SetVertexShaderConstant( VERTEX_SHADER_FLEX_WEIGHTS + first, reinterpret_cast<const float *>( weights ), count );
}

void NativeDeviceBase::PushDeformation( const DeformationBase_t *def )
{
    if ( !def || def->m_eType != DEFORMATION_CLAMP_TO_BOX_IN_WORLDSPACE || m_deformations.size() >= 10 )
    {
        Warning( "DX11: invalid or overflowing deformation stack.\n" );
        return;
    }
    m_deformations.push_back( *static_cast<const BoxDeformation_t *>( def ) );
}
void NativeDeviceBase::PopDeformation()
{
    if ( !m_deformations.empty() ) m_deformations.pop_back();
    else Warning( "DX11: empty deformation stack.\n" );
}
int NativeDeviceBase::GetNumActiveDeformations() const { return int( m_deformations.size() ); }
int NativeDeviceBase::GetPackedDeformationInformation( int mask, float *out, int bytes, int maximum, int *combos ) const
{
    if ( maximum <= 0 || !combos ) return 0;
    std::fill_n( combos, maximum, 0 );
    int count = 0;
    for ( const auto &def : m_deformations )
    {
        if ( count == maximum || !out || bytes < 64 ) break;
        if ( !( mask & ( 1 << def.m_eType ) ) ) continue;
        std::memcpy( out, &def.m_SourceMins.x, 64 );
        out += 16;
        bytes -= 64;
        combos[count++] = def.m_eType;
    }
    return count;
}

void NativeDeviceBase::MarkUnusedVertexFields( unsigned flags, int count, bool *unused )
{
    auto &state = Pipeline();
    state.unusedFlags = flags;
    state.unusedTexCoords = 0;
    for ( int i = 0; unused && i < count && i < VERTEX_MAX_TEXTURE_COORDINATES; ++i )
        if ( unused[i] ) state.unusedTexCoords |= 1u << i;
}

int NativeDeviceBase::CompareSnapshots( StateSnapshot_t lhs, StateSnapshot_t rhs )
{
    return RenderContext().CompareSnapshots( lhs, rhs );
}
void NativeDeviceBase::BeginFrame()
{
    Assert( !m_accessDisallowed.load() );
    BeginTextureFrame( ++m_frame );
#ifdef L4D2_RENDER_CAPTURE
    if ( !RenderCapture::FrameReady() ) return;
#endif
#ifdef LAB_RENDERDOC_DLL
    BeginGpuCapture( Device(), m_frame );
#endif
}
void NativeDeviceBase::EndFrame()
{
#ifdef LAB_RENDERDOC_DLL
    EndGpuCapture( Device(), m_frame );
#endif
    EndTextureFrame();
    if ( RenderContext().InPass() && !m_batch )
    {
        Warning( "DX11: unfinished pass at end of frame %llu.\n", m_frame );
        RenderContext().EndPass();
    }
}
void NativeDeviceBase::OnPresent()
{
    if ( Ready() && !IsDeactivated() )
    {
        const auto viewport = RenderContext().PassState().viewport;
        SetViewports( 1, &viewport );
    }
}
void NativeDeviceBase::FlushHardware() { if ( Context() ) { PerfDetail::Scope timing( PerfDetail::Flush ); Context()->Flush(); } }
void NativeDeviceBase::EvictManagedResources()
{
    if ( !OnOwnerThread() ) Post( SHADER_THREAD_EVICT_RESOURCES );
    else EvictManagedResourcesInternal();
}
void NativeDeviceBase::EvictManagedResourcesInternal()
{
    // D3D11 has no managed pool. Flush outstanding deferred destructions.
    FlushHardware();
}
void NativeDeviceBase::ClearVertexAndPixelShaderRefCounts()
{
    RenderContext().ClearProgramReferences();
    ClearProgramReferences();
}
void NativeDeviceBase::PurgeUnusedVertexAndPixelShaders()
{
    RenderContext().PurgePrograms();
    PurgePrograms();
}
void NativeDeviceBase::DestroyAllVertexAndPixelShaders() { ReleasePipeline(); }
void NativeDeviceBase::DXSupportLevelChanged( int level )
{
    const auto &actual = g_pHardwareConfig->ActualCaps();
    g_pHardwareConfig->SetupHardwareCaps( ModeLevel( actual, level ), actual );
}
bool NativeDeviceBase::SupportsMSAAMode( int samples )
{
    return AdapterSupportsSamples( m_adapter, samples );
}
bool NativeDeviceBase::SupportsCSAAMode( int, int ) { return false; }
bool NativeDeviceBase::OwnGPUResources( bool ) { return false; } // PC has no Xbox constant ownership.
void NativeDeviceBase::EnableBuffer2FramesAhead( bool ) {} // Xbox-only D3DRS_BUFFER2FRAMES.
void NativeDeviceBase::SetDisallowAccess( bool value ) { m_accessDisallowed = value; }
void NativeDeviceBase::EnableShaderShaderMutex( bool value ) { m_lockEnabled = value; }
void NativeDeviceBase::ShaderLock() { m_shaderMutex.lock(); }
void NativeDeviceBase::ShaderUnlock() { m_shaderMutex.unlock(); }

float NativeDeviceBase::GammaToLinear_HardwareSpecific( float value ) const { return SrgbGammaToLinear( value ); }
float NativeDeviceBase::LinearToGamma_HardwareSpecific( float value ) const { return SrgbLinearToGamma( value ); }
void NativeDeviceBase::SetLinearToGammaConversionTextures( int table, int identity )
{
    m_gammaTable = table;
    m_gammaIdentity = identity;
}

int NativeDeviceBase::SelectionMode( bool enabled )
{
    if ( enabled ) Warning( "DX11: editor selection meshes are not available.\n" );
    m_selecting = enabled;
    m_selectionNames.clear();
    return 0;
}
void NativeDeviceBase::SelectionBuffer( unsigned *buffer, int size )
{
    m_selectionBuffer = buffer;
    m_selectionSize = size;
}
void NativeDeviceBase::ClearSelectionNames() { m_selectionNames.clear(); }
void NativeDeviceBase::LoadSelectionName( int name )
{
    if ( !m_selectionNames.empty() ) m_selectionNames.back() = name;
    else Warning( "DX11: LoadSelectionName without a name stack.\n" );
}
void NativeDeviceBase::PushSelectionName( int name ) { m_selectionNames.push_back( name ); }
void NativeDeviceBase::PopSelectionName() { if ( !m_selectionNames.empty() ) m_selectionNames.pop_back(); }

void NativeDeviceBase::SyncToken( const char *token ) { m_syncToken = token ? token : ""; }
void NativeDeviceBase::BeginPIXEvent( unsigned long, const char *name )
{
    if ( auto events = Annotation() )
    {
        wchar_t wide[512]{};
        V_UTF8ToUnicode( name ? name : "", wide, sizeof wide );
        events->BeginEvent( wide );
        ++m_pixDepth;
    }
}
void NativeDeviceBase::EndPIXEvent()
{
    if ( !m_pixDepth ) return;
    if ( auto events = Annotation() ) events->EndEvent();
    --m_pixDepth;
}
void NativeDeviceBase::SetPIXMarker( uint32 color, const char *name )
{
    if ( name && !std::strcmp( name, PerfTrace::HostMarker ) )
    {
        PerfDetail::decisions.HostMarker( static_cast<int>( color ) );
        return;
    }
    if ( name && !std::strcmp( name, PerfTrace::GpuMarker ) )
    {
        GpuMarker( color );
        return;
    }
    if ( name && !std::strcmp( name, PerfTrace::FlashlightMarker ) )
    {
        GpuFlashlight( color != 0 );
        return;
    }
    if ( auto events = Annotation() )
    {
        wchar_t wide[512]{};
        V_UTF8ToUnicode( name ? name : "", wide, sizeof wide );
        events->SetMarker( wide );
    }
}
void NativeDeviceBase::PrintfVA( char *fmt, va_list args )
{
    char text[2048];
    V_vsnprintf( text, sizeof text, fmt, args );
    DevMsg( "%s", text );
}
void NativeDeviceBase::Printf( char *fmt, ... )
{
    va_list args;
    va_start( args, fmt );
    PrintfVA( fmt, args );
    va_end( args );
}
float NativeDeviceBase::Knob( char *name, float *value )
{
    if ( !name ) return 0;
    auto &slot = m_knobs[name];
    if ( value ) slot = *value;
    return slot;
}
void NativeDeviceBase::AddShaderComboInformation( const ShaderComboSemantics_t *info )
{
    if ( info && info->pShaderName ) m_semantics[info->pShaderName] = *info;
}

void NativeDeviceFacade::SpewDriverInfo() const
{
    AdapterInfo info{};
    FormatSupport support{};
    if ( ProbeAdapter( GetCurrentAdapter(), info, support ) )
        Msg( "DX11: %s vendor %04x device %04x, driver %llu, VRAM %llu MiB, %dx%d\n",
             info.name, info.vendorId, info.deviceId, info.driverVersion, info.videoMemory >> 20, Width(), Height() );
    else Warning( "DX11: adapter %d is unavailable.\n", GetCurrentAdapter() );
}
bool NativeDeviceFacade::AddView( void *window )
{
    // The native windowed path presents only to its original swap chain.
    if ( window != Owner().m_window )
    {
        Warning( "DX11: secondary presentation windows are not supported.\n" );
        return false;
    }
    return true;
}
void NativeDeviceFacade::RemoveView( void *window )
{
    if ( window != Owner().m_window ) Warning( "DX11: unknown secondary view.\n" );
}
void NativeDeviceFacade::SetView( void *window )
{
    if ( window && window != Owner().m_window )
    {
        Warning( "DX11: cannot redirect the primary swap chain.\n" );
        return;
    }
    auto &owner = Owner();
    owner.GetWindowSize( owner.m_windowWidth, owner.m_windowHeight );
    ShaderViewport_t v;
    owner.GetViewports( &v, 1 );
    owner.SetViewports( 1, &v );
}
void NativeDeviceFacade::SetHardwareGammaRamp( float gamma, float minimum, float maximum, float exponent, bool tv )
{
    SetGamma( gamma, minimum, maximum, exponent, tv );
}

IShaderBuffer *NativeDeviceFacade::CompileShader( const char *, size_t, const char *version )
{
    Warning( "DX11: runtime shader compilation (%s) unavailable; use offline SM5 bytecode.\n",
             version ? version : "unknown" );
    return nullptr;
}

VertexShaderHandle_t NativeDeviceFacade::CreateVertexShader( IShaderBuffer *buffer )
{
    ID3D11VertexShader *shader = nullptr;
    if ( !buffer || !Device() || FAILED( Device()->CreateVertexShader( buffer->GetBits(), buffer->GetSize(), nullptr, &shader ) ) )
        Warning( "DX11: invalid vertex shader bytecode.\n" );
    return reinterpret_cast<VertexShaderHandle_t>( shader );
}
PixelShaderHandle_t NativeDeviceFacade::CreatePixelShader( IShaderBuffer *buffer )
{
    ID3D11PixelShader *shader = nullptr;
    if ( !buffer || !Device() || FAILED( Device()->CreatePixelShader( buffer->GetBits(), buffer->GetSize(), nullptr, &shader ) ) )
        Warning( "DX11: invalid pixel shader bytecode.\n" );
    return reinterpret_cast<PixelShaderHandle_t>( shader );
}
GeometryShaderHandle_t NativeDeviceFacade::CreateGeometryShader( IShaderBuffer *buffer )
{
    ID3D11GeometryShader *shader = nullptr;
    if ( !buffer || !Device() || FAILED( Device()->CreateGeometryShader( buffer->GetBits(), buffer->GetSize(), nullptr, &shader ) ) )
        Warning( "DX11: invalid geometry shader bytecode.\n" );
    return reinterpret_cast<GeometryShaderHandle_t>( shader );
}
void NativeDeviceFacade::DestroyVertexShader( VertexShaderHandle_t handle )
{
    if ( handle ) reinterpret_cast<ID3D11VertexShader *>( handle )->Release();
}
void NativeDeviceFacade::DestroyPixelShader( PixelShaderHandle_t handle )
{
    if ( handle ) reinterpret_cast<ID3D11PixelShader *>( handle )->Release();
}
void NativeDeviceFacade::DestroyGeometryShader( GeometryShaderHandle_t handle )
{
    if ( handle ) reinterpret_cast<ID3D11GeometryShader *>( handle )->Release();
}
void NativeDeviceBase::BindVertexShader( VertexShaderHandle_t handle )
{
    if ( Ready() ) Context()->VSSetShader( reinterpret_cast<ID3D11VertexShader *>( handle ), nullptr, 0 );
}
void NativeDeviceBase::BindPixelShader( PixelShaderHandle_t handle )
{
    if ( Ready() ) Context()->PSSetShader( reinterpret_cast<ID3D11PixelShader *>( handle ), nullptr, 0 );
}
void NativeDeviceBase::BindGeometryShader( GeometryShaderHandle_t handle )
{
    if ( Ready() ) Context()->GSSetShader( reinterpret_cast<ID3D11GeometryShader *>( handle ), nullptr, 0 );
}
}
