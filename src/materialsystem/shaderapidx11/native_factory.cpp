#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "native_device.h"
#include "native_profile.h"
#include "native_support.h"
#include "tier0/icommandline.h"
#include "tier1/strtools.h"
#include "tier1/KeyValues.h"
#include "tier1/convar.h"
#include "icvar.h"
#include "mathlib/mathlib.h"
#include "tier2/tier2.h"
#include "filesystem.h"
#include "videocfg/videocfg.h"
#include "tier1/utlvector.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/materialsystem_config.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "shaderapi/ishaderdevice.h"
#include "shaderapi/ishaderapi.h"
#include "shaderapi/ishadershadow.h"
#include "shaderapi/ishaderutil.h"
#include "native_device_base.h"
#include "../managed_release.h"
#include "vstdlib/ikeyvaluessystem.h"

// Same WMI budget as the frozen PC backend. Its adapter-independent result
// is an input to the original recommendation rules, not DXGI telemetry.
#include "../shaderapidx9/wmi.h"

// Module-local services used by the same CHardwareConfig as the PC reference.
IShaderUtil *g_pShaderUtil = nullptr;
IShaderDevice *g_pShaderDevice = nullptr;
ConVar mat_fastclip( "mat_fastclip", "0", FCVAR_CHEAT );
ConVar mat_depthbias_shadowmap( "mat_depthbias_shadowmap", "0.002", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );
ConVar mat_slopescaledepthbias_shadowmap( "mat_slopescaledepthbias_shadowmap", "8", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );

