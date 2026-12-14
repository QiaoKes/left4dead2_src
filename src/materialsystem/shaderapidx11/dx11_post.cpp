#include "dx11_post.h"
#include "dx11_scene.h"
#include "materialsystem/dx11_quality.h"
#include "dx11_backend.h"
#include "dx11_mesh.h"
#include "dx11_texture.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <utility>
#include "tier0/dbg.h"
#include "tier0/icommandline.h"

namespace DX11
{
namespace
{
#include "PostVS.inc"
#include "PostLuminancePS.inc"
#include "PostCopyPS.inc"
#include "PostReducePS.inc"
#include "PostExposurePS.inc"
#include "PostBloomPS.inc"
#include "PostBlurPS.inc"
#include "PostCompositePS.inc"
#include "PostSmaaEdgePSHIGH.inc"
#include "PostSmaaEdgePSULTRA.inc"
#include "PostSmaaWeightPSHIGH.inc"
#include "PostSmaaWeightPSULTRA.inc"
#include "PostSmaaBlendPSHIGH.inc"
#include "thirdparty/smaa/AreaTex.h"
#include "thirdparty/smaa/SearchTex.h"
static_assert( sizeof( areaTexBytes ) == AREATEX_SIZE && sizeof( searchTexBytes ) == SEARCHTEX_SIZE );

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

struct Surface
{
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
};

struct MotionBlur
{
    float vector[4], viewport[4];
    float limit, samples;
};

struct PostState
{
    Surface scene, meter, exposure[2], bloom[2], smaaColor, smaaEdges, smaaWeights;
    Surface encoded, area, search;
    ComPtr<ID3D11SamplerState> point;
    ComPtr<ID3D11Buffer> metrics;
    bool reported = false;
    int width, height, quarterWidth, quarterHeight;
    int currentExposure = 0;
    Clock::time_point lastFrame{};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> copy, reduce, adapt, bright, blur, composite, luminance,
        smaaEdge, smaaWeight, smaaBlend;
    PostParams params{};
    MotionBlur motion{};
    float scale = 1.f;
    bool measured = false;
    ComPtr<ID3D11SamplerState> linear;
    ComPtr<ID3D11Buffer> constants;
};
PostState post{};

struct alignas( 16 ) Settings
{
    float step[2], deltaTime, bloomScale;
    float exposureScale, desaturation, modulate, fadeBlack;
    float weights[4], fade[4];
    float contrast[4], blurredVignette, topVignette, grain, time;
    MotionBlur motion;
    unsigned filteredEffects, padding;
    float vomitColor1[4], vomitColor2[4];
};
static_assert( sizeof( Settings ) == 176 );

bool Failed( HRESULT hr, const char *name )
{
    if ( SUCCEEDED( hr ) )
        return false;
    Warning( "DX11: post-processing %s failed (0x%08lX)\n", name, static_cast<unsigned long>( hr ) );
    return true;
}

bool Allocate( Surface &out, int width, int height, DXGI_FORMAT format, bool mipmaps = false )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = format;
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.MipLevels = mipmaps ? 0 : 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = mipmaps ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
    ComPtr<ID3D11Texture2D> texture;
    return !Failed( Device()->CreateTexture2D( &desc, nullptr, &texture ), "texture" ) &&
           !Failed( Device()->CreateRenderTargetView( texture.Get(), nullptr, &out.target ), "RTV" ) &&
           !Failed( Device()->CreateShaderResourceView( texture.Get(), nullptr, &out.view ), "SRV" );
}

bool Update( const Settings &settings )
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if ( Failed( Context()->Map( post.constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped ), "constants map" ) )
        return false;
    std::memcpy( mapped.pData, &settings, sizeof( settings ) );
    Context()->Unmap( post.constants.Get(), 0 );
    return true;
}

void Pass( ID3D11PixelShader *shader, ID3D11RenderTargetView *output, int width, int height,
           const Surface &source, const Surface *exposure = nullptr, const Surface *bloom = nullptr )
{
    auto *context = Context();
    ID3D11ShaderResourceView *inputs[] = { source.view.Get(), exposure ? exposure->view.Get() : nullptr,
                                          bloom ? bloom->view.Get() : nullptr };
    context->OMSetRenderTargets( 1, &output, nullptr );
    SetViewport( 0, 0, width, height, 0, 1 );
    context->PSSetShader( shader, nullptr, 0 );
    context->PSSetShaderResources( 0, ARRAYSIZE( inputs ), inputs );
    context->Draw( 3, 0 );
    CountFullscreenDraw();
    // Each ping-pong input can become an output on the next pass.
    ID3D11ShaderResourceView *empty[3]{};
    context->PSSetShaderResources( 0, ARRAYSIZE( empty ), empty );
}

