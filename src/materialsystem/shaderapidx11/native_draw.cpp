#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#ifdef L4D2_RENDER_CAPTURE
#include <d3d11_1.h>
#include "../render_capture.h"
#endif
#include "native_mesh.h"
#include "native_pass_bindings.h"
#include "native_perf_detail.h"
#include "native_fault_trace.h"
#ifdef L4D2_CLIENT_TRACE
#include "tier0/replay_trace.h"
#endif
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
#ifdef L4D2_CLIENT_TRACE
    REPLAY_SCOPE( Draw );
#endif
    PerfDetail::Scope timing( PerfDetail::Batch );
    if ( IsDeactivated() || g_pShaderUtil->GetConfig().m_bSuppressRendering ) return;
    if ( !m_material || m_batch || !batch || count <= 0 )
    {
        ++m_rejectedBatches;
        Warning( "DX11: DrawMesh requires one bound material and no active mesh.\n" );
        return;
    }
    auto &validated = MeshBuffers().m_validated;
    for ( int i = 0; i < count; ++i )
    {
        const HRESULT hr = DynamicMeshBuffers::Validate( batch[i].draw, batch[i].upload, &validated );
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

    // The snapshot can keep slots enabled across permutations. For instance,
    // infected DEPTHONLY skips binding the gradient, leaving an unrelated
    // previous texture in s5. Unbind unused SRVs without changing Source state.
    const unsigned textures = snapshot.samplerMask & state.Pipeline().pixelTextures;
    auto handles = state.TextureBindings();
    for ( UINT i = 0; i < handles.size(); ++i )
    {
        if ( !( textures & ( 1u << i ) ) ) handles[i] = INVALID_SHADERAPI_TEXTURE_HANDLE;
        RecordTextureBinding( i, handles[i] );
    }
    HRESULT hr = Textures().BindRange( context, TextureStage::Pixel, 0, handles, snapshot.srgbReadMask );
    if ( FAILED( hr ) ) return hr;
    return Textures().BindRange( context, TextureStage::Vertex, 0, state.VertexTextureBindings(), 0 );
}
}