namespace
{
bool SupportedMode( const ShaderDeviceInfo_t &mode, bool allowClientSize )
{
    const auto &display = mode.m_DisplayMode;
    const int minimum = mode.m_bWindowed && allowClientSize ? 0 : 1;
    return mode.m_nVersion == SHADER_DEVICE_INFO_VERSION && display.m_nVersion == SHADER_DISPLAY_MODE_VERSION &&
        display.m_nWidth >= minimum && display.m_nHeight >= minimum &&
        ( mode.m_bWindowed || ( display.m_nRefreshRateNumerator == 0 && display.m_nRefreshRateDenominator == 0 ) ||
          ( display.m_nRefreshRateNumerator > 0 && display.m_nRefreshRateDenominator > 0 ) ) &&
        DX11::WindowFormat( display.m_Format ) != IMAGE_FORMAT_UNKNOWN &&
        !mode.m_bResizing && !mode.m_bUsingMultipleWindows && !mode.m_bLimitWindowedSize &&
        mode.m_nBackBufferCount >= 0 && mode.m_nBackBufferCount <= 2;
}

void NormalizeSamples( int adapter, ShaderDeviceInfo_t &mode )
{
    if ( mode.m_nAAQuality != 0 || !DX11::AdapterSupportsSamples( adapter, mode.m_nAASamples ) )
    {
        Warning( "DX11: unsupported AA %dx quality %d, disabling MSAA.\n", mode.m_nAASamples, mode.m_nAAQuality );
        mode.m_nAASamples = 1;
        mode.m_nAAQuality = 0;
    }
    if ( !mode.m_nAASamples ) mode.m_nAASamples = 1;
}

ConVar mat_hdr_level( "mat_hdr_level", "2" );
ConVar mat_forcedynamic( "mat_forcedynamic", "0", FCVAR_CHEAT );

// Preserve command-line overrides during material-thread registration.
class ShaderConVars final : public IConCommandBaseAccessor
{
public:
    bool RegisterConCommandBase( ConCommandBase *command ) override
    {
        g_pCVar->RegisterConCommand( command );
        const char *value = g_pCVar->GetCommandLineValue( command->GetName() );
        if ( value && !command->IsCommand() ) static_cast<ConVar *>( command )->SetValue( value );
        return true;
    }
};

void PublishDisplayConditions( const ShaderDisplayMode_t &display )
{
    const auto conditions = DX11::DisplayConditions::ForSize( display.m_nWidth, display.m_nHeight );
    KeyValuesSystem()->SetKeyValuesExpressionSymbol( "WIN32WIDE", conditions.wide );
    KeyValuesSystem()->SetKeyValuesExpressionSymbol( "WIN32HIDEF", conditions.highDefinition );
    KeyValuesSystem()->SetKeyValuesExpressionSymbol( "WIN32LODEF", !conditions.highDefinition );
}

void *ModeFactory( const char *name, int *status )
{
    const char *versions[] = { SHADER_DEVICE_INTERFACE_VERSION, SHADERAPI_INTERFACE_VERSION, SHADERSHADOW_INTERFACE_VERSION };
    if ( status ) *status = IFACE_FAILED;
    if ( name && DX11::Ready() )
        for ( const char *version : versions )
            if ( !V_stricmp( name, version ) ) return Sys_GetFactoryThis()( version, status );
    return nullptr;
}

class NativeDeviceManager final : public IShaderDeviceMgr
{
public:
    bool Connect( CreateInterfaceFn factory ) override
    {
        if ( !factory || m_factory ) return false;
        CreateInterfaceFn sources[] = { factory, Sys_GetFactoryThis() };
        ConnectTier1Libraries( sources, ARRAYSIZE( sources ) );
        static ShaderConVars accessor;
        if ( g_pCVar ) ConVar_Register( FCVAR_MATERIAL_SYSTEM_THREAD, &accessor );
        ConnectTier2Libraries( sources, ARRAYSIZE( sources ) );
        auto *util = static_cast<IShaderUtil *>( factory( SHADER_UTIL_INTERFACE_VERSION, nullptr ) );
        if ( !g_pFullFileSystem || !g_pCVar || !util )
        {
            Warning( "DX11: Connect requires ShaderUtil, filesystem and console services.\n" );
            DisconnectTier2Libraries();
            if ( g_pCVar ) ConVar_Unregister();
            DisconnectTier1Libraries();
            return false;
        }
        MathLib_Init( 2.2f, 2.2f, 0.0f, 2 );
        g_pShaderUtil = util;
        m_factory = factory;
        return true;
    }
    void Disconnect() override
    {
        if ( !m_factory ) return;
        Shutdown();
        if ( m_support ) m_support->deleteThis();
        m_support = nullptr;
        g_pShaderUtil = nullptr;
        DisconnectTier2Libraries();
        ConVar_Unregister();
        DisconnectTier1Libraries();
        m_factory = nullptr;
    }
    void *QueryInterface( const char *name ) override
    {
        if ( !name ) return nullptr;
        if ( !V_stricmp( name, SHADER_DEVICE_MGR_INTERFACE_VERSION ) ) return static_cast<IShaderDeviceMgr *>( this );
        if ( !V_stricmp( name, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION ) )
            return Sys_GetFactoryThis()( MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, nullptr );
        return nullptr;
    }
    InitReturnVal_t Init() override
    {
        if ( !m_factory || m_adapter < 0 || m_adapter >= GetAdapterCount() )
        {
            Warning( "DX11: Init requires a connected manager and a hardware adapter.\n" );
            return INIT_FAILED;
        }
        return INIT_OK;
    }
    void Shutdown() override
    {
        if ( auto *native = DX11::NativeDeviceBase::Instance() ) native->ShutdownMode();
        else DX11::Shutdown();
        g_pShaderDevice = nullptr;
        DX11::ReleaseAdapters();
        *g_pHardwareConfig = CHardwareConfig{};
        m_profiles.Purge();
        m_callbacks.Purge();
        m_adapter = -1;
    }
    int GetAdapterCount() const override
    {
        if ( !m_factory ) return 0;
        EnsureProfiles();
        return m_profiles.Count();
    }
    bool SetAdapter( int index, int flags ) override
    {
        if ( !m_factory || DX11::Device() || index < 0 || index >= GetAdapterCount() || ( flags & MATERIAL_INIT_REFERENCE_RASTERIZER ) )
        {
            Warning( "DX11: unsupported hardware adapter %d or flags 0x%x.\n", index, flags );
            return false;
        }
        ShaderDisplayMode_t desktop;
        GetCurrentModeInfo( &desktop, index );
        if ( desktop.m_nWidth <= 0 || desktop.m_nHeight <= 0 ) return false;
        auto &actual = m_profiles[index];
        if ( !actual.m_bDeviceOk && !BuildProfile( index, actual ) ) return false;
        // OnAdapterSet publishes the actual caps before ShaderSystem initializes.
        // Win32 SetupHardwareCaps keeps the preferred level even on a lower request.
        g_pHardwareConfig->ActualCapsForEdit() = actual;
        g_pHardwareConfig->SetupHardwareCaps( DX11::ModeLevel( actual, 0 ), g_pHardwareConfig->ActualCaps() );
        g_pShaderDevice = static_cast<IShaderDevice *>( Sys_GetFactoryThis()( SHADER_DEVICE_INTERFACE_VERSION, nullptr ) );
        if ( auto *native = DX11::NativeDeviceBase::Instance() ) native->SelectAdapter( index );
        m_adapter = index;
        return true;
    }
    void GetAdapterInfo( int index, MaterialAdapterInfo_t &out ) const override
    {
        out = {};
        if ( !m_factory || index < 0 || index >= GetAdapterCount() ) return;
        if ( const auto *profile = AdapterProfile( index ) ) out = *profile;
    }
    int GetModeCount( int adapter ) const override { return Enumerate( adapter, -1, nullptr ); }
    void GetModeInfo( ShaderDisplayMode_t *out, int adapter, int index ) const override
    {
        if ( !out ) return;
        *out = {};
        if ( index < 0 || !Enumerate( adapter, index, out ) )
            Warning( "DX11: invalid mode %d on adapter %d.\n", index, adapter );
    }
    void GetCurrentModeInfo( ShaderDisplayMode_t *out, int adapter ) const override
    {
        if ( !out ) return;
        *out = {};
        if ( !Enumerate( adapter, -2, out ) ) Warning( "DX11: no desktop on adapter %d.\n", adapter );
    }
    bool GetRecommendedVideoConfig( int adapter, KeyValues *keys ) override { return Recommend( adapter, keys, true ); }
    bool GetRecommendedConfigurationInfo( int adapter, int, KeyValues *keys ) override { return Recommend( adapter, keys, false ); }
    CreateInterfaceFn SetMode( void *window, int adapter, const ShaderDeviceInfo_t &mode ) override
    {
        return ChangeMode( window, adapter, mode, true );
    }
    CreateInterfaceFn ChangeMode( void *window, int adapter, const ShaderDeviceInfo_t &mode, bool managerEntry )
    {
        const auto &display = mode.m_DisplayMode;
        if ( !m_factory || adapter != m_adapter || adapter < 0 || !SupportedMode( mode, true ) ||
             !IsWindow( static_cast<HWND>( window ) ) )
        {
            Warning( "DX11: invalid or unsupported display mode on adapter %d.\n", adapter );
            return nullptr;
        }
        // Connect normally rejects an incomplete module first. Direct callers
        // must also never receive a partial factory or an unrequested Present.
        const char *required[] = { MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION,
            SHADERAPI_INTERFACE_VERSION, SHADER_DEVICE_INTERFACE_VERSION, SHADERSHADOW_INTERFACE_VERSION };
        for ( const char *version : required )
        {
            if ( Sys_GetFactoryThis()( version, nullptr ) ) continue;
            Warning( "DX11: SetMode requires missing interface %s.\n", version );
            return nullptr;
        }
        auto *device = static_cast<IShaderDevice *>( Sys_GetFactoryThis()( SHADER_DEVICE_INTERFACE_VERSION, nullptr ) );
        auto *native = DX11::NativeDeviceBase::Instance();
        if ( !native || &native->DeviceInterface() != device || &native->DeviceInterface().Owner() != native ||
             static_cast<IShaderAPI *>( native ) != Sys_GetFactoryThis()( SHADERAPI_INTERFACE_VERSION, nullptr ) )
        {
            Warning( "DX11: shader API and device must belong to the same native instance.\n" );
            return nullptr;
        }
        if ( !managerEntry && mode.m_bWindowed )
        {
            ShaderDisplayMode_t desktop;
            GetCurrentModeInfo( &desktop, adapter );
            if ( !desktop.m_nWidth || !desktop.m_nHeight || display.m_nWidth > desktop.m_nWidth ||
                 display.m_nHeight > desktop.m_nHeight ) return nullptr;
        }
        const auto *profile = AdapterProfile( adapter );
        if ( !profile ) return nullptr;
        ShaderDeviceInfo_t actual = mode;
        NormalizeSamples( adapter, actual );
        actual.m_nDXLevel = DX11::ModeLevel( *profile, mode.m_nDXLevel );
        if ( !native->ApplyMode( window, adapter, actual, managerEntry ) ) return nullptr;
        return ModeFactory;
    }
    void PublishCaps( int adapter, const ShaderDeviceInfo_t &actual )
    {
        g_pHardwareConfig->SetupHardwareCaps( actual, *AdapterProfile( adapter ) );
        g_pHardwareConfig->CapsForEdit().m_SupportsCompressedTextures = COMPRESSED_TEXTURES_ON;
        g_pHardwareConfig->CapsForEdit().m_TextureMemorySize = GetVidMemBytes();
    }
    bool CompleteManagedRelease()
    {
        auto *service = static_cast<ManagedRelease *>( m_factory( ManagedRelease::Version, nullptr ) );
        return service && service->complete();
    }
    void InvokeModeChangeCallbacks()
    {
        CUtlVector<ShaderModeChangeCallbackFunc_t> callbacks;
        callbacks = m_callbacks;
        FOR_EACH_VEC( callbacks, i ) callbacks[i]();
    }
    void AddModeChangeCallback( ShaderModeChangeCallbackFunc_t callback ) override
    {
        if ( callback && m_callbacks.Find( callback ) == m_callbacks.InvalidIndex() ) m_callbacks.AddToTail( callback );
    }
    void RemoveModeChangeCallback( ShaderModeChangeCallbackFunc_t callback ) override
    {
        m_callbacks.FindAndRemove( callback );
    }
private:
    KeyValues *SupportConfig() const
    {
        if ( CommandLine()->CheckParm( "-ignoredxsupportcfg" ) ) return nullptr;
        if ( m_support ) return m_support;
        auto *cfg = new KeyValues( "dxsupport" );
        if ( !cfg->LoadFromFile( g_pFullFileSystem, "dxsupport.cfg", "EXECUTABLE_PATH" ) )
        {
            cfg->deleteThis();
            return nullptr;
        }
        return m_support = cfg;
    }
    bool BuildProfile( int index, HardwareCaps_t &out ) const
    {
        DX11::AdapterInfo gpu{};
        DX11::FormatSupport formats{};
        if ( !DX11::ProbeAdapter( index, gpu, formats ) ) return false;
        MaterialAdapterInfo_t identity{};
        V_strncpy( identity.m_pDriverName, gpu.name, sizeof( identity.m_pDriverName ) );
        auto forcedId = []( const char *key, unsigned fallback ) {
            const int value = V_atoi( CommandLine()->ParmValue( key, "" ) );
            return value > 0 ? unsigned( value ) : fallback;
        };
        if ( IsOpenGL() && !gpu.vendorId && !gpu.deviceId ) gpu.vendorId = gpu.deviceId = 1;
        identity.m_VendorID = forcedId( "-force_vendor_id", gpu.vendorId );
        identity.m_DeviceID = forcedId( "-force_device_id", gpu.deviceId );
        identity.m_SubSysID = gpu.subSysId;
        identity.m_Revision = gpu.revision;
        identity.m_nDriverVersionHigh = unsigned( gpu.driverVersion >> 32 );
        identity.m_nDriverVersionLow = unsigned( gpu.driverVersion );
        DX11::ProfileOptions options;
        options.emulateGL = IsOpenGL();
        options.hdrLevel = mat_hdr_level.GetInt();
        options.noSrgb = CommandLine()->CheckParm( "-nosrgb" ) != nullptr;
        options.tools = CommandLine()->CheckParm( "-tools" ) != nullptr;
        options.noUserClip = CommandLine()->FindParm( "-arbmode" ) || CommandLine()->CheckParm( "-nouserclip" );
        options.softwareTL = CommandLine()->CheckParm( "-mat_softwaretl" ) != nullptr;
        options.disableCompression = CommandLine()->CheckParm( "-no_compressed_verts" ) != nullptr;
        options.disableStaticFlow = CommandLine()->CheckParm( "-noglslcontrolflow" ) != nullptr;
        out = DX11::MaterialProfile( identity, formats, options );
        if ( options.softwareTL ) mat_forcedynamic.SetValue( 1 );
        if ( !options.emulateGL && !out.m_SupportsShaderModel_3_0 )
        {
            mat_slopescaledepthbias_shadowmap.SetValue( 5.9f );
            mat_depthbias_shadowmap.SetValue( 0.003f );
        }
        auto *cfg = SupportConfig();
        DX11::ApplyAdapterLevels( cfg, out );
        DX11::ApplyHardwareOverrides( cfg, out, out.m_nMaxDXSupportLevel );
        if ( const char *shader = CommandLine()->ParmValue( "-shader" ) )
            V_strncpy( out.m_pShaderDLL, shader, sizeof( out.m_pShaderDLL ) );
        return true;
    }
    void EnsureProfiles() const
    {
        if ( !m_profiles.Count() )
        {
            m_profiles.SetCount( DX11::AdapterCount() );
            FOR_EACH_VEC( m_profiles, i )
            {
                m_profiles[i] = {};
                if ( !BuildProfile( i, m_profiles[i] ) )
                    Warning( "DX11: adapter %d cannot provide a material profile.\n", i );
            }
        }
    }
    const HardwareCaps_t *AdapterProfile( int index ) const
    {
        EnsureProfiles();
        if ( !m_profiles.IsValidIndex( index ) || !m_profiles[index].m_bDeviceOk ) return nullptr;
        return &m_profiles[index];
    }
    mutable CUtlVector<HardwareCaps_t> m_profiles;
    bool Recommend( int adapter, KeyValues *keys, bool video ) const
    {
        if ( !m_factory || !keys || adapter < 0 || adapter >= GetAdapterCount() ) return false;
        MaterialAdapterInfo_t gpu{};
        GetAdapterInfo( adapter, gpu );
        ShaderDisplayMode_t desktop;
        GetCurrentModeInfo( &desktop, adapter );
        if ( !gpu.m_nMaxDXSupportLevel || !desktop.m_nWidth || !desktop.m_nHeight ) return false;
        VidMatConfigData_t data{};
        V_strcpy( data.szFileName, video ? "cfg\\moddefaults.txt" : "..\\bin\\dxsupport.cfg" );
        V_strcpy( data.szPathID, video ? "MOD" : "GAME" );
        data.pConfigKeys = keys;
        data.nVendorID = gpu.m_VendorID;
        data.nDeviceID = gpu.m_DeviceID;
        MEMORYSTATUS memory{};
        GlobalMemoryStatus( &memory );
        data.nSystemMemory = unsigned( memory.dwTotalPhys / ( 1024 * 1024 ) );
        data.nVideoMemory = GetVidMemBytes() / ( 1024 * 1024 );
        data.bIsVideo = video;
        data.nDXLevel = g_pHardwareConfig->GetMaxDXSupportLevel();
        if ( !DX11::DesktopSize( adapter, data.nPhysicalScreenWidth, data.nPhysicalScreenHeight ) ) return false;
        data.displayModes.SetCount( GetModeCount( adapter ) );
        FOR_EACH_VEC( data.displayModes, i ) GetModeInfo( &data.displayModes[i], adapter, i );
        // The DX9 wrapper updates video convars even when defaults were absent.
        RecommendedConfig( data );
        if ( video ) UpdateVideoConfigConVars( keys );
        return true;
    }
    mutable KeyValues *m_support = nullptr;
    static int Enumerate( int adapter, int selected, ShaderDisplayMode_t *out )
    {
        wchar_t name[CCHDEVICENAME]{};
        if ( !DX11::GetDisplayName( adapter, name, ARRAYSIZE( name ) ) ) return 0;
        int count = 0;
        for ( DWORD i = selected == -2 ? ENUM_CURRENT_SETTINGS : 0; ; ++i )
        {
            DEVMODEW mode{};
            mode.dmSize = sizeof( mode );
            if ( !EnumDisplaySettingsW( name, i, &mode ) ) return out ? 0 : count;
            if ( selected != -2 )
            {
                if ( mode.dmBitsPerPel != 32 ) continue;
                ++count;
                if ( !out || count - 1 != selected ) continue;
            }
            out->m_nWidth = mode.dmPelsWidth;
            out->m_nHeight = mode.dmPelsHeight;
            out->m_Format = IMAGE_FORMAT_BGRX8888;
            out->m_nRefreshRateNumerator = mode.dmDisplayFrequency;
            out->m_nRefreshRateDenominator = 1;
            return 1;
        }
    }
    CreateInterfaceFn m_factory = nullptr;
    int m_adapter = -1;
    CUtlVector<ShaderModeChangeCallbackFunc_t> m_callbacks;
};
NativeDeviceManager s_manager;
}
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( NativeDeviceManager, IShaderDeviceMgr, SHADER_DEVICE_MGR_INTERFACE_VERSION, s_manager )