bool Composite( ID3D11RenderTargetView *output, float bloomScale, float exposureScale )
{
    Settings settings{};
    const auto now = Clock::now();
    const float elapsed = std::chrono::duration<float>( now - post.lastFrame ).count();
    settings.deltaTime = post.lastFrame == Clock::time_point{} ? 0.0f : std::clamp( elapsed, 0.f, 0.1f );
    settings.bloomScale = std::clamp( bloomScale, 0.f, 8.f ) * 0.08f;
    settings.exposureScale = std::clamp( exposureScale, 0.01f, 32.f );
    // The client already adapts its exposure using the histogram queries.
    // Keep the logarithmic GPU meter only for clients with no histogram.
    if ( post.measured )
        settings.exposureScale *= post.scale;
    settings.desaturation = post.params.desaturation;
    settings.modulate = post.params.modulate;
    settings.fadeBlack = post.params.fadeBlack;
    std::memcpy( settings.weights, post.params.weights, sizeof( settings.weights ) );
    std::memcpy( settings.fade, post.params.fade, sizeof( settings.fade ) );
    std::memcpy( settings.contrast, post.params.contrast, sizeof( settings.contrast ) );
    settings.blurredVignette = post.params.blurredVignette;
    settings.topVignette = post.params.vignette ? post.params.topVignette : 0;
    settings.grain = post.params.noise && post.height >= 720 ? post.params.grain : 0;
    settings.time = float( std::fmod( std::chrono::duration<double>( now.time_since_epoch() ).count(), 1000.0 ) );
    settings.motion = post.motion;
    settings.filteredEffects = DX11Quality::FilteredEffects() && !SceneDebugMode();
    if ( post.params.vomit )
    {
        std::memcpy( settings.vomitColor1, post.params.vomitColor1, sizeof( settings.vomitColor1 ) );
        std::memcpy( settings.vomitColor2, post.params.vomitColor2, sizeof( settings.vomitColor2 ) );
        settings.vomitColor2[3] = 1;
    }
    static const bool trace = CommandLine()->FindParm( "-dx11poststats" ) != 0;
    static Clock::time_point lastReport{};
    if ( trace && now - lastReport >= std::chrono::seconds( 1 ) )
    {
        Msg( "DX11: post histogram=%d clientScale=%.4f appliedScale=%.4f LUT=%.3f contrast=%.3f/%.3f "
             "vignette=%.3f blurEdge=%.3f grain=%.3f motionSamples=%d\n",
             post.measured, post.scale, settings.exposureScale, settings.weights[0],
             settings.contrast[0], settings.contrast[1], settings.topVignette, settings.blurredVignette,
             settings.grain, int( settings.motion.samples ) );
        lastReport = now;
    }
    if ( !Update( settings ) )
        return false;

    // The 1x1 mip and both history values stay GPU-resident. No frame readback.
    if ( !post.measured )
    {
        Pass( post.reduce.Get(), post.meter.target.Get(), 64, 64, post.scene );
        Context()->OMSetRenderTargets( 0, nullptr, nullptr );
        Context()->GenerateMips( post.meter.view.Get() );
        auto &previous = post.exposure[post.currentExposure];
        post.currentExposure ^= 1;
        Pass( post.adapt.Get(), post.exposure[post.currentExposure].target.Get(), 1, 1, post.meter, &previous );
        post.lastFrame = now;
    }
    auto &current = post.exposure[post.currentExposure];

    const bool needsBlur = settings.bloomScale > 0 || settings.contrast[0] != 0 ||
                           settings.contrast[1] != 0 || settings.blurredVignette != 0 || post.params.vomit;
    if ( needsBlur )
    {
        const int w = post.quarterWidth, h = post.quarterHeight;
        // Local contrast and gameplay overlays also consume the blurred alpha.
        // Publish the pair only when both targets are usable after a resize.
        if ( !post.bloom[0].view )
        {
            Surface pair[2];
            for ( auto &surface : pair )
                if ( !Allocate( surface, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT ) )
                    return false;
            for ( int i = 0; i < 2; ++i )
                post.bloom[i] = std::move( pair[i] );
        }
        Pass( post.bright.Get(), post.bloom[0].target.Get(), w, h, post.scene, &current );
        settings.step[0] = 1.f / w;
        if ( !Update( settings ) )
            return false;
        Pass( post.blur.Get(), post.bloom[1].target.Get(), w, h, post.bloom[0] );
        settings.step[0] = 0;
        settings.step[1] = 1.f / h;
        if ( !Update( settings ) )
            return false;
        Pass( post.blur.Get(), post.bloom[0].target.Get(), w, h, post.bloom[1] );
    }
    if ( post.params.vomit ) post.params.vomit->Bind( Context(), 5 );
    if ( settings.grain > 0 ) post.params.noise->Bind( Context(), 6 );
    if ( settings.topVignette != 0 ) post.params.vignette->Bind( Context(), 7 );
    Context()->PSSetShaderResources( 8, 4, post.params.lookups );
    Pass( post.composite.Get(), output, post.width, post.height, post.scene, &current,
          needsBlur ? &post.bloom[0] : nullptr );
    ID3D11ShaderResourceView *empty[7]{};
    Context()->PSSetShaderResources( 5, 7, empty );
    return true;
}

