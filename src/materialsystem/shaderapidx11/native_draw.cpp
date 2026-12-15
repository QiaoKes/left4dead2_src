#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_mesh.h"
#include "native_device_base.h"
#include "native_device.h"
#include "native_textures.h"
#include "materialsystem/imesh.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/ishaderutil.h"
#include "../imaterialinternal.h"
#include "tier0/dbg.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
void NativeDeviceBase::Bind( IMaterial *material )
{
    if ( m_material && material && m_material->InMaterialPage() && material->InMaterialPage() &&
         m_material->GetMaterialPage() == material->GetMaterialPage() )
        return;
    m_material = material;
}

void NativeDeviceBase::DrawMesh( const SourceMeshDraw &draw, const MeshUpload &upload, VertexFormat_t format,
                                 const MeshInstanceData_t &instance )
{
    if ( IsDeactivated() || g_pShaderUtil->GetConfig().m_bSuppressRendering ) return;
    if ( !m_material || m_upload )
    {
        Warning( "DX11: DrawMesh requires one bound material and no active mesh.\n" );
        return;
    }
    const HRESULT hr = DynamicMeshBuffers::Validate( draw, upload );
    if ( FAILED( hr ) )
    {
        Warning( "DX11: unsupported mesh or invalid range for %s (0x%08lX).\n", m_material->GetName(), hr );
        return;
    }

    // ShaderSystem synchronously calls BeginPass/RenderPass zero or more
    // times. Draw(false) advances its own cursor without calling RenderPass.
    auto &state = RenderContext();
    m_upload = &upload;
    m_instance = &instance;
    m_vertexFormat = format;
    state.SetMeshDraw( draw );
    static_cast<IMaterialInternal *>( m_material )->DrawMesh(
        CompressionType( format ), instance.m_DiffuseModulation[3] != 1.0f, false );
    state.EndPass();
    state.SetMeshDraw( {} );
    m_upload = nullptr;
    m_instance = nullptr;
    m_vertexFormat = 0;
}

namespace
{
HRESULT BindViews( const SourceRenderContext &state, const SourceSnapshot &snapshot )
{
    auto *context = Context();
    auto targets = Textures().CurrentTargets( context );
    bool changed = false;
    for ( auto &color : targets.colors )
    {
        if ( color.handle == SHADER_RENDERTARGET_NONE || color.srgb == snapshot.srgbWrite ) continue;
        color.srgb = snapshot.srgbWrite;
        changed = true;
    }
    if ( changed )
    {
        const HRESULT hr = Textures().CommitTargets( context, targets, BackBuffer(), BackBuffer( true ), DepthBuffer() );
        if ( FAILED( hr ) ) return hr;
    }

    // The same handle may need a different view on the very next pass.
    for ( UINT i = 0; i < state.TextureBindings().size(); ++i )
    {
        const UINT bit = 1u << i;
        const int handle = ( snapshot.samplerMask & bit ) ? state.TextureBindings()[i] : INVALID_SHADERAPI_TEXTURE_HANDLE;
        const HRESULT hr = Textures().Bind( context, TextureStage::Pixel, i, handle, ( snapshot.srgbReadMask & bit ) != 0 );
        if ( FAILED( hr ) ) return hr;
    }
    return S_OK;
}
}

void NativeDeviceBase::RenderPass( const unsigned char *commands, int pass, int passCount )
{
    auto &state = RenderContext();
    state.SetPassIndex( pass, passCount );
    const auto *snapshot = state.FindSnapshot( state.CurrentSnapshot() );
    if ( !IsDeactivated() )
    {
        if ( !snapshot || !state.InPass() || !state.PassState().passCount || !m_upload || !m_instance )
            Warning( "DX11: RenderPass requires a valid snapshot, pass range and active mesh.\n" );
        else if ( state.PassState().bindingFailed ||
                  !PreparePass( *snapshot, m_vertexFormat, *m_instance, commands ) || state.PassState().bindingFailed )
            Warning( "DX11: cannot prepare pass %d/%d, VS %s[%d,%d] PS %s[%d,%d].\n",
                     pass, passCount, snapshot->vertexProgram.name.c_str(), snapshot->vertexProgram.staticIndex,
                     state.VertexIndex(), snapshot->pixelProgram.name.c_str(), snapshot->pixelProgram.staticIndex,
                     state.PixelIndex() );
        else
        {
            HRESULT hr = BindViews( state, *snapshot );
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().BindConstants( Context(), state );
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().Submit( Context(), state.MeshDraw(), *m_upload );
            if ( FAILED( hr ) )
                Warning( "DX11: submission failed at snapshot %d pass %d/%d (0x%08lX).\n",
                         int( state.CurrentSnapshot() ), pass, passCount, hr );
        }
    }
    state.EndPass();
}
}
