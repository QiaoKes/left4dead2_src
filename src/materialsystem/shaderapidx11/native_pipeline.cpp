#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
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
#include "native_textures.h"
#include "native_input.h"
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
public:
    template<class Create>
    Object *Resolve( const Desc &desc, Create create )
    {
        auto it = entries.find( desc );
        if ( it != entries.end() ) return it->second.Get();
        ComPtr<Object> object;
        HRESULT hr = ( Device()->*create )( &desc, &object );
        if ( FAILED( hr ) )
        {
            Warning( "DX11: could not create pipeline state (0x%08lX).\n", hr );
            return nullptr;
        }
        return entries.emplace( desc, std::move( object ) ).first->second.Get();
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
    ComPtr<ID3D11Buffer> viewport, alpha;
} resources;

bool BindPrograms( const SourceSnapshot &snapshot, const SourceRenderContext &state,
                   VertexFormat_t format, const MeshUpload &upload )
{
    const auto &vertex = snapshot.vertexProgram;
    const auto &pixel = snapshot.pixelProgram;
    auto v = FindSM5( true, vertex.name.c_str(), vertex.staticIndex, std::max( state.VertexIndex(), 0 ) );
    auto p = FindSM5( false, pixel.name.c_str(), pixel.staticIndex, state.PixelIndex() );
    if ( !v.data || ( !p.data && !pixel.name.empty() ) ) return false;

    auto &vs = resources.vs[v.data];
    vs.used = true;
    if ( !vs.shader && FAILED( Device()->CreateVertexShader( v.data, v.size, nullptr, &vs.shader ) ) ) return false;
    LayoutKey key{ format, upload.flex.format, upload.stride, upload.color.stride, upload.flex.stride };
    auto it = vs.layouts.find( key );
    if ( it == vs.layouts.end() )
    {
        if ( vs.invalidLayouts.contains( key ) ) return false;
        ComPtr<ID3D11InputLayout> layout;
        const HRESULT hr = InputLayout( Device(), v, key, layout );
        if ( FAILED( hr ) )
        {
            if ( hr == DXGI_ERROR_UNSUPPORTED || hr == E_INVALIDARG ) vs.invalidLayouts.insert( key );
            Warning( "DX11: layout for %s failed (0x%08lX).\n", vertex.name.c_str(), hr );
            return false;
        }
        it = vs.layouts.emplace( key, std::move( layout ) ).first;
    }
    ID3D11PixelShader *psObject = nullptr;
    if ( p.data )
    {
        auto &ps = resources.ps[p.data];
        ps.used = true;
        if ( !ps.shader && FAILED( Device()->CreatePixelShader( p.data, p.size, nullptr, &ps.shader ) ) ) return false;
        psObject = ps.shader.Get();
    }
    auto *ctx = Context();
    ctx->IASetInputLayout( it->second.Get() );
    ctx->VSSetShader( vs.shader.Get(), nullptr, 0 );
    ctx->GSSetShader( nullptr, nullptr, 0 );
    ctx->PSSetShader( psObject, nullptr, 0 );
    return true;
}

D3D11_BLEND Factor( ShaderBlendFactor_t factor, bool alpha )
{
    switch ( factor )
    {
    case SHADER_BLEND_ZERO: return D3D11_BLEND_ZERO;
    case SHADER_BLEND_ONE: return D3D11_BLEND_ONE;
    case SHADER_BLEND_SRC_ALPHA: return D3D11_BLEND_SRC_ALPHA;
    case SHADER_BLEND_ONE_MINUS_SRC_ALPHA: return D3D11_BLEND_INV_SRC_ALPHA;
    case SHADER_BLEND_DST_ALPHA: return D3D11_BLEND_DEST_ALPHA;
    case SHADER_BLEND_ONE_MINUS_DST_ALPHA: return D3D11_BLEND_INV_DEST_ALPHA;
    case SHADER_BLEND_SRC_ALPHA_SATURATE: return alpha ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA_SAT;
    case SHADER_BLEND_SRC_COLOR: return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
    case SHADER_BLEND_ONE_MINUS_SRC_COLOR: return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case SHADER_BLEND_DST_COLOR: return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
    case SHADER_BLEND_ONE_MINUS_DST_COLOR: return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    }
    return D3D11_BLEND_ZERO;
}