int SmaaMode()
{
    static const int mode = DX11Quality::SceneDebug() || CommandLine()->FindParm( "-dx11nopost" )
                          ? 0 : DX11Quality::Smaa();
    return mode;
}

bool Lookup( Surface &out, DXGI_FORMAT format, UINT width, UINT height, UINT pitch, const void *bytes )
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA data{ bytes, pitch, 0 };
    ComPtr<ID3D11Texture2D> texture;
    return !Failed( Device()->CreateTexture2D( &desc, &data, &texture ), "SMAA lookup" ) &&
           !Failed( Device()->CreateShaderResourceView( texture.Get(), nullptr, &out.view ), "SMAA lookup SRV" );
}

bool CreateSmaa( PostState &next, D3D11_SAMPLER_DESC sampler )
{
    auto *device = Device();
    const int w = next.width, h = next.height;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> texture;
    D3D11_RENDER_TARGET_VIEW_DESC target{};
    target.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    target.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = target.Format;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    auto &color = next.smaaColor;
    if ( Failed( device->CreateTexture2D( &desc, nullptr, &texture ), "SMAA color" ) ||
         Failed( device->CreateRenderTargetView( texture.Get(), &target, &color.target ), "SMAA RTV" ) ||
         Failed( device->CreateShaderResourceView( texture.Get(), &view, &color.view ), "SMAA linear SRV" ) )
        return false;
    // Detect in display space, but use the sRGB view for linear neighborhood blending.
    view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    const float metrics[] = { 1.f / w, 1.f / h, float( w ), float( h ) };
    D3D11_SUBRESOURCE_DATA initial{ metrics, 0, 0 };
    D3D11_BUFFER_DESC buffer{};
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.ByteWidth = sizeof( metrics );
    return !Failed( device->CreateShaderResourceView( texture.Get(), &view, &next.encoded.view ), "SMAA encoded SRV" ) &&
           !Failed( device->CreateSamplerState( &sampler, &next.point ), "SMAA point" ) &&
           !Failed( device->CreateBuffer( &buffer, &initial, &next.metrics ), "SMAA metrics" ) &&
           Allocate( next.smaaEdges, w, h, DXGI_FORMAT_R8G8_UNORM ) &&
           Allocate( next.smaaWeights, w, h, DXGI_FORMAT_R8G8B8A8_UNORM ) &&
           Lookup( next.area, DXGI_FORMAT_R8G8_UNORM, AREATEX_WIDTH, AREATEX_HEIGHT, AREATEX_PITCH, areaTexBytes ) &&
           Lookup( next.search, DXGI_FORMAT_R8_UNORM, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, SEARCHTEX_PITCH, searchTexBytes );
}

void ResolveSmaa( ID3D11RenderTargetView *output )
{
    auto *ctx = Context();
    const float clear[4]{};
    ctx->ClearRenderTargetView( post.smaaEdges.target.Get(), clear ); // Luma detection discards non-edges.
    ctx->PSSetConstantBuffers( 0, 1, post.metrics.GetAddressOf() );
    ctx->PSSetSamplers( 1, 1, post.point.GetAddressOf() );
    Pass( post.smaaEdge.Get(), post.smaaEdges.target.Get(), post.width, post.height, post.encoded );
    Pass( post.smaaWeight.Get(), post.smaaWeights.target.Get(), post.width, post.height,
          post.smaaEdges, &post.area, &post.search );
    Pass( post.smaaBlend.Get(), output, post.width, post.height, post.smaaColor, &post.smaaWeights );
}
}