#ifdef L4D2_RENDER_CAPTURE
static void RecordMesh( unsigned long long frame, const char *material, const SourceSnapshot &s,
                        const SourceRenderContext &state, const MeshSubmission &entry, bool hasCommands )
{
    auto ticket = RenderCapture::Begin( frame, material );
    if ( !ticket ) return;

    const auto &out = state.PassState();
    const auto &pipeline = state.Pipeline();
    RenderCapture::Draw d;
    d.material = material;
    d.pass = out.passIndex;
    d.passes = out.passCount;
    d.vs = { s.vertexProgram.name.c_str(), s.vertexProgram.staticIndex, state.VertexIndex() };
    d.ps = { s.pixelProgram.name.c_str(), s.pixelProgram.staticIndex, state.PixelIndex() };
    d.primitive = entry.draw.primitiveType;
    d.vertices = entry.draw.vertexCount;
    d.indices = entry.draw.indexCount;
    d.base = entry.draw.vertexBase;
    d.first = entry.draw.primitiveFirstIndex;
    d.format = entry.format;
    d.x = out.viewport.m_nTopLeftX;
    d.y = out.viewport.m_nTopLeftY;
    d.width = out.viewport.m_nWidth;
    d.height = out.viewport.m_nHeight;
    d.scissored = out.scissorEnabled;
    if ( d.scissored )
    {
        d.scissor[0] = out.scissorLeft;
        d.scissor[1] = out.scissorTop;
        d.scissor[2] = out.scissorRight;
        d.scissor[3] = out.scissorBottom;
    }
    d.Stencil( hasCommands && entry.instance->m_pStencilState ? *entry.instance->m_pStencilState : pipeline.stencil );
    d.depthFunc = s.depthTest ? int(s.depthFunc) + 1 : 0;
    d.depthWrite = s.depthWrite;
    d.bias = s.offset;
    d.alphaFunc = s.alphaTested ? int(s.alphaFunc) + 1 : 0;
    d.alphaRef = s.alphaTested ? s.alphaRef : 0;
    d.writeMask = ( s.colorWrite ? 7 : 0 ) | ( s.alphaWrite ? 8 : 0 );
    d.cull = s.cull;
    d.srgbWrite = s.srgbWrite;
    if ( s.translucent )
    {
        // Source factor enumeration differs from D3DBLEND.
        constexpr int factors[]{ 1, 2, 9, 10, 5, 6, 7, 8, 11, 3, 4 };
        const auto &alpha = s.separateAlpha ? s.alphaBlend : s.colorBlend;
        d.blend[0] = factors[s.colorBlend.src];
        d.blend[1] = factors[s.colorBlend.dst];
        d.blend[2] = int(s.colorBlend.op) + 1;
        d.blend[3] = factors[alpha.src];
        d.blend[4] = factors[alpha.dst];
        d.blend[5] = int(alpha.op) + 1;
    }
    auto texture = []( int handle ) -> RenderCapture::Texture
    {
        if ( handle == -1 ) return { "@default" };
        if ( handle == -2 ) return { "@none" };
        const auto *id = Textures().Identity( handle );
        const auto *desc = Textures().Describe( handle );
        if ( !id || !desc ) return {};
        return { id->name.c_str(), int(desc->width), int(desc->height) };
    };
    d.target = texture( out.color ).name;
    d.depth = texture( out.depth ).name;
    d.samplerMask = s.samplerMask;
    d.srgbRead = s.srgbReadMask & s.samplerMask;
    for ( int i = 0; i < 16; ++i )
    {
        if ( !( d.samplerMask & (1u << i) ) ) continue;
        const int handle = state.TextureBindings()[i];
        d.textures[i] = texture( handle );
        auto *desc = Textures().Describe( handle );
        if ( !desc ) continue;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
        Context()->PSGetSamplers( i, 1, sampler.GetAddressOf() );
        if ( !sampler ) continue;
        D3D11_SAMPLER_DESC config{};
        sampler->GetDesc( &config );
        bool aniso = D3D11_DECODE_IS_ANISOTROPIC_FILTER( config.Filter );
        d.samplers[i] = { int(desc->format), int(config.AddressU), int(config.AddressV), int(config.AddressW),
            aniso ? 3 : int(D3D11_DECODE_MIN_FILTER( config.Filter )) + 1,
            aniso ? 3 : int(D3D11_DECODE_MAG_FILTER( config.Filter )) + 1,
            config.MaxLOD > 0 ? int(D3D11_DECODE_MIP_FILTER( config.Filter )) + 1 : 0,
            aniso ? int(config.MaxAnisotropy) : 1 };
    }
    d.vc = state.VertexRegisters().data();
    d.pc = state.PixelRegisters().data();
    d.vcCount = int(state.VertexRegisters().size());
    d.pcCount = int(state.PixelRegisters().size());
    RenderCapture::Write( ticket, d );

    Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> annotation;
    if ( SUCCEEDED( Context()->QueryInterface( IID_PPV_ARGS( &annotation ) ) ) )
    {
        wchar_t label[96];
        swprintf_s( label, L"L4D2 f=%llu d=%u p=%d", ticket.frame, ticket.draw, d.pass );
        annotation->SetMarker( label );
    }
}
#endif