D3D11_COMPARISON_FUNC DepthComparison( ShaderDepthFunc_t func, bool reverse )
{
    if ( reverse )
    {
        switch ( func )
        {
        case SHADER_DEPTHFUNC_NEARER: return D3D11_COMPARISON_GREATER;
        case SHADER_DEPTHFUNC_FARTHER: return D3D11_COMPARISON_LESS;
        case SHADER_DEPTHFUNC_NEAREROREQUAL: return D3D11_COMPARISON_GREATER_EQUAL;
        case SHADER_DEPTHFUNC_FARTHEROREQUAL: return D3D11_COMPARISON_LESS_EQUAL;
        default: break;
        }
    }
    return static_cast<D3D11_COMPARISON_FUNC>( int( func ) + 1 );
}

bool BindFixedState( const SourceSnapshot &snapshot, const SourceRenderContext &state,
                     const MeshInstanceData_t &instance, bool hasCommands )
{
    const auto &dynamic = state.Pipeline();
    const auto &pass = state.PassState();
    D3D11_BLEND_DESC blend{};
    auto &target = blend.RenderTarget[0];
    const auto &rgb = snapshot.colorBlend;
    const auto &alpha = snapshot.separateAlpha ? snapshot.alphaBlend : rgb;
    target.RenderTargetWriteMask = ( dynamic.colorWrite.value_or( snapshot.colorWrite ) ? 7 : 0 ) |
                                   ( dynamic.alphaWrite.value_or( snapshot.alphaWrite ) ? 8 : 0 );
    target.BlendEnable = snapshot.translucent;
    target.SrcBlend = Factor( rgb.src, false );
    target.DestBlend = Factor( rgb.dst, false );
    target.BlendOp = static_cast<D3D11_BLEND_OP>( int( rgb.op ) + 1 );
    target.SrcBlendAlpha = Factor( alpha.src, true );
    target.DestBlendAlpha = Factor( alpha.dst, true );
    target.BlendOpAlpha = static_cast<D3D11_BLEND_OP>( int( alpha.op ) + 1 );
    blend.AlphaToCoverageEnable = dynamic.alphaCoverage || snapshot.alphaToCoverage;
    auto *bs = resources.blend.Resolve( blend, &ID3D11Device::CreateBlendState );

    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = dynamic.depthWrite.has_value() || snapshot.depthTest;
    depth.DepthWriteMask = dynamic.depthWrite.value_or( snapshot.depthWrite ) ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = dynamic.equal ? D3D11_COMPARISON_EQUAL :
                      DepthComparison( snapshot.depthFunc, g_pShaderUtil->GetConfig().bReverseDepth );
    const auto &stencil = hasCommands && instance.m_pStencilState ? *instance.m_pStencilState : dynamic.stencil;
    depth.StencilEnable = stencil.m_bEnable;
    depth.StencilReadMask = UINT8( stencil.m_nTestMask );
    depth.StencilWriteMask = UINT8( stencil.m_nWriteMask );
    depth.FrontFace = { static_cast<D3D11_STENCIL_OP>( stencil.m_FailOp ),
                        static_cast<D3D11_STENCIL_OP>( stencil.m_ZFailOp ),
                        static_cast<D3D11_STENCIL_OP>( stencil.m_PassOp ),
                        static_cast<D3D11_COMPARISON_FUNC>( stencil.m_CompareFunc ) };
    depth.BackFace = depth.FrontFace;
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
    // D3D9 supplies a normalized offset. In D3D11 one integer unit is
    // the smallest change of the current UNORM depth format.
    const auto *surface = Textures().Describe( pass.depth );
    const bool d16 = surface && ( surface->format == IMAGE_FORMAT_NV_DST16 || surface->format == IMAGE_FORMAT_ATI_DST16 );
    raster.DepthBias = int( std::round( (std::clamp)( bias, -1.f, 1.f ) * ( d16 ? 65535.f : 16777215.f ) ) );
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
D3D11_TEXTURE_ADDRESS_MODE Address( ShaderTexWrapMode_t mode )
{
    switch ( mode )
    {
    case SHADER_TEXWRAPMODE_REPEAT: return D3D11_TEXTURE_ADDRESS_WRAP;
    case SHADER_TEXWRAPMODE_BORDER: return D3D11_TEXTURE_ADDRESS_BORDER;
    default: return D3D11_TEXTURE_ADDRESS_CLAMP;
    }
}

ID3D11SamplerState *Sampler( const SourceSampler &source, int anisotropy, bool point, bool shadow, bool mip = true )
{
    D3D11_SAMPLER_DESC desc{};
    const auto minMode = source.minification;
    desc.AddressU = Address( source.wrap[0] );
    desc.AddressV = Address( source.wrap[1] );
    desc.AddressW = Address( source.wrap[2] );
    desc.ComparisonFunc = shadow ? D3D11_COMPARISON_LESS_EQUAL : D3D11_COMPARISON_NEVER;
    desc.MaxLOD = mip && ( point || minMode >= SHADER_TEXFILTERMODE_NEAREST_MIPMAP_NEAREST ) ? D3D11_FLOAT32_MAX : 0.f;
    desc.MaxAnisotropy = UINT( (std::clamp)( anisotropy, 1, 16 ) );
    const auto reduction = shadow ? D3D11_FILTER_REDUCTION_TYPE_COMPARISON : D3D11_FILTER_REDUCTION_TYPE_STANDARD;
    if ( !point && ( minMode == SHADER_TEXFILTERMODE_ANISOTROPIC ||
                      source.magnification == SHADER_TEXFILTERMODE_ANISOTROPIC ) )
        desc.Filter = D3D11_ENCODE_ANISOTROPIC_FILTER( reduction );
    else
    {
        const bool linearMin = minMode == SHADER_TEXFILTERMODE_LINEAR || minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_NEAREST ||
                               minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
        const bool linearMip = minMode == SHADER_TEXFILTERMODE_NEAREST_MIPMAP_LINEAR || minMode == SHADER_TEXFILTERMODE_LINEAR_MIPMAP_LINEAR;
        auto filter = [point]( bool linear ) { return linear && !point ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT; };
        desc.Filter = D3D11_ENCODE_BASIC_FILTER( filter( linearMin ), filter( source.magnification == SHADER_TEXFILTERMODE_LINEAR ),
                                                filter( linearMip ), reduction );
    }
    return resources.sampler.Resolve( desc, &ID3D11Device::CreateSamplerState );
}

bool BindSamplers( const SourceSnapshot &snapshot, const SourceRenderContext &state )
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
                         ( snapshot.shadowFilterMask & bit ) != 0, point || config.bMipMapTextures );
        if ( !ps[i] ) return false;
    }
    for ( UINT i = 0; i < ARRAYSIZE( vs ); ++i )
    {
        const int handle = state.VertexTextureBindings()[i];
        if ( handle == INVALID_SHADERAPI_TEXTURE_HANDLE ) continue;
        vs[i] = Sampler( pipeline.Sampler( handle ), pipeline.anisotropy, false, false );
        if ( !vs[i] ) return false;
    }
    Context()->PSSetSamplers( 0, ARRAYSIZE( ps ), ps );
    Context()->VSSetSamplers( 0, ARRAYSIZE( vs ), vs );
    return true;
}