ColorVolume::~ColorVolume()
{
    if ( view ) view->Release();
    if ( texture ) texture->Release();
}

bool ColorVolume::Upload( int z, const void *pixels, int pitch, bool bgra )
{
    if ( unsigned( z ) >= 32 || !pixels || !Device() || !Context() || ( pitch && pitch < 128 ) )
        return false;
    if ( !texture )
    {
        D3D11_TEXTURE3D_DESC desc{};
        desc.Width = desc.Height = desc.Depth = 32;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture3D> volume;
        if ( Failed( Device()->CreateTexture3D( &desc, nullptr, &volume ), "LUT" ) ||
             Failed( Device()->CreateShaderResourceView( volume.Get(), nullptr, &view ), "LUT view" ) )
            return false;
        texture = volume.Detach();
    }
    // BGRA 3D resources are not required on FL11 hardware. Repack only on upload.
    unsigned char rgba[32 * 32 * 4];
    for ( int y = 0; y < 32; ++y )
    {
        const auto *row = static_cast<const unsigned char *>( pixels ) + y * ( pitch ? pitch : 128 );
        for ( int x = 0; x < 128; x += 4 )
        {
            auto *out = rgba + y * 128 + x;
            out[0] = row[x + ( bgra ? 2 : 0 )];
            out[1] = row[x + 1];
            out[2] = row[x + ( bgra ? 0 : 2 )];
            out[3] = 255;
        }
    }
    const D3D11_BOX box{ 0, 0, UINT( z ), 32, 32, UINT( z + 1 ) };
    Context()->UpdateSubresource( texture, 0, &box, rgba, 128, sizeof( rgba ) );
    slices |= 1u << z;
    return true;
}

void SetMotionBlur( const float *motion, const float *viewport, float maxBlur )
{
    post.motion = {};
    const float length = std::abs( motion[0] ) + std::abs( motion[1] ) +
                         std::abs( motion[2] ) + std::abs( motion[3] );
    if ( !( length > 0 && maxBlur > 0 && viewport[3] > viewport[0] && viewport[2] > viewport[1] ) )
        return;
    std::memcpy( post.motion.vector, motion, sizeof( post.motion.vector ) );
    std::memcpy( post.motion.viewport, viewport, sizeof( post.motion.viewport ) );
    const bool split = viewport[0] > 0 || viewport[1] > 0 || viewport[2] < 1 || viewport[3] < 1;
    post.motion.limit = split ? maxBlur * 0.25f : maxBlur;
    const int budget = post.height >= 1080 ? 14 : post.height >= 720 ? 10 : 6;
    post.motion.samples = float( std::max( 1, int( budget * std::min( 1.f, 2 * length / maxBlur ) ) ) );
}

void SetPostParams( const PostParams &params )
{
    post.params = params;
    static bool reported = false;
    if ( !reported && params.lookups[0] )
    {
        Msg( "DX11: active color correction LUT, first weight %f\n", params.weights[0] );
        reported = true;
    }
}

void SetExposure( float scale )
{
    if ( scale > 0.f )
        post.scale = std::clamp( scale, 0.001f, 100.f );
}

struct PixelQuery
{
    ComPtr<ID3D11Query> gpu;
    ID3D11Device *owner = nullptr; // Kept alive by gpu.
    enum class State { Idle, ProxyDrawing, ProxyReady, LuminanceReady } state = State::Idle;

    bool Prepare()
    {
        if ( !Device() || !Context() ) return false;
        if ( owner == Device() && gpu ) return true;
        const D3D11_QUERY_DESC desc{ D3D11_QUERY_OCCLUSION, 0 };
        owner = nullptr;
        if ( Failed( Device()->CreateQuery( &desc, gpu.ReleaseAndGetAddressOf() ), "pixel query" ) )
            return false;
        owner = Device();
        return true;
    }
};
static PixelQuery *activeQuery;

