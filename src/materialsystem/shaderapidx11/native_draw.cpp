#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include "native_mesh.h"
#include "native_device_base.h"
#include "native_device.h"
#include "native_debug.h"
#include "native_sm5.h"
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
    MeshSubmission entry{ draw, upload, format, &instance };
    DrawMeshBatch( &entry, 1, false );
}

void NativeDeviceBase::DrawMeshBatch( const MeshSubmission *batch, int count, bool instanced )
{
    if ( IsDeactivated() || g_pShaderUtil->GetConfig().m_bSuppressRendering ) return;
    if ( !m_material || m_batch || !batch || count <= 0 )
    {
        ++m_rejectedBatches;
        Warning( "DX11: DrawMesh requires one bound material and no active mesh.\n" );
        return;
    }
    for ( int i = 0; i < count; ++i )
    {
        const HRESULT hr = DynamicMeshBuffers::Validate( batch[i].draw, batch[i].upload );
        if ( FAILED( hr ) || !batch[i].instance || CompressionType( batch[i].format ) != CompressionType( batch->format ) )
        {
            // A rejected batch never reaches RenderPass. Count every occurrence,
            // but avoid writing thousands of duplicate diagnostics per frame.
            if ( ++m_rejectedBatches <= 32 )
            {
                const auto &u = batch[i].upload;
                const auto &draw = batch[i].draw;
                Warning( "DX11: rejected batch %s instance %d (0x%08lX), VB %zu/%u base %d min %u count %d, "
                         "IB %zu first %d count %d, color %zu/%u+%u flex %zu/%u+%u.\n",
                         m_material->GetName(), i, FAILED( hr ) ? hr : E_INVALIDARG,
                         u.vertices.size(), u.stride, draw.vertexBase, u.minVertex, draw.vertexCount,
                         u.indices.size() + u.indices32.size(), draw.primitiveFirstIndex, draw.indexCount,
                         u.color.vertices.size(), u.color.stride, u.color.offset,
                         u.flex.vertices.size(), u.flex.stride, u.flex.offset );
            }
            return;
        }
    }
    if ( !CommitMatrices() )
    {
        ++m_rejectedBatches;
        return;
    }

    // Source calls the material once for a batch. Each pass visits every
    // instance before the next pass begins. Draw(false) advances in ShaderSystem.
    auto &state = RenderContext();
    m_batch = batch;
    m_instanceCount = count;
    m_instanced = instanced;
    m_localCubemapMask = 0;
    m_upload = &batch->upload;
    m_instance = batch->instance;
    m_vertexFormat = batch->format;
    state.SetMeshDraw( batch->draw );
    static_cast<IMaterialInternal *>( m_material )->DrawMesh(
        CompressionType( batch->format ), m_instance->m_DiffuseModulation[3] != 1.0f, false );
    state.EndPass();
    state.SetMeshDraw( {} );
    m_batch = nullptr;
    m_instanceCount = 0;
    m_instanced = false;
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
        if ( color.handle == SHADER_RENDERTARGET_NONE || color.srgb == ( snapshot.srgbWrite && !state.Pipeline().linear ) ) continue;
        color.srgb = snapshot.srgbWrite && !state.Pipeline().linear;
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
        RecordTextureBinding( i, handle );
    }
    for ( UINT i = 0; i < state.VertexTextureBindings().size(); ++i )
    {
        const HRESULT hr = Textures().Bind( context, TextureStage::Vertex, i, state.VertexTextureBindings()[i], false );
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
    if ( !IsDeactivated() && ( !snapshot || !state.InPass() || !state.PassState().passCount || !m_batch ) )
        Warning( "DX11: RenderPass requires a valid snapshot, pass range and active mesh.\n" );
    else if ( !IsDeactivated() )
    {
        for ( int i = 0; i < m_instanceCount; ++i )
        {
            const auto &entry = m_batch[i];
            m_instance = entry.instance;
            m_upload = &entry.upload;
            m_vertexFormat = entry.format;
            state.SetMeshDraw( entry.draw );
            if ( state.PassState().bindingFailed || !PreparePass( *snapshot, m_vertexFormat, *m_instance, commands ) ||
                 state.PassState().bindingFailed )
            {
                ReportFailedPass( *snapshot, E_FAIL );
                break;
            }
            HRESULT hr = BindViews( state, *snapshot );
            const MatrixClipPlanes disabled{};
            const auto *planes = Pipeline().clearingQuad ? &disabled : &MatrixPlanes();
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().BindConstants( Context(), state, planes );
            if ( SUCCEEDED( hr ) && !BindExtraConstants() ) hr = E_FAIL;
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().Submit( Context(), state.MeshDraw(), *m_upload );
            if ( FAILED( hr ) )
            {
                ReportFailedPass( *snapshot, hr );
                break;
            }
            ++m_draws;
            if ( m_tracePasses && m_tracedPasses.emplace( state.CurrentSnapshot(), state.VertexIndex(),
                                                          state.PixelIndex(), m_vertexFormat ).second )
            {
                const auto *base = Textures().Identity( state.TextureBindings()[0] );
                const auto &out = state.PassState();
                Msg( "DX11: submitted %s pass %d/%d, VS %s[%d,%d] PS %s[%d,%d], format 0x%llx, "
                     "RT %d depth %d, viewport %dx%d, s0 %s, indices %d+%d, base %d.\n",
                     m_material->GetName(), pass, passCount, snapshot->vertexProgram.name.c_str(),
                     snapshot->vertexProgram.staticIndex, state.VertexIndex(), snapshot->pixelProgram.name.c_str(),
                     snapshot->pixelProgram.staticIndex, state.PixelIndex(), static_cast<unsigned long long>( m_vertexFormat ),
                     out.color, out.depth, out.viewport.m_nWidth, out.viewport.m_nHeight,
                     base ? base->name.c_str() : "-", entry.draw.primitiveFirstIndex, entry.draw.indexCount,
                     entry.draw.vertexBase );
            }
        }
        m_instance = m_batch->instance;
        m_upload = &m_batch->upload;
        m_vertexFormat = m_batch->format;
        state.SetMeshDraw( m_batch->draw );
    }
    state.EndPass();
}

