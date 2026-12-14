#include "dx11_unlit.h"
#include "dx11_backend.h"
#include "dx11_texture.h"
#include "dx11_mesh.h"
#include "dx11_shader.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "filesystem.h"
#include "bitmap/tgawriter.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "tier1/utlbuffer.h"
#include "vtf/vtf.h"

namespace DX11
{
static Microsoft::WRL::ComPtr<ID3D11BlendState> proxyMask;
static Microsoft::WRL::ComPtr<ID3D11BlendState> particleBlend[3];

static bool BindParticleBlend( const UnlitDraw &draw )
{
    // SpriteCard's emissive layer is already weighted in the pixel shader.
    // Multiplying it by source alpha again suppresses fire in transparent texels.
    const bool one = draw.addBaseTexture2 != 0 || draw.addSelf != 0 || draw.addOverBlend;
    const bool additive = !one && draw.additive;
    auto &state = particleBlend[one ? 2 : additive ? 1 : 0];
    if ( !state )
    {
        D3D11_BLEND_DESC desc{};
        auto &rt = desc.RenderTarget[0];
        rt.BlendEnable = TRUE;
        rt.SrcBlend = one ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA;
        rt.DestBlend = additive ? D3D11_BLEND_ONE : D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D11_BLEND_ZERO;
        rt.DestBlendAlpha = D3D11_BLEND_ONE;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN |
                                   D3D11_COLOR_WRITE_ENABLE_BLUE;
        if ( FAILED( Device()->CreateBlendState( &desc, &state ) ) ) return false;
    }
    Context()->OMSetBlendState( state.Get(), nullptr, ~0u );
    return true;
}

bool DrawOcclusionProxy( const UnlitDraw &draw, const Vertex *vertices, unsigned vertexCount,
                         const unsigned short *indices, unsigned indexCount )
{
    if ( !proxyMask )
    {
        D3D11_BLEND_DESC desc{}; // Zero write mask, including destination alpha.
        if ( FAILED( Device()->CreateBlendState( &desc, &proxyMask ) ) )
            return false;
    }
    if ( !BindState( false, draw.depth, draw.clip ) || !BindUnlit( Device(), Context(), draw ) )
        return false;
    Context()->OMSetBlendState( proxyMask.Get(), nullptr, ~0u );
    Context()->PSSetShader( nullptr, nullptr, 0 );
    return DrawIndexed( Device(), Context(), vertices, vertexCount, indices, indexCount );
}

bool DrawUnlit( const Texture &texture, const UnlitDraw &draw, const Vertex *vertices,
                unsigned vertexCount, const unsigned short *indices, unsigned indexCount )
{
    const bool modulate = draw.effect == UnlitEffect::Modulate || draw.effect == UnlitEffect::Shadow ||
                          draw.effect == UnlitEffect::Decal;
    if ( !texture.Levels() || !BindState( draw.translucent, draw.depth, draw.clip, draw.additive, modulate ) ||
         !BindUnlit( Device(), Context(), draw ) )
        return false;
    if ( draw.effect == UnlitEffect::Particle && !BindParticleBlend( draw ) ) return false;
    if ( draw.bindLinearNormal ) texture.BindLinear( Context(), 0 );
    else texture.Bind( Context(), 0 );
    if ( draw.secondary )
        draw.secondary->Bind( Context(), draw.secondary->IsCube() ? 4 : 1 );
    return DrawIndexed( Device(), Context(), vertices, vertexCount, indices, indexCount );
}

namespace
{
struct Layer
{
    DX11::Texture texture;
    bool translucent = false;
    bool alphaTest = false;
    float alphaRef = 0.5f;
    float aspect = 1;