PixelQuery *CreatePixelQuery() { return new PixelQuery; }
void DestroyPixelQuery( PixelQuery *query )
{
    if ( activeQuery == query ) EndPixelQuery( query );
    delete query;
}
void BeginPixelQuery( PixelQuery *query )
{
    if ( activeQuery ) EndPixelQuery( activeQuery );
    activeQuery = query;
    if ( query ) query->state = PixelQuery::State::Idle;
}
bool BeginProxyPixels()
{
    // Start only when there is actual proxy geometry. A query may span several batches.
    if ( !activeQuery ) return false;
    if ( activeQuery->state == PixelQuery::State::ProxyDrawing ) return true;
    if ( activeQuery->state != PixelQuery::State::Idle || !activeQuery->Prepare() ) return false;
    Context()->Begin( activeQuery->gpu.Get() );
    activeQuery->state = PixelQuery::State::ProxyDrawing;
    return true;
}
void EndPixelQuery( PixelQuery *query )
{
    if ( !query || activeQuery != query ) return;
    if ( query->state == PixelQuery::State::ProxyDrawing )
    {
        if ( Context() && query->owner == Device() )
        {
            Context()->End( query->gpu.Get() );
            query->state = PixelQuery::State::ProxyReady;
        }
        else query->state = PixelQuery::State::Idle;
    }
    activeQuery = nullptr;
}
int QueryPixels( PixelQuery *query, bool flush )
{
    // Unsupported occlusion proxy draws must not make scene geometry disappear.
    if ( !query || query->state == PixelQuery::State::Idle || !Context() ) return 1;
    if ( query->state == PixelQuery::State::ProxyDrawing ) return -1;
    if ( query->owner != Device() ) return -2;
    UINT64 pixels{};
    const HRESULT hr = Context()->GetData( query->gpu.Get(), &pixels, sizeof( pixels ),
                                            flush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH );
    if ( hr == S_FALSE ) return -1; // OCCLUSION_QUERY_RESULT_PENDING
    if ( FAILED( hr ) ) return -2; // OCCLUSION_QUERY_RESULT_ERROR
    if ( query->state == PixelQuery::State::LuminanceReady && !post.measured && SceneTarget() && pixels )
    {
        // Avoid applying both our fallback exposure and the client scale.
        const float neutral[4]{ 1, 1, 1, 1 };
        Context()->ClearRenderTargetView( post.exposure[post.currentExposure].target.Get(), neutral );
        post.measured = true;
        Msg( "DX11: Source luminance histogram active, exposure=%f\n", post.scale );
    }
    return int( std::min<UINT64>( pixels, INT_MAX ) );
}

void MeasureLuminance( float low, float high, float centerWidth, float centerHeight )
{
    if ( !activeQuery || activeQuery->state != PixelQuery::State::Idle || !SceneTarget() ||
         !activeQuery->Prepare() || !BindState( false, DepthMode::Disabled ) ) return;
    Settings params{};
    params.step[0] = low;
    params.step[1] = high;
    params.exposureScale = post.scale;
    params.deltaTime = std::clamp( centerWidth, 0.f, 1.f );
    params.bloomScale = std::clamp( centerHeight, 0.f, 1.f );
    if ( !Update( params ) ) return;
    auto *ctx = Context();
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    ctx->OMGetRenderTargets( 1, &target, &depth );
    ctx->OMSetRenderTargets( 0, nullptr, depth.Get() );
    ctx->IASetInputLayout( nullptr );
    ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    ctx->VSSetShader( post.vs.Get(), nullptr, 0 );
    ctx->PSSetShader( post.luminance.Get(), nullptr, 0 );
    ctx->PSSetConstantBuffers( 0, 1, post.constants.GetAddressOf() );
    ctx->PSSetShaderResources( 0, 1, post.scene.view.GetAddressOf() );
    ctx->Begin( activeQuery->gpu.Get() );
    ctx->Draw( 3, 0 );
    CountFullscreenDraw();
    ctx->End( activeQuery->gpu.Get() );
    activeQuery->state = PixelQuery::State::LuminanceReady;
    ID3D11ShaderResourceView *empty = nullptr;
    ctx->PSSetShaderResources( 0, 1, &empty );
    ctx->OMSetRenderTargets( 1, target.GetAddressOf(), depth.Get() );
}

