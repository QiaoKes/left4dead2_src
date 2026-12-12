// DX11 presentation backend. The preview stops before mesh submission. Reuse
// the no-draw contracts until each rendering subsystem has a native path.
#include "dx11_backend.h"
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#define SHADERAPI_EMPTY_BASE_ONLY
#include "../shaderapiempty/shaderapiempty.cpp"
#undef SHADERAPI_EMPTY_BASE_ONLY

namespace
{
int s_adapter = 0;
CUtlVector<ShaderModeChangeCallbackFunc_t> s_modeCallbacks;
ShaderViewport_t s_viewport;
int s_width, s_height;

void UpdateSurfaceSize()
{
    s_width = DX11::Width();
    s_height = DX11::Height();
    s_viewport.Init( 0, 0, s_width, s_height );
}

void NotifyModeChanged()
{
    UpdateSurfaceSize();
    FOR_EACH_VEC( s_modeCallbacks, i )
        s_modeCallbacks[i]();
}

class CShaderDeviceDX11 final : public CShaderDeviceEmpty
{
public:
    int GetCurrentAdapter() const override { return s_adapter; }
    bool IsUsingGraphics() const override { return DX11::Ready(); }
    ImageFormat GetBackBufferFormat() const override { return IMAGE_FORMAT_BGRA8888; }
    int StencilBufferBits() const override { return 8; }

    void GetBackBufferDimensions( int &width, int &height ) const override
    {
        width = DX11::Width();
        height = DX11::Height();
    }

    void GetWindowSize( int &width, int &height ) const override
    {
        GetBackBufferDimensions( width, height );
    }

    void SpewDriverInfo() const override
    {
        DX11::AdapterInfo info{};
        if ( DX11::GetAdapterInfo( s_adapter, info ) )
            Msg( "shaderapidx11.dll: adapter %d %s (%04x:%04x), %llu MiB, driver %llu\n",
                 s_adapter, info.name, info.vendorId, info.deviceId, info.videoMemory >> 20,
                 info.driverVersion );
    }

    void Present() override
    {
        if ( !DX11::Present() )
            Error( "DX11 Present failed. See the preceding device diagnostics.\n" );
        // A user-resized HWND already has the right size. Mode callbacks
        // would reset it to the last requested video configuration.
        if ( s_width != DX11::Width() || s_height != DX11::Height() )
            UpdateSurfaceSize();
    }
};

CShaderDeviceDX11 s_device;

class CShaderDeviceMgrDX11 final : public CShaderDeviceMgrEmpty
{
public:
    void *QueryInterface( const char *name ) override
    {
        return Sys_GetFactoryThis()( name, nullptr );
    }

    InitReturnVal_t Init() override
    {
        if ( GetAdapterCount() > 0 )
            return INIT_OK;
        Warning( "DX11: no hardware adapters available.\n" );
        return INIT_FAILED;
    }

    void Shutdown() override
    {
        DX11::Shutdown();
        s_modeCallbacks.Purge();
        s_modes.Purge();
        s_modesAdapter = -1;
    }

    int GetAdapterCount() const override { return DX11::AdapterCount(); }

    bool SetAdapter( int adapter, int ) override
    {
        if ( adapter < 0 || adapter >= GetAdapterCount() )
            return false;
        s_adapter = adapter;
        return true;
    }

    void GetAdapterInfo( int adapter, MaterialAdapterInfo_t &info ) const override
    {
        info = {};
        DX11::AdapterInfo gpu{};
        if ( !DX11::GetAdapterInfo( adapter, gpu ) )
            return;
        V_strncpy( info.m_pDriverName, gpu.name, sizeof( info.m_pDriverName ) );
        info.m_VendorID = gpu.vendorId;
        info.m_DeviceID = gpu.deviceId;
        info.m_SubSysID = gpu.subSysId;
        info.m_Revision = gpu.revision;
        info.m_nDriverVersionHigh = static_cast<unsigned>( gpu.driverVersion >> 32 );
        info.m_nDriverVersionLow = static_cast<unsigned>( gpu.driverVersion );
        // Source's material support level controls stdshader_dx9 loading.
        info.m_nMinDXSupportLevel = info.m_nDXSupportLevel = info.m_nMaxDXSupportLevel = 90;
    }