namespace DX11
{
void NativeDeviceBase::Post( uint32 event ) { g_pShaderUtil->OnThreadEvent( event ); }
void NativeDeviceBase::DrainSync() { DrainFrameSync(); }
void NativeDeviceBase::ReleaseMaterials( int flags ) { g_pShaderUtil->ReleaseShaderObjects( flags ); }
void NativeDeviceBase::ReleaseTargets( bool managed )
{
    ReleaseInternalTargets( managed );
    EvictManagedResourcesInternal();
}
bool NativeDeviceBase::RestoreTargetsAndSync() { return RestoreDefaultTargetsAndSync(); }
void NativeDeviceBase::RestoreMaterials() { g_pShaderUtil->RestoreShaderObjects( ModeFactory ); }
bool NativeDeviceBase::IsUsingGraphics() const { return Device() != nullptr || m_transition.UsingGraphics(); }
void NativeDeviceBase::ForceHardwareSync()
{
    if ( !IsDeactivated() ) DX11::ForceHardwareSync( *this );
}

bool NativeDeviceBase::SetMode( void *window, int adapter, const ShaderDeviceInfo_t &mode )
{
    return s_manager.ChangeMode( window, adapter, mode, false ) != nullptr;
}

bool NativeDeviceBase::ReleaseForReplacement()
{
    if ( ( m_resuming || m_resizeRetry ) && m_resources.CanResize() )
    {
        m_resizeRetry = false;
        return true;
    }
    if ( m_resources.Deactivated() || m_resources.PendingRelease() ) return false;
    ReleaseResources( true );
    return m_resources.FullyReleased();
}

void NativeDeviceBase::CloseDevice()
{
    ResetCommands();
    m_material = nullptr;
    DestroyVertexBuffers();
    if ( m_apiStarted ) OnDeviceShutdown();
    m_apiStarted = false;
    m_fullScreen = INVALID_SHADERAPI_TEXTURE_HANDLE;
    DX11::Shutdown();
    m_format = IMAGE_FORMAT_UNKNOWN;
}

void NativeDeviceBase::ShutdownMode()
{
    CloseDevice();
    m_resources.Shutdown();
    m_transition = {};
    m_mode = {};
    m_suspension.Shutdown();
    m_modePending = m_otherApp = m_minimized = m_resuming = m_reportedPartialLoss = false;
    m_windowWidth = m_windowHeight = 0;
    m_resizing = m_resizeRetry = false;
    m_window = nullptr;
    m_adapter = -1;
}

bool NativeDeviceBase::StartDevice()
{
    m_apiStarted = true; // OnDeviceShutdown must unwind partial initialization as well.
    return OnDeviceInit();
}

bool NativeDeviceBase::ApplyMode( void *window, int adapter, const ShaderDeviceInfo_t &mode, bool managerEntry )
{
    if ( !OnOwnerThread() || m_suspension.Active() || m_resizing || m_resources.PendingRelease() ||
         ( m_resources.Deactivated() && !m_transition.PendingRestore() && !m_resizeRetry && !m_resuming ) ) return false;
    const bool release = managerEntry ? g_pShaderDevice != nullptr : Device() != nullptr;
    return m_transition.Apply( *this, release, [&] {
        const auto &display = mode.m_DisplayMode;
        PublishDisplayConditions( display );
        if ( !DX11::Init( window, adapter, mode ) ) return false;
        g_pShaderDevice = &DeviceInterface();
        m_window = window;
        GetWindowSize( m_windowWidth, m_windowHeight );
        m_adapter = adapter;
        m_mode = mode;
        m_format = WindowFormat( display.m_Format );
        s_manager.PublishCaps( adapter, mode );
        return true;
    } );
}
bool NativeDeviceBase::IsDeactivated() const
{
    return m_suspension.Active() || m_resources.Deactivated() || !Ready();
}

void NativeDeviceBase::GetWindowSize( int &width, int &height ) const
{
    width = height = 0;
    const auto window = static_cast<HWND>( m_window );
    RECT rect{};
    if ( window && !m_minimized && !IsIconic( window ) && GetClientRect( window, &rect ) )
    {
        width = rect.right - rect.left;
        height = rect.bottom - rect.top;
    }
}

void NativeDeviceBase::ChangeVideoMode( const ShaderDeviceInfo_t &mode )
{
    if ( !SupportedMode( mode, false ) )
    {
        Warning( "DX11: unsupported deferred video mode.\n" );
        return;
    }
    m_windowWidth = mode.m_DisplayMode.m_nWidth;
    m_windowHeight = mode.m_DisplayMode.m_nHeight;
    m_pendingMode = mode;
    NormalizeSamples( m_adapter, m_pendingMode );
    m_modePending = true;
}

void NativeDeviceBase::OtherAppInitializing( bool active )
{
    if ( !OnOwnerThread() )
    {
        Post( active ? SHADER_THREAD_OTHER_APP_START : SHADER_THREAD_OTHER_APP_END );
        return;
    }
    m_otherApp = active;
    CheckDeviceLost();
}

void NativeDeviceBase::Suspend( bool managed )
{
    if ( !g_pShaderUtil->InEditorMode() ) g_pShaderUtil->UncacheUnusedMaterials( true );
    if ( !m_resizeRetry ) ReleaseResources( managed );
}

bool NativeDeviceBase::CanResume() const
{
    return OnOwnerThread() && m_resources.CanResume();
}

bool NativeDeviceBase::Resume( bool replace )
{
    if ( !replace && m_resizeRetry ) return true; // The pending resize owns this release.
    if ( !replace ) return m_resources.Acquire( *this, true, true );
    if ( !m_resources.CompleteManagedRelease( [] { return s_manager.CompleteManagedRelease(); } ) )
    {
        if ( !m_reportedPartialLoss )
            Warning( "DX11: device removed during partial release, managed textures still require full release.\n" );
        m_reportedPartialLoss = true;
        return false;
    }
    m_resuming = true;
    const bool ok = SetMode( m_window, m_adapter, m_mode );
    m_resuming = false;
    return ok;
}

void NativeDeviceBase::CheckDeviceLost()
{
    if ( !m_window || m_transition.Busy() || m_resizing || ( !Device() && !m_suspension.Active() ) ) return;
    m_minimized = IsIconic( static_cast<HWND>( m_window ) ) != FALSE;
    const bool failed = DeviceFailed();
    const bool waitForFocus = !m_mode.m_bWindowed && ( failed || !Device() ) && GetForegroundWindow() != m_window;
    m_suspension.Check( *this, m_minimized || waitForFocus, m_otherApp, failed,
                        g_pShaderUtil->GetThreadMode() == MATERIAL_QUEUED_THREADED );
    if ( m_modePending && OnOwnerThread() && !m_resources.PendingRelease() &&
         ( !IsDeactivated() || ( m_resizeRetry && !m_suspension.Active() && m_resources.CanResize() ) ) )
    {
        if ( !g_pShaderUtil->InEditorMode() ) g_pShaderUtil->UncacheUnusedMaterials( true );
        const auto requested = m_pendingMode;
        m_modePending = false;
        if ( !ResizeWindow( requested ) && !requested.m_bResizing )
        {
            // Keep a newer request made by a callback. Retry only a reset that
            // already owns the release, never loop on unsupported input.
            if ( m_resizeRetry && !m_modePending ) m_modePending = true;
            Warning( "DX11: deferred video mode change failed (%dx%d).\n",
                     requested.m_DisplayMode.m_nWidth, requested.m_DisplayMode.m_nHeight );
        }
    }
}

void NativeDeviceBase::HandleDeviceLost() { CheckDeviceLost(); }

void NativeDeviceBase::Present()
{
    if ( !Device() )
    {
        CheckDeviceLost();
        return;
    }
    OnPresent();
    const bool mainThread = ThreadInMainThread();
    const bool active = !IsDeactivated();
    if ( !mainThread ) CheckDeviceLost();
    if ( active && !IsDeactivated() && !IsIconic( static_cast<HWND>( m_window ) ) ) DX11::Present();
    DiscardVertexBuffers();
    if ( mainThread ) CheckDeviceLost();
    if ( !IsDeactivated() && ( g_pShaderUtil->GetConfig().bMeasureFillRate || g_pShaderUtil->GetConfig().bVisualizeFillRate ) )
        ClearBuffers( true, true, true, -1, -1 );
}
void NativeDeviceBase::GetBackBufferDimensions( int &width, int &height ) const
{
    width = Width();
    height = Height();
}

bool NativeDeviceBase::ResizeWindow( const ShaderDeviceInfo_t &mode )
{
    const auto &display = mode.m_DisplayMode;
    if ( !OnOwnerThread() || m_suspension.Active() || m_transition.Busy() || !Device() || !SupportedMode( mode, false ) ||
         m_resources.PendingRelease() || ( m_resources.Deactivated() && !( m_resizeRetry && m_resources.CanResize() ) ) ||
         m_resizing ) return false;
    m_resizing = true;
    // SetPresentParameters(..., true) changes KeyValues symbols only. The old
    // dimensions are still visible to callbacks until ResizeBuffers succeeds.
    PublishDisplayConditions( display );
    s_manager.InvokeModeChangeCallbacks();
    if ( !m_resources.Deactivated() && !m_resources.PendingRelease() )
    {
        ReleaseResources();
        m_resizeRetry = true;
    }
    bool restored = false;
    if ( m_resizeRetry && m_resources.CanResize() )
    {
        PublishDisplayConditions( display );
        if ( DX11::Resize( mode ) )
        {
            // Restore callbacks query IsAAEnabled to choose separate depth
            // buffers for single-sample render targets.
            m_mode = mode;
            m_format = WindowFormat( display.m_Format );
            restored = m_resources.Acquire( *this, true, true );
        }
    }
    if ( restored ) m_resizeRetry = false;
    m_resizing = false;
    return restored;
}

void NativeDeviceBase::HandleThreadEvent( uint32 event )
{
    Assert( OnOwnerThread() );
    switch ( event )
    {
    case SHADER_THREAD_RELEASE_RESOURCES: m_resources.DispatchRelease( *this ); break;
    case SHADER_THREAD_ACQUIRE_RESOURCES: ReacquireResources(); break;
    case SHADER_THREAD_RESET_RENDER_STATE: ResetState(); break;
    case SHADER_THREAD_EVICT_RESOURCES: EvictManagedResourcesInternal(); break;
    case SHADER_THREAD_OTHER_APP_START: OtherAppInitializing( true ); break;
    case SHADER_THREAD_OTHER_APP_END: OtherAppInitializing( false ); break;
    }
}
}