bool CreatePost( int width, int height )
{
    if ( !Device() || !Context() || width < 1 || height < 1 )
        return false;
    PostState next{};
    next.width = width;
    next.height = height;
    next.quarterWidth = ( width + 3 ) / 4;
    next.quarterHeight = ( height + 3 ) / 4;
    constexpr auto fp16 = DXGI_FORMAT_R16G16B16A16_FLOAT;
    const bool smaa = SmaaMode() > 0;
    if ( !Allocate( next.scene, width, height, fp16 ) ||
         !Allocate( next.meter, 64, 64, DXGI_FORMAT_R16_FLOAT, true ) )
        return false;
    constexpr float initial[] = { 1.f, 1.f, 1.f, 1.f };
    for ( int i = 0; i < 2; ++i )
    {
        if ( !Allocate( next.exposure[i], 1, 1, DXGI_FORMAT_R16_FLOAT ) )
            return false;
        Context()->ClearRenderTargetView( next.exposure[i].target.Get(), initial );
    }

    auto *device = Device();
    auto pixel = [device]( auto &shader, const auto &code, const char *name ) {
        return !Failed( device->CreatePixelShader( code, sizeof( code ), nullptr, &shader ), name );
    };
    if ( Failed( device->CreateVertexShader( g_PostVS, sizeof( g_PostVS ), nullptr, &next.vs ), "PostVS" ) ||
         !pixel( next.luminance, g_PostLuminancePS, "PostLuminancePS" ) ||
         !pixel( next.copy, g_PostCopyPS, "PostCopyPS" ) ||
         !pixel( next.reduce, g_PostReducePS, "PostReducePS" ) ||
         !pixel( next.adapt, g_PostExposurePS, "PostExposurePS" ) ||
         !pixel( next.bright, g_PostBloomPS, "PostBloomPS" ) ||
         !pixel( next.blur, g_PostBlurPS, "PostBlurPS" ) ||
         !pixel( next.composite, g_PostCompositePS, "PostCompositePS" ) )
        return false;
    if ( smaa )
    {
        const bool ultra = SmaaMode() == 2;
        if ( !( ultra ? pixel( next.smaaEdge, g_PostSmaaEdgePSULTRA, "Ultra edges" )
                      : pixel( next.smaaEdge, g_PostSmaaEdgePSHIGH, "High edges" ) ) ||
             !( ultra ? pixel( next.smaaWeight, g_PostSmaaWeightPSULTRA, "Ultra weights" )
                      : pixel( next.smaaWeight, g_PostSmaaWeightPSHIGH, "High weights" ) ) ||
             !pixel( next.smaaBlend, g_PostSmaaBlendPSHIGH, "SMAA blend" ) )
            return false;
    }

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof( Settings );
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if ( Failed( device->CreateSamplerState( &sampler, &next.linear ), "sampler" ) ||
         Failed( device->CreateBuffer( &buffer, nullptr, &next.constants ), "constants" ) )
        return false;
    if ( smaa && !CreateSmaa( next, sampler ) ) return false;
    post = std::move( next );
    return true;
}

void ReleasePost()
{
    if ( activeQuery ) EndPixelQuery( activeQuery );
    post = {};
}
ID3D11RenderTargetView *SceneTarget() { return post.scene.target.Get(); }

bool ResolvePost( ID3D11RenderTargetView *srgbOutput, bool effects, float bloomScale, float exposureScale )
{
    if ( !srgbOutput || !SceneTarget() || !BindState( false, DepthMode::Disabled ) )
        return false;
    auto *context = Context();
    ComPtr<ID3D11SamplerState> savedLinear, savedPoint;
    ComPtr<ID3D11Buffer> savedConstants;
    context->PSGetSamplers( 0, 1, &savedLinear );
    context->PSGetSamplers( 1, 1, &savedPoint );
    context->PSGetConstantBuffers( 0, 1, &savedConstants );
    UINT count = 1;
    D3D11_VIEWPORT viewport{};
    context->RSGetViewports( &count, &viewport );
    context->IASetInputLayout( nullptr );
    context->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    context->VSSetShader( post.vs.Get(), nullptr, 0 );
    context->PSSetSamplers( 0, 1, post.linear.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, post.constants.GetAddressOf() );
    bool ok = true;
    if ( effects )
    {
        const int mode = SmaaMode();
        ok = Composite( mode > 0 ? post.smaaColor.target.Get() : srgbOutput, bloomScale, exposureScale );
        if ( ok && mode > 0 ) ResolveSmaa( srgbOutput );
        if ( ok && !post.reported )
        {
            Msg( "DX11_SMAA mode=%d size=%dx%d passes=%d\n", mode, post.width, post.height, mode ? 3 : 0 );
            post.reported = true;
        }
    }
    else
        Pass( post.copy.Get(), srgbOutput, post.width, post.height, post.scene );
    context->PSSetSamplers( 0, 1, savedLinear.GetAddressOf() );
    context->PSSetSamplers( 1, 1, savedPoint.GetAddressOf() );
    context->PSSetConstantBuffers( 0, 1, savedConstants.GetAddressOf() );
    post.params = {};
    post.motion = {};
    if ( count )
        context->RSSetViewports( 1, &viewport );
    return ok;
}
}