    bool GetRecommendedVideoConfig( int adapter, KeyValues *config ) override
    {
        if ( !config )
            return false;
        ShaderDisplayMode_t mode;
        GetCurrentModeInfo( &mode, adapter );
        config->SetInt( "setting.defaultres", mode.m_nWidth );
        config->SetInt( "setting.defaultresheight", mode.m_nHeight );
        return true;
    }

    int GetModeCount( int adapter ) const override
    {
        if ( s_modesAdapter != adapter )
        {
            s_modes.Purge();
            s_modesAdapter = adapter;
            ShaderDisplayMode_t mode;
            wchar_t name[CCHDEVICENAME]{};
            const bool known = DX11::GetDisplayName( adapter, name, ARRAYSIZE( name ) );
            for ( DWORD index = 0; ReadMode( known ? name : nullptr, index, mode ); ++index )
                s_modes.AddToTail( mode );
        }
        return s_modes.Count();
    }

    void GetModeInfo( ShaderDisplayMode_t *mode, int adapter, int index ) const override
    {
        if ( index >= 0 && index < GetModeCount( adapter ) )
            *mode = s_modes[index];
        else
            GetCurrentModeInfo( mode, adapter );
    }

    void GetCurrentModeInfo( ShaderDisplayMode_t *mode, int adapter ) const override
    {
        wchar_t name[CCHDEVICENAME]{};
        const bool known = DX11::GetDisplayName( adapter, name, ARRAYSIZE( name ) );
        if ( !ReadMode( known ? name : nullptr, ENUM_CURRENT_SETTINGS, *mode ) )
        {
            *mode = ShaderDisplayMode_t();
            mode->m_nWidth = GetSystemMetrics( SM_CXSCREEN );
            mode->m_nHeight = GetSystemMetrics( SM_CYSCREEN );
            mode->m_Format = IMAGE_FORMAT_BGRA8888;
        }
    }

    CreateInterfaceFn SetMode( void *window, int adapter, const ShaderDeviceInfo_t &info ) override
    {
        const auto &mode = info.m_DisplayMode;
        const bool explicitAdapter = CommandLine()->FindParm( "-adapter" ) || adapter != 0;
        if ( !DX11::Init( window, explicitAdapter ? adapter : -1, mode.m_nWidth, mode.m_nHeight, info.m_bWaitForVSync ) )
            return nullptr;
        s_adapter = DX11::CurrentAdapter();
        UpdateSurfaceSize();
        if ( !DX11::Present() )
        {
            DX11::Shutdown();
            return nullptr;
        }
        UpdateSurfaceSize();
        return Sys_GetFactoryThis();
    }

    void AddModeChangeCallback( ShaderModeChangeCallbackFunc_t callback ) override
    {
        if ( callback && s_modeCallbacks.Find( callback ) == s_modeCallbacks.InvalidIndex() )
            s_modeCallbacks.AddToTail( callback );
    }

    void RemoveModeChangeCallback( ShaderModeChangeCallbackFunc_t callback ) override
    {
        s_modeCallbacks.FindAndRemove( callback );
    }

private:
    static bool ReadMode( const wchar_t *name, DWORD index, ShaderDisplayMode_t &mode )
    {
        DEVMODEW display{};
        display.dmSize = sizeof( display );
        if ( !EnumDisplaySettingsW( name, index, &display ) )
            return false;
        mode.m_nWidth = display.dmPelsWidth;
        mode.m_nHeight = display.dmPelsHeight;
        mode.m_nRefreshRateNumerator = display.dmDisplayFrequency;
        mode.m_nRefreshRateDenominator = 1;
        mode.m_Format = IMAGE_FORMAT_BGRA8888;
        return true;
    }

