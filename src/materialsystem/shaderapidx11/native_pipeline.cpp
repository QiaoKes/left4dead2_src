#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "native_resource_trace.h"
#include "native_api_trace.h"
#include "native_perf_detail.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include "native_device.h"
#include "native_device_base.h"
#include "native_mesh.h"
#include "native_sm5.h"
#include "native_shadow_sampling.h"
#include "native_textures.h"
#include "native_input.h"
#include "native_pass_bindings.h"
#include "native_fixed_state.h"
#include "materialsystem/imesh.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "materialsystem/materialsystem_config.h"
#include "tier1/convar.h"
#include "shaderapi/ishaderutil.h"

extern IShaderUtil *g_pShaderUtil;

namespace DX11
{
namespace
{
using Microsoft::WRL::ComPtr;
ConVar slopeNormal( "mat_slopescaledepthbias_normal", "0.0", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );
ConVar biasNormal( "mat_depthbias_normal", "0.0", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );
ConVar slopeDecal( "mat_slopescaledepthbias_decal", "-0.5", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );
ConVar biasDecal( "mat_depthbias_decal", "-262144", FCVAR_CHEAT | FCVAR_DEVELOPMENTONLY );

float Reciprocal( const ConVar &var )
{
    const float f = var.GetFloat();
    return f ? 1.f / f : 0.f;
}

template<class Desc, class Object>
class StateCache
{
    // Every descriptor is zero-initialized. Compare its complete representation
    // rather than binding on a hash alone (stencil reference is dynamic).
    struct Less
    {
        bool operator()( const Desc &a, const Desc &b ) const { return std::memcmp( &a, &b, sizeof a ) < 0; }
    };
    std::map<Desc, ComPtr<Object>, Less> entries;
    // Map nodes remain stable until the entire device cache is reset.
    const typename decltype( entries )::value_type *recent = nullptr;
public:
    template<class Create>
    Object *Resolve( const Desc &desc, Create create )
    {
        if ( recent && !std::memcmp( &recent->first, &desc, sizeof desc ) )
        {
            if ( ApiTrace::Enabled() ) ++ApiTrace::current.pipelineHits;
            return recent->second.Get();
        }
        auto it = entries.find( desc );
        if ( it != entries.end() )
        {
            if ( ApiTrace::Enabled() ) ++ApiTrace::current.pipelineHits;
            recent = &*it;
            return it->second.Get();
        }
        if ( ApiTrace::Enabled() ) ++ApiTrace::current.pipelineMisses;
        ComPtr<Object> object;
        HRESULT hr = ( Device()->*create )( &desc, &object );
        if ( FAILED( hr ) )
        {
            Warning( "DX11: could not create pipeline state (0x%08lX).\n", hr );
            return nullptr;
        }
        recent = &*entries.emplace( desc, std::move( object ) ).first;
        return recent->second.Get();
    }
};

struct VertexProgram
{
    ComPtr<ID3D11VertexShader> shader;
    std::map<LayoutKey, ComPtr<ID3D11InputLayout>> layouts;
    std::set<LayoutKey> invalidLayouts;
    bool used = true;
};
struct PixelProgram
{
    ComPtr<ID3D11PixelShader> shader;
    UINT comparisonMask = 0, textureMask = 0;
    bool used = true;
};

// Keys are pointers into the immutable offline DXBC table. Distinct Source
// combinations can legally share a program and its input signature.
struct PipelineResources
{
    std::map<const void *, VertexProgram> vs;
    std::map<const void *, PixelProgram> ps;
    StateCache<D3D11_RASTERIZER_DESC, ID3D11RasterizerState> raster;
    StateCache<D3D11_DEPTH_STENCIL_DESC, ID3D11DepthStencilState> depth;
    StateCache<D3D11_BLEND_DESC, ID3D11BlendState> blend;
    StateCache<D3D11_SAMPLER_DESC, ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> viewport, alpha, combo, vertexCombo;
    std::array<UINT, 4> comboValue{}, vertexComboValue{};
    std::array<float, 4> viewportValue{}, alphaValue{};
} resources;

template<class T>
bool UpdateState( ComPtr<ID3D11Buffer> &buffer, std::array<T, 4> &last, const std::array<T, 4> &state );

bool BindPrograms( const SourceSnapshot &snapshot, const SourceRenderContext &state,
                   const LayoutKey &key, UINT &comparisonMask, UINT &textureMask )
{
    const auto &vertex = snapshot.vertexProgram;
    const auto &pixel = snapshot.pixelProgram;
    auto v = FindSM5( true, vertex.name.c_str(), vertex.staticIndex, std::max( state.VertexIndex(), 0 ) );
    auto p = FindSM5( false, pixel.name.c_str(), pixel.staticIndex, state.PixelIndex() );
    if ( !v.data || ( !p.data && !pixel.name.empty() ) ) return false;

    auto &vs = resources.vs[v.data];
    vs.used = true;
    if ( !vs.shader && FAILED( PerfDetail::Measure<PerfDetail::VS>( [&] { return Device()->CreateVertexShader( v.data, v.size, nullptr, &vs.shader ); } ) ) ) return false;
    auto it = vs.layouts.find( key );
    if ( it == vs.layouts.end() )
    {
        if ( vs.invalidLayouts.contains( key ) ) return false;
        ComPtr<ID3D11InputLayout> layout;
        const HRESULT hr = PerfDetail::Measure<PerfDetail::Layout>( [&] { return InputLayout( Device(), v, key, layout ); } );
        if ( FAILED( hr ) )
        {
            if ( hr == DXGI_ERROR_UNSUPPORTED || hr == E_INVALIDARG ) vs.invalidLayouts.insert( key );
            Warning( "DX11: layout for %s failed (0x%08lX).\n", vertex.name.c_str(), hr );
            return false;
        }
        it = vs.layouts.emplace( key, std::move( layout ) ).first;
    }
    if ( !_stricmp( vertex.name.c_str(), "lightmappedgeneric_vs20" ) || !_stricmp( vertex.name.c_str(), "lightmappedgeneric_vs30" ) ||
         !_stricmp( vertex.name.c_str(), "vertexlit_and_unlit_generic_vs20" ) || !_stricmp( vertex.name.c_str(), "vertexlit_and_unlit_generic_vs30" ) ||
         !_stricmp( vertex.name.c_str(), "vertexlit_and_unlit_generic_bump_vs20" ) || !_stricmp( vertex.name.c_str(), "vertexlit_and_unlit_generic_bump_vs30" ) )
    {
        const UINT packed = UINT( vertex.staticIndex ) + UINT( std::max( state.VertexIndex(), 0 ) );
        if ( !UpdateState( resources.vertexCombo, resources.vertexComboValue, { packed, 0u, 0u, 0u } ) )
            return false;
        ApiTrace::Bind( ApiTrace::VCb, resources.vertexCombo.Get(), 6 );
        Context()->VSSetConstantBuffers( 6, 1, resources.vertexCombo.GetAddressOf() );
    }
    ID3D11PixelShader *psObject = nullptr;
    if ( p.data )
    {
        auto &ps = resources.ps[p.data];
        ps.used = true;
        if ( !ps.shader && ( !PixelBindings( p, ps.comparisonMask, ps.textureMask ) ||
             FAILED( PerfDetail::Measure<PerfDetail::PS>( [&] { return Device()->CreatePixelShader( p.data, p.size, nullptr, &ps.shader ); } ) ) ) ) return false;
        comparisonMask = ps.comparisonMask;
        textureMask = ps.textureMask;
        // PassBindings reselects on dynamic index changes even when the
        // offline lookup returns the same bytecode for both combinations.
        if ( !_stricmp( pixel.name.c_str(), "lightmappedgeneric_ps20" ) || !_stricmp( pixel.name.c_str(), "lightmappedgeneric_ps20b" ) ||
             !_stricmp( pixel.name.c_str(), "spritecard_ps20b" ) || !_stricmp( pixel.name.c_str(), "spritecard_ps20" ) ||
             !_stricmp( pixel.name.c_str(), "engine_post_ps20b" ) ||
             !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_ps20" ) ||
             !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_bump_ps20" ) ||
             !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_bump_ps20b" ) ||
             !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_bump_ps30" ) ||
             !_stricmp( pixel.name.c_str(), "phong_ps30" ) || !_stricmp( pixel.name.c_str(), "phong_ps20b" ) ||
             !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_ps30" ) || !_stricmp( pixel.name.c_str(), "vertexlit_and_unlit_generic_ps20b" ) )
        {
            const UINT packed = UINT( pixel.staticIndex ) + UINT( state.PixelIndex() );
            if ( !UpdateState( resources.combo, resources.comboValue, { packed, 0u, 0u, 0u } ) )
                return false;
            ApiTrace::Bind( ApiTrace::PCb, resources.combo.Get(), 6 );
            Context()->PSSetConstantBuffers( 6, 1, resources.combo.GetAddressOf() );
        }
        psObject = ps.shader.Get();
    }
    auto *ctx = Context();
    ApiTrace::Bind( ApiTrace::Layout, it->second.Get() );
    ApiTrace::Bind( ApiTrace::VS, vs.shader.Get() );
    ApiTrace::Bind( ApiTrace::PS, psObject );
    ctx->IASetInputLayout( it->second.Get() );
    ctx->VSSetShader( vs.shader.Get(), nullptr, 0 );
    ctx->GSSetShader( nullptr, nullptr, 0 );
    ctx->PSSetShader( psObject, nullptr, 0 );
    return true;
}

bool BindFixedState( const SourceSnapshot &snapshot, const SourceRenderContext &state,
                     const ShaderStencilState_t &stencil )
{
    const auto &dynamic = state.Pipeline();
    const auto &pass = state.PassState();
    const auto blend = BlendDesc( snapshot, dynamic );
    auto *bs = resources.blend.Resolve( blend, &ID3D11Device::CreateBlendState );

    const auto depth = DepthStencilDesc( snapshot, dynamic, stencil, g_pShaderUtil->GetConfig().bReverseDepth );
    auto *ds = resources.depth.Resolve( depth, &ID3D11Device::CreateDepthStencilState );

    D3D11_RASTERIZER_DESC raster{};
    if ( snapshot.fill == SHADER_POLYMODE_POINT ) return false;
    raster.FillMode = snapshot.fill == SHADER_POLYMODE_LINE ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
    const bool ccw = ( dynamic.cull == MATERIAL_CULLMODE_CCW ) != dynamic.flip;
    raster.CullMode = !snapshot.cull ? D3D11_CULL_NONE : ccw ? D3D11_CULL_BACK : D3D11_CULL_FRONT;
    raster.DepthClipEnable = TRUE;
    raster.ScissorEnable = pass.scissorEnabled;
    const bool decal = snapshot.offset == SHADER_POLYOFFSET_DECAL;
    const bool shadow = snapshot.offset == SHADER_POLYOFFSET_SHADOW_BIAS;
    raster.SlopeScaledDepthBias = shadow ? dynamic.shadowSlope : Reciprocal( decal ? slopeDecal : slopeNormal );
    const float bias = shadow ? dynamic.shadowBias : Reciprocal( decal ? biasDecal : biasNormal );
    const auto *surface = Textures().Describe( pass.depth );
    raster.DepthBias = DepthBiasUnits( bias, surface ? surface->format : IMAGE_FORMAT_UNKNOWN );
    raster.MultisampleEnable = TRUE;
    if ( dynamic.raster )
    {
        const auto &mode = *dynamic.raster;
        raster.FillMode = mode.m_FillMode == SHADER_FILL_WIREFRAME ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
        if ( !mode.m_bCullEnable ) raster.CullMode = D3D11_CULL_NONE;
        else raster.CullMode = ccw ? D3D11_CULL_BACK : D3D11_CULL_FRONT;
        if ( !mode.m_bDepthBias ) raster.SlopeScaledDepthBias = raster.DepthBias = 0;
        raster.MultisampleEnable = mode.m_bMultisampleEnable;
    }
    auto *rs = resources.raster.Resolve( raster, &ID3D11Device::CreateRasterizerState );
    if ( !rs || !ds || !bs ) return false;
    auto *ctx = Context();
    ApiTrace::Bind( ApiTrace::Blend, bs );
    ApiTrace::Bind( ApiTrace::Depth, ds, UINT( stencil.m_nReferenceValue ) );
    ApiTrace::Bind( ApiTrace::Raster, rs );
    ctx->OMSetBlendState( bs, nullptr, 0xffffffffu );
    ctx->OMSetDepthStencilState( ds, UINT( stencil.m_nReferenceValue ) );
    ctx->RSSetState( rs );
    if ( pass.scissorEnabled )
    {
        const D3D11_RECT rect{ pass.scissorLeft, pass.scissorTop, pass.scissorRight, pass.scissorBottom };
        ctx->RSSetScissorRects( 1, &rect );
    }
    return true;
}
ID3D11SamplerState *Sampler( const SourceSampler &source, int anisotropy, bool point, bool shadow, bool mip = true )
{
    const auto desc = SamplerDesc( source, anisotropy, point, shadow, mip );
    return resources.sampler.Resolve( desc, &ID3D11Device::CreateSamplerState );
}

bool BindSamplers( const SourceSnapshot &snapshot, const SourceRenderContext &state, UINT comparisonMask )
{
    const auto &pipeline = state.Pipeline();
    ID3D11SamplerState *ps[SHADER_SAMPLER_COUNT]{}, *vs[4]{};
    static_assert( SHADER_SAMPLER_COUNT <= D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT );
    for ( UINT i = 0; i < ARRAYSIZE( ps ); ++i )
    {
        const UINT bit = 1u << i;
        if ( !( snapshot.samplerMask & bit ) ) continue;
        const auto &config = g_pShaderUtil->GetConfig();
        const int handle = state.TextureBindings()[i];
        const auto *texture = Textures().Describe( handle );
        const bool point = pipeline.point[i] || ( !config.bFilterTextures && texture && texture->levels > 1 );
        ps[i] = Sampler( pipeline.Sampler( handle ), pipeline.anisotropy, point,
                         ( comparisonMask & bit ) != 0, point || config.bMipMapTextures );
        if ( !ps[i] ) return false;
    }
    for ( UINT i = 0; i < ARRAYSIZE( vs ); ++i )
    {
        const int handle = state.VertexTextureBindings()[i];
        if ( handle == INVALID_SHADERAPI_TEXTURE_HANDLE ) continue;
        vs[i] = Sampler( pipeline.Sampler( handle ), pipeline.anisotropy, false, false );
        if ( !vs[i] ) return false;
    }
    ApiTrace::Range( ApiTrace::PSampler, 0, ARRAYSIZE( ps ), ps );
    ApiTrace::Range( ApiTrace::VSampler, 0, ARRAYSIZE( vs ), vs );
    Context()->PSSetSamplers( 0, ARRAYSIZE( ps ), ps );
    Context()->VSSetSamplers( 0, ARRAYSIZE( vs ), vs );
    return true;
}

template<class T>
bool UpdateState( ComPtr<ID3D11Buffer> &buffer, std::array<T, 4> &last, const std::array<T, 4> &state )
{
    if ( buffer && !std::memcmp( last.data(), state.data(), sizeof( state ) ) ) { PerfDetail::Constant( 0 ); return true; }
    last = state;
    if ( !buffer )
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof( state );
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA data{ state.data() };
        if ( FAILED( Device()->CreateBuffer( &desc, &data, &buffer ) ) ) return false;
        ResourceTrace::Buffer( buffer.Get(), desc );
        ResourceTrace::BufferUpload( buffer.Get(), sizeof state );
        PerfDetail::Constant( sizeof state );
        return true;
    }
    PerfDetail::Constant( sizeof state );
    ResourceTrace::BufferUpload( buffer.Get(), sizeof state );
    Context()->UpdateSubresource( buffer.Get(), 0, nullptr, state.data(), 0, 0 );
    return true;
}

bool BindStateConstants( const SourceSnapshot &snapshot, const SourceRenderContext &state )
{
    const auto &view = state.PassState().viewport;
    if ( view.m_nWidth <= 0 || view.m_nHeight <= 0 ) return false;
    const D3D11_VIEWPORT viewport{ float( view.m_nTopLeftX ), float( view.m_nTopLeftY ),
                                   float( view.m_nWidth ), float( view.m_nHeight ), view.m_flMinZ, view.m_flMaxZ };
    // DX9 pixel centers lie at integer coordinates. Convert once, in the
    // vertex shader, after projection and before perspective division.
    if ( !UpdateState( resources.viewport, resources.viewportValue, { 1.f / viewport.Width, -1.f / viewport.Height, viewport.TopLeftX, viewport.TopLeftY } ) ||
         !UpdateState( resources.alpha, resources.alphaValue, { snapshot.alphaRef / 255.f, float( snapshot.alphaFunc ),
                                          float( snapshot.alphaTested ), float( snapshot.srgbWrite && !state.Pipeline().linear ) } ) )
        return false;
    auto *ctx = Context();
    ctx->RSSetViewports( 1, &viewport );
    ApiTrace::Bind( ApiTrace::VCb, resources.viewport.Get(), 2 );
    ctx->VSSetConstantBuffers( 2, 1, resources.viewport.GetAddressOf() );
    ApiTrace::Bind( ApiTrace::PCb, resources.alpha.Get(), 2 );
    ctx->PSSetConstantBuffers( 2, 1, resources.alpha.GetAddressOf() );
    ApiTrace::Bind( ApiTrace::PCb, resources.viewport.Get(), 4 );
    ctx->PSSetConstantBuffers( 4, 1, resources.viewport.GetAddressOf() );
    return true;
}
}

void ReleasePipeline()
{
    resources = {};
}

void ClearProgramReferences()
{
    for ( auto &entry : resources.vs ) entry.second.used = false;
    for ( auto &entry : resources.ps ) entry.second.used = false;
}

void PurgePrograms()
{
    auto unused = []( const auto &entry ) { return !entry.second.used; };
    std::erase_if( resources.vs, unused );
    std::erase_if( resources.ps, unused );
}

bool NativeDeviceBase::PreparePass( const SourceSnapshot &snapshot, VertexFormat_t format,
                                    const MeshInstanceData_t &instance, const unsigned char *commands, PassBindings &bindings )
{
    if ( !m_upload || ( bindings.first && !CommitMatrices( true ) ) || !ExecuteInstanceCommands( commands, instance ) )
        return false;
    const auto &state = RenderContext();
    if ( state.PassState().bindingFailed ) return false;
    const auto &stencil = commands && instance.m_pStencilState ? *instance.m_pStencilState : state.Pipeline().stencil;
    bindings.Select( state, { format, m_upload->flex.format, m_upload->stride, m_upload->color.stride,
                              m_upload->flex.stride }, stencil );
    if ( bindings.programs )
    {
        Pipeline().pixelTextures = 0;
        if ( !BindPrograms( snapshot, state, bindings.layout, bindings.comparisonMask, Pipeline().pixelTextures ) )
            return false;
    }
    if ( bindings.fixed && !BindFixedState( snapshot, state, stencil ) ) return false;
    if ( bindings.samplers && !BindSamplers( snapshot, state, bindings.comparisonMask ) ) return false;
    return !bindings.first || BindStateConstants( snapshot, state );
}

void NativeDeviceBase::TexMinFilter( ShaderTexFilterMode_t mode )
{
    int handle = Textures().ModifiedHandle();
    if ( handle == INVALID_SHADERAPI_TEXTURE_HANDLE ) return;
    if ( unsigned( mode ) > SHADER_TEXFILTERMODE_ANISOTROPIC ) { Warning( "DX11: invalid minification filter.\n" ); return; }
    Pipeline().textures[handle].minification = mode;
}

void NativeDeviceBase::TexMagFilter( ShaderTexFilterMode_t mode )
{
    int handle = Textures().ModifiedHandle();
    if ( handle == INVALID_SHADERAPI_TEXTURE_HANDLE ) return;
    if ( mode != SHADER_TEXFILTERMODE_NEAREST && mode != SHADER_TEXFILTERMODE_LINEAR && mode != SHADER_TEXFILTERMODE_ANISOTROPIC )
    {
        Warning( "DX11: invalid magnification filter.\n" );
        return;
    }
    Pipeline().textures[handle].magnification = mode;
}

void NativeDeviceBase::TexWrap( ShaderTexCoordComponent_t coord, ShaderTexWrapMode_t mode )
{
    int handle = Textures().ModifiedHandle();
    if ( handle == INVALID_SHADERAPI_TEXTURE_HANDLE ) return;
    if ( unsigned( coord ) >= 3 || unsigned( mode ) > SHADER_TEXWRAPMODE_BORDER )
    {
        Warning( "DX11: invalid texture wrapping mode.\n" );
        return;
    }
    Pipeline().textures[handle].wrap[coord] = mode;
}

void NativeDeviceBase::TexSetPriority( int priority )
{
    int handle = Textures().ModifiedHandle();
    if ( handle != INVALID_SHADERAPI_TEXTURE_HANDLE ) Pipeline().textures[handle].priority = priority;
}

void NativeDeviceBase::SetTextureFilterMode( Sampler_t sampler, TextureFilterMode_t mode )
{
    if ( unsigned( sampler ) < SHADER_SAMPLER_COUNT && mode == TFILTER_MODE_POINTSAMPLED )
        Pipeline().point[sampler] = true;
}

void NativeDeviceBase::SetAnisotropicLevel( int level )
{
    g_pShaderUtil->NoteAnisotropicLevel( level );
    const int maxLevel = g_pHardwareConfig->Caps().m_nMaxAnisotropy;
    Pipeline().anisotropy = level <= 1 || level > maxLevel ? (std::clamp)( maxLevel / 4, 2, 8 ) : level;
}

void NativeDeviceBase::SetRasterState( const ShaderRasterState_t &state )
{
    Pipeline().raster = state;
    Pipeline().cull = state.m_CullMode;
    const auto &pass = RenderContext().PassState();
    SetScissorRect( pass.scissorLeft, pass.scissorTop, pass.scissorRight, pass.scissorBottom, state.m_bScissorEnable );
}

void NativeDeviceBase::ShadeMode( ShaderShadeMode_t mode )
{
    if ( mode != SHADER_SMOOTH && mode != Pipeline().shade )
        Warning( "DX11: flat interpolation requires a separate shader signature.\n" );
    Pipeline().shade = mode;
}

void NativeDeviceBase::CullMode( MaterialCullMode_t mode ) { Pipeline().cull = mode; }
void NativeDeviceBase::FlipCulling( bool flip ) { Pipeline().flip = flip; }
void NativeDeviceBase::ForceDepthFuncEquals( bool enable ) { Pipeline().equal = enable; }
void NativeDeviceBase::OverrideDepthEnable( bool enable, bool write )
{
    Pipeline().depthWrite = enable ? std::optional<bool>{ write } : std::nullopt;
}
void NativeDeviceBase::OverrideAlphaWriteEnable( bool enable, bool write )
{
    Pipeline().alphaWrite = enable ? std::optional<bool>{ write } : std::nullopt;
}
void NativeDeviceBase::OverrideColorWriteEnable( bool enable, bool write )
{
    Pipeline().colorWrite = enable ? std::optional<bool>{ write } : std::nullopt;
}
void NativeDeviceBase::SetShadowDepthBiasFactors( float slope, float bias )
{
    Pipeline().shadowSlope = slope;
    Pipeline().shadowBias = bias;
}
void NativeDeviceBase::SetStencilState( const ShaderStencilState_t &state ) { Pipeline().stencil = state; }
void NativeDeviceBase::EnableAlphaToCoverage() { Pipeline().alphaCoverage = true; }
void NativeDeviceBase::DisableAlphaToCoverage() { Pipeline().alphaCoverage = false; }
void NativeDeviceBase::EnableLinearColorSpaceFrameBuffer( bool enable ) { Pipeline().linear = enable; }
void NativeDeviceBase::SetScissorRect( int left, int top, int right, int bottom, bool enable )
{
    if ( enable && ( left > right || top > bottom ) )
    {
        Warning( "DX11: invalid scissor rectangle (%d,%d) to (%d,%d).\n", left, top, right, bottom );
        return;
    }
    RenderContext().SetScissorRect( left, top, right, bottom, enable );
}
}