    bool Load( IMaterial *material, IBaseFileSystem *files )
    {
        if ( !material )
            return false;
        bool found = false;
        IMaterialVar *base = material->FindVar( "$basetexture", &found, false );
        if ( !found || V_stricmp( material->GetShaderName(), "UnlitGeneric" ) )
        {
            Warning( "DX11: unsupported preview material %s (%s)\n", material->GetName(), material->GetShaderName() );
            return false;
        }
        char path[MAX_PATH];
        V_snprintf( path, sizeof( path ), "materials/%s.vtf", base->GetStringValue() );
        V_FixSlashes( path, '/' );
        CUtlBuffer bytes;
        if ( !files->ReadFile( path, "GAME", bytes ) )
        {
            Warning( "DX11: unable to read %s\n", path );
            return false;
        }
        IVTFTexture *vtf = CreateVTFTexture();
        if ( !vtf )
            return false;
        const bool loaded = vtf->Unserialize( bytes ) && texture.Upload( Device(), vtf, true );
        if ( loaded )
        {
            aspect = float( vtf->Width() ) / vtf->Height();
            translucent = material->GetMaterialVarFlag( MATERIAL_VAR_TRANSLUCENT );
            alphaTest = material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST );
            IMaterialVar *ref = material->FindVar( "$alphatestreference", &found, false );
            alphaRef = found && ref->IsDefined() && ref->GetFloatValue() > 0 ? ref->GetFloatValue() : 0.5f;
            Msg( "DX11: UnlitGeneric %s -> %s %dx%d format=%d fileMips=%d uploadedMips=%d sRGB blend=%d alphaTest=%d\n",
                 material->GetName(), path, vtf->Width(), vtf->Height(), vtf->Format(), vtf->MipCount(), texture.Levels(),
                 translucent, alphaTest );
        }
        else
            Warning( "DX11: failed to upload %s\n", path );
        DestroyVTFTexture( vtf );
        return loaded;
    }

    bool Draw( float left, float top, float right, float bottom ) const
    {
        const float mvp[] = { 2.f / Width(), 0, 0, 0, 0, -2.f / Height(), 0, 0,
                              0, 0, 1, 0, -1, 1, 0, 1 };
        const DX11::Vertex vertices[] = {
            { { left, top, 0 }, { 0, 0 }, ~0u }, { { right, top, 0 }, { 1, 0 }, ~0u },
            { { right, bottom, 0 }, { 1, 1 }, ~0u }, { { left, bottom, 0 }, { 0, 1 }, ~0u }
        };
        constexpr unsigned short indices[] = { 0, 1, 2, 0, 2, 3 };
        UnlitDraw draw{ mvp };
        draw.translucent = translucent;
        draw.alphaTest = alphaTest;
        draw.alphaRef = alphaRef;
        return DrawUnlit( texture, draw, vertices, 4, indices, 6 );
    }
};

class MaterialPreview final : public IShaderPreview
{
public:
    bool Load( IMaterial *background, IMaterial *overlay, IBaseFileSystem *files ) override
    {
        return Ready() && files && backdrop.Load( background, files ) && logo.Load( overlay, files );
    }

    bool Draw() override
    {
        if ( !Ready() )
            return false;
        const float w = float( Width() ), h = float( Height() );
        const float logoWidth = MIN( w * 0.32f, h * 0.32f * logo.aspect );
        const float left = ( w - logoWidth ) * 0.5f;
        SetViewport( 0, 0, Width(), Height(), 0, 1 );
        return backdrop.Draw( 0, 0, w, h ) &&
               logo.Draw( left, h * 0.08f, w - left, h * 0.08f + logoWidth / logo.aspect );
    }

    bool SaveSnapshot( IBaseFileSystem *files ) override
    {
        // Only the explicit preview command synchronizes GPU and CPU.
        CUtlBuffer pixels, tga;
        pixels.EnsureCapacity( Width() * Height() * 4 );
        auto *data = static_cast<unsigned char *>( pixels.Base() );
        return ReadBackBGRA( data, Width() * 4 ) &&
               TGAWriter::WriteToBuffer( data, tga, Width(), Height(), IMAGE_FORMAT_BGRA8888, IMAGE_FORMAT_RGB888 ) &&
               files->WriteFile( "dx11-preview.tga", "MOD", tga );
    }

    Layer backdrop, logo;
};
MaterialPreview preview;
}

IShaderPreview *Preview() { return &preview; }
void ReleasePreview()
{
    proxyMask.Reset();
    for ( auto &state : particleBlend ) state.Reset();
    preview.backdrop.texture.Reset();
    preview.logo.texture.Reset();
}
}
