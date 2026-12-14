// DX11 presentation, VGUI and initial scene submission. The empty base
// supplies the remaining legacy contracts until their native paths exist.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "const.h"
#include "dx11_backend.h"
#include "dx11_order.h"
#include "dx11_scene.h"
#include "dx11_timing.h"
#include "dx11_unlit.h"
#include "dx11_post.h"
#include "dx11_mesh.h"
#include "dx11_world.h"
#include "dx11_world_probes.h"
#include "shaderapi/idynamiclightmap.h"
#include "dx11_model.h"
#include "materialsystem/dx11_quality.h"
#include "texture_group_names.h"
#include "mathlib/vector4d.h"
#include "../../common/infectedwoundrenderdata.h"
#include "dx11_texture.h"
#include "mathlib/vmatrix.h"
#include "materialsystem/imaterialvar.h"
#include "itextureinternal.h"
#include "vtf/vtf.h"
#include "pixelwriter.h"
#include "tier0/icommandline.h"
#include "tier1/KeyValues.h"
#include "tier1/utlstring.h"
#define SHADERAPI_EMPTY_BASE_ONLY
#include "../shaderapiempty/shaderapiempty.cpp"
#undef SHADERAPI_EMPTY_BASE_ONLY

namespace
{
DX11::WorldProbes s_worldProbes;
int s_adapter = 0;
CUtlVector<ShaderModeChangeCallbackFunc_t> s_modeCallbacks;
ShaderViewport_t s_viewport;
int s_width, s_height;
#include "ui_state.inl"
#include "environment.inl"
#include "ui_texture.inl"
ShaderAPITextureHandle_t s_lookupHandle = INVALID_SHADERAPI_TEXTURE_HANDLE;
IMaterialVar *UIParameter( IMaterial *material, const char *name );
const DX11::Texture *UITextureParameter( IMaterial *material, IMaterialVar *base, const char *frameName );
bool UIProcessPost( IMaterial *material )
{
    auto value = [material]( const char *name, float fallback = 0.f ) {
        bool found = false;
        auto *v = material->FindVar( name, &found, false );
        return found && v->IsDefined() ? v->GetFloatValue() : fallback;
    };
    const char *name = material->GetName();
    if ( !V_strnicmp( name, "dev/glow_", 9 ) || !V_stricmp( name, "dev/halo_add_to_screen" ) )
    {
        using Pass = DX11::GlowPass;
        Pass pass;
        if ( !V_stricmp( name, "dev/glow_downsample" ) ) pass = Pass::Downsample;
        else if ( !V_stricmp( name, "dev/glow_blur_x" ) ) pass = Pass::Horizontal;
        else if ( !V_stricmp( name, "dev/glow_blur_y" ) ) pass = Pass::Vertical;
        else if ( !V_stricmp( name, "dev/halo_add_to_screen" ) ) pass = Pass::Composite;
        else return false;
        const auto *source = UITextureParameter( material, UIParameter( material, "$basetexture" ), "$frame" );
        const float scale = pass == Pass::Composite ? value( "$c0_x", 1 ) :
                            pass == Pass::Vertical ? value( "$bloomamount", 1 ) : 1;
        const float exponent = pass == Pass::Composite ? value( "$c0_y", 0.8f ) : value( "$bloomexp", 1 );
        const bool ok = source && DX11::DrawGlow( *source, pass, scale, exponent );
        static bool logged[4][2]{};
        if ( !logged[int( pass )][ok] )
        {
            Msg( "DX11: glow pass %s submitted=%d\n", name, ok );
            logged[int( pass )][ok] = true;
        }
        return true;
    }
    if ( !V_stricmp( material->GetName(), "dev/lumcompare" ) )
    {
        if ( DX11::IsMainTarget() && ( DX11Quality::Parity() || !CommandLine()->FindParm( "-dx11nopost" ) ) )
        {
            static ConVarRef width( "mat_exposure_center_region_x", true );
            static ConVarRef height( "mat_exposure_center_region_y", true );
            DX11::MeasureLuminance( value( "$c0_x" ), value( "$c0_y", 1.f ),
                width.IsValid() ? width.GetFloat() : 0.9f, height.IsValid() ? height.GetFloat() : 0.85f );
        }
        return true;
    }
    if ( !V_stricmp( material->GetName(), "dev/blurfiltery_nohdr_clear" ) )
    {
        // Source draws Boomer particles into SmallFB0 immediately after this
        // pass. DX11 computes its blurred luminance separately at resolve.
        constexpr float neutral[4]{ 0.5f, 0.5f, 0, 0 };
        if ( !DX11::IsMainTarget() )
            DX11::Clear( true, false, false, neutral );
        return true;
    }
    if ( !V_stricmp( material->GetShaderName(), "MotionBlur_dx9" ) )
    {
        if ( DX11::IsMainTarget() && ( DX11Quality::Parity() || !CommandLine()->FindParm( "-dx11nopost" ) ) )
        {
            auto *motion = UIParameter( material, "$motionblurinternal" );
            auto *viewport = UIParameter( material, "$motionblurviewportinternal" );
            static ConVarRef limit( "mat_motion_blur_percent_of_screen_max", true );
            if ( motion && viewport && motion->GetType() == MATERIAL_VAR_TYPE_VECTOR &&
                 viewport->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                DX11::SetMotionBlur( motion->GetVecValue(), viewport->GetVecValue(),
                                     limit.IsValid() ? limit.GetFloat() * 0.01f : 0.04f );
        }
        return true;
    }
    if ( V_stricmp( material->GetShaderName(), "Engine_Post_dx9" ) )
        return false;
    if ( !DX11::IsMainTarget() )
        return true;
    bool found = false;
    auto *enable = material->FindVar( "$bloomenable", &found, false );
    const bool bloom = !found || enable->GetIntValue() != 0;
    auto *scale = material->FindVar( "$bloomamount", &found, false );
    // TERROR uses the original bloom texture for the Boomer overlay.
    // Only override its disabled bloom for an explicit developer comparison.
    const float materialAmount = bloom ? ( found ? scale->GetFloatValue() : 1.f ) : 0.f;
    const float amount = clamp( DX11Quality::Parity() ? materialAmount : CommandLine()->ParmValue( "-dx11bloom", materialAmount ), 0.f, 8.f );
    const bool effects = ( DX11Quality::Parity() || !CommandLine()->FindParm( "-dx11nopost" ) );
    DX11::PostParams params{};
    if ( effects && value( "$vomitenable" ) )
    {
        auto *buffer = UITextureParameter( material, UIParameter( material, "$basetexture" ), "$frame" );
        if ( buffer && buffer->Target() )
        {
            params.vomit = buffer;
            static bool reported = false;
            if ( !reported ) { Msg( "DX11: Boomer overlay bound\n" ); reported = true; }
            auto *first = UIParameter( material, "$vomitcolor1" );
            auto *second = UIParameter( material, "$vomitcolor2" );
            if ( first && first->GetType() == MATERIAL_VAR_TYPE_VECTOR ) first->GetVecValue( params.vomitColor1, 3 );
            if ( second && second->GetType() == MATERIAL_VAR_TYPE_VECTOR ) second->GetVecValue( params.vomitColor2, 3 );
            params.vomitColor1[3] = value( "$vomitrefractscale", 0.15f );
        }
    }
    if ( effects && value( "$allowlocalcontrast", 1 ) && value( "$localcontrastenable" ) )
    {
        params.contrast[0] = value( "$localcontrastscale", 1 );
        params.contrast[1] = value( "$localcontrastedgescale" );
        params.contrast[2] = value( "$localcontrastvignettestart", 0.7f );
        params.contrast[3] = value( "$localcontrastvignetteend", 1 );
        if ( value( "$blurredvignetteenable" ) )
            params.blurredVignette = value( "$blurredvignettescale" );
    }
    if ( effects && value( "$allowvignette", 1 ) && value( "$vignetteenable" ) )
    {
        params.vignette = UITextureParameter( material, UIParameter( material, "$internal_vignettetexture" ), "$frame" );
        params.topVignette = value( "$topvignettescale", 1 );
    }
    if ( effects && value( "$allownoise", 1 ) && value( "$noiseenable" ) )
    {
        params.noise = UITextureParameter( material, UIParameter( material, "$noisetexture" ), "$frame" );
        params.grain = value( "$noisescale", 1 );
        static ConVarRef grain( "mat_grain_scale_override", true );
        if ( grain.IsValid() && grain.GetFloat() != -1 )
            params.grain *= grain.GetFloat();
        // A/B captures must share the same noise floor even when a map
        // reapplies its video settings. Keep every other post effect intact.
        static const bool captureWithoutGrain = !DX11Quality::Parity() && CommandLine()->FindParm( "-dx11testnograin" ) &&
            CommandLine()->FindParm( "-localbaseline" ) && CommandLine()->FindParm( "-insecure" ) &&
            CommandLine()->FindParm( "-testscript" );
        if ( captureWithoutGrain )
        {
            static const bool announced = [] { Msg( "DX11_TEST_NOGRAIN active\n" ); return true; }();
            (void)announced;
            params.grain = 0;
        }
    }
    const int mode = static_cast<int>( value( "$fade" ) );
    auto *fade = material->FindVar( "$fadecolor", &found, false );
    if ( mode && found && fade->GetType() == MATERIAL_VAR_TYPE_VECTOR )
        fade->GetVecValue( params.fade, 4 );
    params.modulate = mode == 2;
    params.fadeBlack = value( "$fadetoblackscale" );
    const bool desaturate = value( "$desaturateenable" ) != 0;
    if ( desaturate )
        params.desaturation = value( "$desaturation" );
    ShaderColorCorrectionInfo_t info{};
    if ( effects && !desaturate && g_pShaderUtil )
        g_pShaderUtil->GetCurrentColorCorrection( &info );
    if ( info.m_bIsEnabled )
    {
        for ( int i = 0; i < MIN( info.m_nLookupCount, 4 ); ++i )
        {
            s_lookupHandle = INVALID_SHADERAPI_TEXTURE_HANDLE;
            g_pShaderUtil->BindStandardTexture( SHADER_SAMPLER7,
                static_cast<StandardTextureId_t>( TEXTURE_COLOR_CORRECTION_VOLUME_0 + i ) );
            const auto *record = UIRecord( s_lookupHandle );
            if ( record && record->correction.slices == ~0u )
            {
                params.lookups[i] = record->correction.view;
                params.weights[i] = info.m_pLookupWeights[i];
            }
        }
    }
    DX11::SetPostParams( params );
    if ( !DX11::FinishScene( effects, amount ) )
        Error( "DX11: scene resolve failed.\n" );
    static bool reported = false;
    static bool reportedBloom = false;
    if ( !reported || ( effects && amount > 0 && !reportedBloom ) )
    {
        reportedBloom = effects && amount > 0;
        Msg( "DX11: FP16 scene resolved before HUD, effects=%d bloom=%f\n", effects, amount );
        reported = true;
    }
    return true;
}
#include "ui_submit.inl"
#include "ui_mesh.inl"
#include "pbr_material.inl"
#include "scene_submit.inl"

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
    IMesh *CreateStaticMesh( VertexFormat_t format, const char *group, IMaterial *material, VertexStreamSpec_t * ) override
    {
        return UICreateStaticMesh( format, group, material );
    }
    void DestroyStaticMesh( IMesh *mesh ) override { UIDestroyStaticMesh( mesh ); }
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
        s_fog = {};
        ApplyStencil( {} );
        s_lightmap = s_localEnvCube = s_lookupHandle = INVALID_SHADERAPI_TEXTURE_HANDLE;
        UIReleaseTextures();
        UIReleaseMeshResources();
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
        if ( DX11::Ready() )
        {
            s_fog = {};
            ApplyStencil( {} );
            s_lightmap = s_localEnvCube = s_lookupHandle = INVALID_SHADERAPI_TEXTURE_HANDLE;
            UIReleaseTextures();
            UIReleaseMeshResources();
        }
        const bool explicitAdapter = CommandLine()->FindParm( "-adapter" ) || adapter != 0;
        const bool vsync = CommandLine()->ParmValue( "-mat_vsync", int( info.m_bWaitForVSync ) ) != 0;
        if ( !DX11::Init( window, explicitAdapter ? adapter : -1, mode.m_nWidth, mode.m_nHeight, vsync ) )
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
    void SetPIXMarker( uint32 color, const char *name ) override
    {
        DX11::OrderMarker( color, name );
        if ( DX11Quality::SceneEnabled() )
            DX11::SceneMarker( color, name, s_uiTransform.current[MATERIAL_VIEW], s_uiTransform.current[MATERIAL_PROJECTION] );
    }
#include "ui_state_api.inl"
#include "scene_api.inl"
#include "environment_api.inl"
#include "post_api.inl"
#include "ui_texture_api.inl"

    int GetCurrentDynamicVBSize() override { return m_dynamicVertexBytes; }
    void DestroyVertexBuffers( bool exitingLevel ) override
    {
        // CPU scratch and the streaming GPU buffers grow on demand. This
        // budget only guides batch builders; it is not an allocation limit.
        m_dynamicVertexBytes = exitingLevel ? DYNAMIC_VERTEX_BUFFER_MEMORY_SMALL : DYNAMIC_VERTEX_BUFFER_MEMORY;
    }
    int GetMaxIndicesToRender() override { return INDEX_BUFFER_SIZE; }
    int GetMaxVerticesToRender( IMaterial *material ) override
    {
        const int stride = DynamicVertexBytes( MaterialLayout( material ), material );
        return MIN( 65535, m_dynamicVertexBytes / stride );
    }
    void GetMaxToRender( IMesh *mesh, bool, int *vertices, int *indices ) override
    {
        // Each LockMesh starts at zero, so flushing cannot clear additional room.
        auto *source = dynamic_cast<CUIMesh *>( mesh );
        const int stride = source ? source->SourceVertexBytes() : sizeof( DX11::Vertex );
        *vertices = MIN( 65535, m_dynamicVertexBytes / stride );
        *indices = GetMaxIndicesToRender();
    }

private:
    int m_dynamicVertexBytes = DYNAMIC_VERTEX_BUFFER_MEMORY;
public:
    IMesh *GetDynamicMesh( IMaterial *material, int, bool, IMesh *vertices, IMesh *indices ) override
    {
        return UIGetMesh( material, vertices, indices );
    }

    IMesh *GetDynamicMeshEx( IMaterial *material, VertexFormat_t, int bones, bool buffered,
                             IMesh *vertices, IMesh *indices ) override
    {
        return GetDynamicMesh( material, bones, buffered, vertices, indices );
    }

    void Bind( IMaterial *material ) override { UIBindMaterial( material ); }
    void SetStandardTextureHandle( StandardTextureId_t id, ShaderAPITextureHandle_t handle ) override
    {
        if ( id == TEXTURE_LOCAL_ENV_CUBEMAP )
            s_localEnvCube = handle;
    }
    void BindTexture( Sampler_t sampler, ShaderAPITextureHandle_t handle ) override
    {
        if ( sampler == SHADER_SAMPLER1 )
            s_lightmap = handle;
        else if ( sampler == SHADER_SAMPLER7 )
            s_lookupHandle = handle;
    }
    void SetNumBoneWeights( int weights ) override { s_boneWeights = weights; }
    int GetCurrentNumBones() const override { return s_boneWeights; }
    int MaxVertexShaderBlendMatrices() const override { return DX11::ModelBoneLimit; }
    void LoadBoneMatrix( int index, const float *matrix ) override { DX11::SetModelBone( index, matrix ); }
    void SetLights( int count, const LightDesc_t *lights ) override { DX11::SetModelLights( count, lights ); }
    void SetAmbientLightCube( Vector4D cube[6] ) override { DX11::SetModelAmbient( cube ); }

    void SetRenderTarget( int color, int depth ) override { SetRenderTargetEx( 0, color, depth ); }
    void SetRenderTargetEx( int slot, int color, int depth ) override
    {
        if ( slot || !DX11::Ready() )
            return;
        auto *target = UIRecord( color );
        auto *z = UIRecord( depth );
        if ( target && !target->texture.Target() &&
             !target->texture.CreateTarget( DX11::Device(), target->width, target->height, target->format ) )
            Error( "DX11: unsupported color target %d, format %d.\n", color, target->format );
        if ( target && depth == SHADER_RENDERTARGET_DEPTHBUFFER &&
             ( target->width != DX11::Width() || target->height != DX11::Height() ) )
            z = target;
        if ( z && !z->texture.Depth() && !z->texture.CreateDepth( DX11::Device(), z->width, z->height ) )
            Error( "DX11: cannot create depth target %d.\n", depth );
        DX11::BindTarget( target ? &target->texture : nullptr, z ? &z->texture : nullptr,
                          depth != SHADER_RENDERTARGET_NONE );
        s_target = color;
        s_projectorDepthPass = z && z->format == IMAGE_FORMAT_NV_INTZ;
        DX11::GpuStage( s_projectorDepthPass ? DX11::Stage::Shadow :
                        DX11::IsMainTarget() ? DX11::Stage::Scene : DX11::Stage::Other );
    }

    HDRType_t GetHardwareHDRType() const override { return HDR_TYPE_INTEGER; }
    HDRType_t GetHDRType() const override { return hdr ? HDR_TYPE_INTEGER : HDR_TYPE_NONE; }
    bool GetHDREnabled() const override { return hdr; }
    void SetHDREnabled( bool enabled ) override { hdr = enabled; }
    bool SupportsHDRMode( HDRType_t type ) const override { return type == HDR_TYPE_NONE || type == HDR_TYPE_INTEGER; }

    bool ReadPixelsFromFrontBuffer() const override { return false; }

    void ReadPixels( int x, int y, int w, int h, unsigned char *data, ImageFormat format ) override
    {
        Rect_t src{ x, y, w, h }, dst{ 0, 0, w, h };
        ReadPixels( &src, &dst, data, format, w * ImageLoader::SizeInBytes( format ) );
    }

    void ReadPixels( Rect_t *src, Rect_t *dst, unsigned char *data, ImageFormat format, int stride ) override
    {
        const int w = DX11::Width(), h = DX11::Height();
        if ( !data || !src || !dst || w <= 0 || h <= 0 || src->x < 0 || src->y < 0 ||
             src->width <= 0 || src->height <= 0 || dst->width != src->width || dst->height != src->height ||
             dst->x < 0 || dst->y < 0 || stride <= 0 ) return;
        const int bytes = ImageLoader::SizeInBytes( format );
        if ( bytes <= 0 || dst->x > stride / bytes - dst->width ) return;
        const bool oversized = src->x > w - src->width || src->y > h - src->height;
        // Engine screenshots can retain the configured size after a window resize.
        // Only resample origin-aligned full frame requests. Never clamp arbitrary subrects.
        if ( oversized && ( src->x || src->y || dst->x || dst->y || src->width < w || src->height < h ||
             src->width > 16384 || src->height > 16384 ) ) return;
        CUtlVector<unsigned char> pixels;
        pixels.SetCount( w * h * 4 );
        if ( !DX11::ReadBackBGRA( pixels.Base(), w * 4 ) ) return;
        if ( oversized )
        {
            CUtlVector<unsigned char> row;
            row.SetCount( dst->width * 4 );
            for ( int y = 0; y < dst->height; ++y )
            {
                auto *input = pixels.Base() + ( y * h / dst->height ) * w * 4;
                for ( int x = 0; x < dst->width; ++x )
                    memcpy( row.Base() + 4*x, input + 4*( x * w / dst->width ), 4 );
                ImageLoader::ConvertImageFormat( row.Base(), IMAGE_FORMAT_BGRA8888,
                    data + size_t( y ) * stride, format, dst->width, 1, dst->width * 4, stride );
            }
            return;
        }
        ImageLoader::ConvertImageFormat( pixels.Base() + 4 * ( src->y * w + src->x ), IMAGE_FORMAT_BGRA8888,
            data + size_t( dst->y ) * stride + dst->x * bytes, format, src->width, src->height, w * 4, stride );
    }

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
        if ( auto *target = UIRecord( s_target ) )
        {
            width = target->width;
            height = target->height;
        }
        else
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
        // ClearRenderTargetView receives linear RGB for the sRGB view.
        auto linear = []( unsigned char channel ) {
            const float c = channel / 255.f;
            return c <= 0.04045f ? c / 12.92f : powf( ( c + 0.055f ) / 1.055f, 2.4f );
        };
        rgba[0] = linear( r );
        rgba[1] = linear( g );
        rgba[2] = linear( b );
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
    bool hdr = true;
    int s_target = SHADER_RENDERTARGET_BACKBUFFER;
    float rgba[4] = { 0, 0, 0, 1 };
};

CShaderAPIDX11 s_api;
bool SceneIntegerHDR() { return s_api.GetHDRType() == HDR_TYPE_INTEGER; }
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( DynamicLightmapTextures, IDynamicLightmap, DYNAMIC_LIGHTMAP_TEXTURE_VERSION, s_dynamicLightmaps )
using DX11::WorldProbes;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( WorldProbes, IWorldProbe, WORLD_PROBE_VERSION, s_worldProbes )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderDeviceMgrDX11, IShaderDeviceMgr, SHADER_DEVICE_MGR_INTERFACE_VERSION, s_manager )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderDeviceDX11, IShaderDevice, SHADER_DEVICE_INTERFACE_VERSION, s_device )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IShaderAPI, SHADERAPI_INTERFACE_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IMaterialSystemHardwareConfig, MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderAPIDX11, IDebugTextureInfo, DEBUG_TEXTURE_INFO_VERSION, s_api )
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CShaderShadowEmpty, IShaderShadow, SHADERSHADOW_INTERFACE_VERSION, g_ShaderShadow )

static void *GetPreviewDevice() { return DX11::Preview(); }
EXPOSE_INTERFACE_FN( GetPreviewDevice, ShaderMaterialPreview, SHADER_PREVIEW_VERSION )