bool UpdateState( ComPtr<ID3D11Buffer> &buffer, const std::array<float, 4> &state )
{
    if ( !buffer )
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof( state );
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA data{ state.data() };
        return SUCCEEDED( Device()->CreateBuffer( &desc, &data, &buffer ) );
    }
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
    if ( !UpdateState( resources.viewport, { 1.f / viewport.Width, -1.f / viewport.Height, 0, 0 } ) ||
         !UpdateState( resources.alpha, { snapshot.alphaRef / 255.f, float( snapshot.alphaFunc ),
                                          float( snapshot.alphaTested ), float( snapshot.srgbWrite && !state.Pipeline().linear ) } ) )
        return false;
    auto *ctx = Context();
    ctx->RSSetViewports( 1, &viewport );
    ctx->VSSetConstantBuffers( 2, 1, resources.viewport.GetAddressOf() );
    ctx->PSSetConstantBuffers( 2, 1, resources.alpha.GetAddressOf() );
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
                                    const MeshInstanceData_t &instance, const unsigned char *commands )
{
    if ( !m_upload || !CommitMatrices( true ) || !ExecuteInstanceCommands( commands, instance ) ) return false;
    const auto &state = RenderContext();
    return !state.PassState().bindingFailed && BindPrograms( snapshot, state, format, *m_upload ) &&
           BindFixedState( snapshot, state, instance, commands != nullptr ) && BindSamplers( snapshot, state ) &&
           BindStateConstants( snapshot, state );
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