void NativeDeviceBase::RenderPass( const unsigned char *commands, int pass, int passCount )
{
    auto &state = RenderContext();
    state.SetPassIndex( pass, passCount );
    const auto *snapshot = state.FindSnapshot( state.CurrentSnapshot() );
    if ( !IsDeactivated() && ( !snapshot || !state.InPass() || !state.PassState().passCount || !m_batch ) )
        Warning( "DX11: RenderPass requires a valid snapshot, pass range and active mesh.\n" );
    else if ( !IsDeactivated() )
    {
        PassBindings bindings;
        for ( int i = 0; i < m_instanceCount; ++i )
        {
            const auto &entry = m_batch[i];
            m_instance = entry.instance;
            m_upload = &entry.upload;
            m_vertexFormat = entry.format;
            state.SetMeshDraw( entry.draw );
            PerfDetail::Scope timing( PerfDetail::Prepare );
            if ( state.PassState().bindingFailed || !PreparePass( *snapshot, m_vertexFormat, *m_instance, commands, bindings ) ||
                 state.PassState().bindingFailed )
            {
                ReportFailedPass( *snapshot, E_FAIL );
                break;
            }
            if ( timing.start ) PerfDetail::decisions.Pass( bindings.programs, bindings.fixed, bindings.samplers, bindings.views );
            timing.Next( PerfDetail::Bind );
            HRESULT hr = bindings.views ? BindViews( state, *snapshot ) : S_OK;
            const MatrixClipPlanes disabled{};
            const auto *planes = Pipeline().clearingQuad ? &disabled : &MatrixPlanes();
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().BindConstants( Context(), state, planes, !bindings.first );
            if ( SUCCEEDED( hr ) && bindings.first && !BindExtraConstants() ) hr = E_FAIL;
            timing.Next( PerfDetail::Submit );
            // The batch was range-checked before entering the material. Submit
            // exactly the checked range, including for multi-pass materials.
            if ( SUCCEEDED( hr ) && ApiTrace::Enabled() )
            {
                const auto *material = m_material->GetName();
                const int handle = state.TextureBindings()[0];
                const auto *base = Textures().Identity( handle );
                auto &f = ApiTrace::current;
                const auto *ps = snapshot->pixelProgram.name.c_str();
                f.infected += !_strnicmp( ps, "infected", 8 );
                f.survivors += !_strnicmp( material, "models/survivors/", 17 );
                f.flashlight += InFlashlightMode();
                if ( f.stage == ApiTrace::Stage::Shadow )
                    ++( !_strnicmp( material, "models/", 7 ) ? f.shadowModels : f.shadowWorld );

                FaultTrace::Draw draw{};
                draw.frame = ResourceTrace::frame.load();
                draw.hostFrame = PerfDetail::decisions.hostFrame;
                draw.stage = unsigned( f.stage );
                draw.first = entry.draw.primitiveFirstIndex;
                draw.count = entry.draw.indexCount;
                draw.pass = pass;
                draw.bones = m_instance->m_nBoneCount;
                draw.vertexBase = entry.draw.vertexBase;
                draw.vertices = entry.draw.vertexCount;
                draw.vsStatic = snapshot->vertexProgram.staticIndex;
                draw.psStatic = snapshot->pixelProgram.staticIndex;
                draw.vs = state.VertexIndex();
                draw.ps = state.PixelIndex();
                draw.target = state.PassState().color;
                draw.texture = Textures().TraceId( handle );
                FaultTrace::Copy( draw.material, material );
                FaultTrace::Copy( draw.vertex, snapshot->vertexProgram.name.c_str() );
                FaultTrace::Copy( draw.pixel, ps );
                FaultTrace::Copy( draw.base, base ? base->name.c_str() : nullptr );
                FaultTrace::Record( draw );
            }
            if ( SUCCEEDED( hr ) ) hr = MeshBuffers().SubmitValidated( Context(), entry.draw, entry.upload );
            if ( FAILED( hr ) )
            {
                ReportFailedPass( *snapshot, hr );
                break;
            }
            bindings.first = false;
            ++m_draws;
#ifdef L4D2_RENDER_CAPTURE
            RecordMesh( m_frame, m_material->GetName(), *snapshot, state, entry, commands != nullptr );
#endif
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
    ++m_distinctFailures;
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