    mutable int s_modesAdapter = -1;
    mutable CUtlVector<ShaderDisplayMode_t> s_modes;
};

CShaderDeviceMgrDX11 s_manager;

class CShaderAPIDX11 final : public CShaderAPIEmpty
{
public:
    bool SetMode( void *window, int adapter, const ShaderDeviceInfo_t &info ) override
    {
        return s_manager.SetMode( window, adapter, info ) != nullptr;
    }

    void ChangeVideoMode( const ShaderDeviceInfo_t &info ) override
    {
        if ( !DX11::Ready() )
            return;
        const auto &mode = info.m_DisplayMode;
        if ( mode.m_nWidth && mode.m_nHeight && !DX11::Resize( mode.m_nWidth, mode.m_nHeight ) )
            Error( "DX11: failed to resize the back buffer.\n" );
        NotifyModeChanged();
    }

    void GetBackBufferDimensions( int &width, int &height ) const override
    {
        s_device.GetBackBufferDimensions( width, height );
    }

    void GetCurrentRenderTargetDimensions( int &width, int &height ) const override
    {
        GetBackBufferDimensions( width, height );
    }

    void GetCurrentViewport( int &x, int &y, int &width, int &height ) const override
    {
        x = s_viewport.m_nTopLeftX;
        y = s_viewport.m_nTopLeftY;
        width = s_viewport.m_nWidth;
        height = s_viewport.m_nHeight;
    }

    int GetViewports( ShaderViewport_t *out, int count ) const override
    {
        if ( out && count > 0 )
            *out = s_viewport;
        return 1;
    }

    void SetViewports( int count, const ShaderViewport_t *viewports ) override
    {
        if ( !DX11::Ready() || !viewports || count != 1 )
            return;
        s_viewport = viewports[0];
        DX11::SetViewport( s_viewport.m_nTopLeftX, s_viewport.m_nTopLeftY, s_viewport.m_nWidth,
                           s_viewport.m_nHeight, s_viewport.m_flMinZ, s_viewport.m_flMaxZ );
    }

    void ClearColor3ub( unsigned char r, unsigned char g, unsigned char b ) override
    {
        ClearColor4ub( r, g, b, 255 );
    }

    void ClearColor4ub( unsigned char r, unsigned char g, unsigned char b, unsigned char a ) override
    {
        rgba[0] = r / 255.f;
        rgba[1] = g / 255.f;
        rgba[2] = b / 255.f;
        rgba[3] = a / 255.f;
    }

    void ClearBuffers( bool color, bool depth, bool stencil, int, int ) override
    {
        if ( DX11::Ready() )
            DX11::Clear( color, depth, stencil, rgba );
    }

    int StencilBufferBits() const override { return 8; }
    int GetFrameBufferColorDepth() const override { return 32; }
    const char *GetShaderDLLName() const override { return "DEFAULT"; }

    int TextureMemorySize() const override
    {
        DX11::AdapterInfo gpu{};
        if ( !DX11::GetAdapterInfo( s_adapter, gpu ) )
            return 0;
        // The legacy interface reports bytes in a signed int.
        return gpu.videoMemory > INT_MAX ? INT_MAX : static_cast<int>( gpu.videoMemory );
    }

private:
    float rgba[4] = { 0, 0, 0, 1 };
};

CShaderAPIDX11 s_api;
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderDeviceMgrDX11, IShaderDeviceMgr, SHADER_DEVICE_MGR_INTERFACE_VERSION, s_manager )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderDeviceDX11, IShaderDevice, SHADER_DEVICE_INTERFACE_VERSION, s_device )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IShaderAPI, SHADERAPI_INTERFACE_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IMaterialSystemHardwareConfig, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IDebugTextureInfo, DEBUG_TEXTURE_INFO_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderShadowEmpty, IShaderShadow, SHADERSHADOW_INTERFACE_VERSION, g_ShaderShadow )

// The engine queries this marker before entering the presentation-only loop.
static void *GetPreviewDevice() { return static_cast<IShaderDevice *>( &s_device ); }
EXPOSE_INTERFACE_FN( GetPreviewDevice, ShaderFirstFramePreview, "ShaderFirstFramePreview001" )
