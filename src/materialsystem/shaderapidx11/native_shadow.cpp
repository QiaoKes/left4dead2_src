#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "../shaderapidx9/meshbase.h"
#include "tier1/interface.h"
#include "tier0/dbg.h"

namespace DX11
{
namespace
{
VertexFormat_t Format( unsigned flags, int count, const int *sizes, int bones, int user )
{
    VertexFormat_t format = flags & ~VERTEX_FORMAT_USE_EXACT_FORMAT;
    if ( g_pHardwareConfig->SupportsCompressedVertices() == VERTEX_COMPRESSION_NONE )
        format &= ~VERTEX_FORMAT_COMPRESSED;
    if ( bones ) format |= VERTEX_BONEWEIGHT( 2 );
    format |= VERTEX_USERDATA_SIZE( user );
    for ( int i = 0; i < count && i < VERTEX_MAX_TEXTURE_COORDINATES; ++i )
        format |= VERTEX_TEXCOORD_SIZE( i, sizes ? sizes[i] : 2 );
    return format;
}

class NativeShadow final : public IShaderShadow
{
    static SourceSnapshot &State() { return Backend().RenderContext().Shadow(); }

    static void SetSampler( uint32_t &mask, Sampler_t slot, bool enabled )
    {
        if ( slot < 0 || slot >= SHADER_SAMPLER_COUNT || slot >= g_pHardwareConfig->GetSamplerCount() )
        {
            Warning( "DX11: invalid shadow sampler %d.\n", int( slot ) );
            return;
        }
        const auto bit = 1u << slot;
        mask = enabled ? mask | bit : mask & ~bit;
    }
public:
    void SetDefaultState() override { State() = {}; }
    void DepthFunc( ShaderDepthFunc_t func ) override { State().depthFunc = func; }
    void EnableDepthWrites( bool enabled ) override { State().depthWrite = enabled; }
    void EnableDepthTest( bool enabled ) override { State().depthTest = enabled; }
    void EnablePolyOffset( PolygonOffsetMode_t mode ) override { State().offset = mode; }
    void EnableColorWrites( bool enabled ) override { State().colorWrite = enabled; }
    void EnableAlphaWrites( bool enabled ) override { State().alphaWrite = enabled; }
    void EnableBlending( bool enabled ) override { State().translucent = enabled; }
    void BlendFunc( ShaderBlendFactor_t src, ShaderBlendFactor_t dst ) override
    {
        State().colorBlend.src = src;
        State().colorBlend.dst = dst;
    }
    void BlendOp( ShaderBlendOp_t op ) override { State().colorBlend.op = op; }
    void EnableBlendingSeparateAlpha( bool enabled ) override { State().separateAlpha = enabled; }
    void BlendFuncSeparateAlpha( ShaderBlendFactor_t src, ShaderBlendFactor_t dst ) override
    {
        State().alphaBlend.src = src;
        State().alphaBlend.dst = dst;
    }
    void BlendOpSeparateAlpha( ShaderBlendOp_t op ) override { State().alphaBlend.op = op; }
    void EnableAlphaTest( bool enabled ) override { State().alphaTested = enabled; }
    void AlphaFunc( ShaderAlphaFunc_t func, float ref ) override
    {
        State().alphaFunc = func;
        State().alphaRef = int( ref * 255 );
    }
    void PolyMode( ShaderPolyModeFace_t face, ShaderPolyMode_t mode ) override
    {
        if ( face != SHADER_POLYMODEFACE_BACK ) State().fill = mode;
    }
    void EnableCulling( bool enabled ) override { State().cull = enabled; }
    void VertexShaderVertexFormat( unsigned flags, int count, int *sizes, int user ) override
    {
        flags &= ~VERTEX_BONE_INDEX;
        auto &usage = State().vertexUsage;
        bool valid = count >= 0 && user >= 0 && user <= 4;
        for ( int i = 0; sizes && i < count && i < VERTEX_MAX_TEXTURE_COORDINATES; ++i )
            valid = valid && sizes[i] >= 0 && sizes[i] <= 4;
        if ( !valid )
        {
            Warning( "DX11: invalid vertex format dimensions.\n" );
            usage = 0;
            return;
        }
        usage = Format( flags, count, sizes, 0, user );
        // Use the same PC layout and narrow-stream padding as 491f7e1.
        VertexDesc_t desc{};
        alignas(32) unsigned char scratch[512];
        ComputeVertexDesc( scratch, usage, desc );
        if ( desc.m_ActualVertexSize <= 16 )
            usage = Format( flags | VERTEX_POSITION, 1, nullptr, 0, user );
    }
    void SetVertexShader( const char *name, int index ) override
    {
        Backend().RenderContext().SetProgram( true, name, index );
    }
    void SetPixelShader( const char *name, int index ) override
    {
        Backend().RenderContext().SetProgram( false, name, index );
    }
    void EnableSRGBWrite( bool enabled ) override { State().srgbWrite = enabled && g_pHardwareConfig->SupportsSRGB(); }
    void EnableSRGBRead( Sampler_t slot, bool enabled ) override
    {
        SetSampler( State().srgbReadMask, slot, enabled && g_pHardwareConfig->SupportsSRGB() );
    }
    void EnableTexture( Sampler_t slot, bool enabled ) override { SetSampler( State().samplerMask, slot, enabled ); }
    void FogMode( ShaderFogMode_t mode, bool vertex ) override
    {
        State().fog = mode;
        State().vertexFog = vertex;
    }
    void DisableFogGammaCorrection( bool disabled ) override { State().disableFogGamma = disabled; }
    void EnableAlphaToCoverage( bool enabled ) override { State().alphaToCoverage = enabled; }
    void SetShadowDepthFiltering( Sampler_t slot ) override
    {
        if ( g_pHardwareConfig->SupportsFetch4() ) SetSampler( State().shadowFilterMask, slot, true );
    }
    float GetLightMapScaleFactor() const override { return g_pHardwareConfig->GetLightMapScaleFactor(); }
};

NativeShadow shadow;
const SourceSnapshot *Lookup( const SourceRenderContext &context, StateSnapshot_t id )
{
    auto *state = context.FindSnapshot( id );
    if ( !state ) Warning( "DX11: invalid snapshot %d.\n", int( id ) );
    return state;
}
}

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( NativeShadow, IShaderShadow, SHADERSHADOW_INTERFACE_VERSION, shadow )

StateSnapshot_t NativeDeviceBase::TakeSnapshot()
{
    const auto id = RenderContext().TakeSnapshot();
    if ( id < 0 ) Warning( "DX11: snapshot table exhausted.\n" );
    return id;
}

bool NativeDeviceBase::IsTranslucent( StateSnapshot_t id ) const
{
    auto *state = Lookup( RenderContext(), id );
    return state && state->translucent;
}

bool NativeDeviceBase::IsAlphaTested( StateSnapshot_t id ) const
{
    auto *state = Lookup( RenderContext(), id );
    return state && state->alphaTested;
}

bool NativeDeviceBase::IsDepthWriteEnabled( StateSnapshot_t id ) const
{
    auto *state = Lookup( RenderContext(), id );
    return state && state->depthWrite;
}

bool NativeDeviceBase::UsesVertexAndPixelShaders( StateSnapshot_t id ) const
{
    auto *state = Lookup( RenderContext(), id );
    return state && !state->vertexProgram.name.empty();
}

VertexFormat_t NativeDeviceBase::ComputeVertexUsage( int count, StateSnapshot_t *ids ) const
{
    if ( count <= 0 ) return 0;
    if ( !ids )
    {
        Warning( "DX11: missing snapshot list.\n" );
        return 0;
    }
    unsigned flags = 0;
    int bones = 0, user = 0, sizes[VERTEX_MAX_TEXTURE_COORDINATES]{};
    for ( int i = count - 1; i >= 0; --i )
    {
        const auto *state = Lookup( RenderContext(), ids[i] );
        if ( !state ) return 0;
        const auto usage = state->vertexUsage;
        if ( count == 1 ) return usage;
        flags |= VertexFlags( usage );
        if ( NumBoneWeights( usage ) ) bones = NumBoneWeights( usage );
        if ( UserDataSize( usage ) ) user = UserDataSize( usage );
        for ( int j = 0; j < VERTEX_MAX_TEXTURE_COORDINATES; ++j )
            if ( TexCoordSize( j, usage ) > sizes[j] ) sizes[j] = TexCoordSize( j, usage );
    }
    return Format( flags, VERTEX_MAX_TEXTURE_COORDINATES, sizes, bones, user );
}

VertexFormat_t NativeDeviceBase::ComputeVertexFormat( int count, StateSnapshot_t *ids ) const
{
    return ComputeVertexUsage( count, ids );
}

// Every accepted write marks the stage dirty, including forced identical writes.
void NativeDeviceBase::SetVertexShaderConstant( int first, const float *data, int count, bool )
{
    if ( first < 0 || count < 0 || first > g_pHardwareConfig->NumVertexShaderConstants() - count ||
         !RenderContext().SetVertexConstants( first, data, count ) )
    {
        RenderContext().MarkBindingFailed();
        Warning( "DX11: invalid VS constant range %d + %d.\n", first, count );
    }
}

void NativeDeviceBase::SetPixelShaderConstant( int first, const float *data, int count, bool )
{
    if ( first < 0 || count < 0 || first > g_pHardwareConfig->NumPixelShaderConstants() - count ||
         !RenderContext().SetPixelConstants( first, data, count ) )
    {
        RenderContext().MarkBindingFailed();
        Warning( "DX11: invalid PS constant range %d + %d.\n", first, count );
    }
}
}