void NativeDeviceBase::ReportFailedPass( const SourceSnapshot &snapshot, long result )
{
    ++m_failedDraws;
    auto &state = RenderContext();
    const int id = state.CurrentSnapshot();
    if ( !m_failedPasses.emplace( id, state.VertexIndex(), state.PixelIndex(), result ).second ) return;
    const auto &vs = snapshot.vertexProgram, &ps = snapshot.pixelProgram;
    const bool missingVS = !FindSM5( true, vs.name.c_str(), vs.staticIndex, (std::max)( 0, state.VertexIndex() ) ).data;
    const bool missingPS = !ps.name.empty() && !FindSM5( false, ps.name.c_str(), ps.staticIndex, state.PixelIndex() ).data;
    const char *reason = state.PassState().bindingFailed ? "binding" :
                         missingVS && missingPS ? "missing VS+PS" : missingVS ? "missing VS" :
                         missingPS ? "missing PS" : "pipeline or mesh";
    Warning( "DX11: failed %s pass %d/%d, VS %s[%d,%d] PS %s[%d,%d], format 0x%llx, %s (0x%08lX).\n",
             m_material->GetName(), state.PassState().passIndex, state.PassState().passCount,
             snapshot.vertexProgram.name.c_str(), snapshot.vertexProgram.staticIndex, state.VertexIndex(),
             snapshot.pixelProgram.name.c_str(), snapshot.pixelProgram.staticIndex, state.PixelIndex(),
             static_cast<unsigned long long>( m_vertexFormat ), reason, result );
}
}
