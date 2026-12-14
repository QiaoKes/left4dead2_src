// Immediate-context state. The material queue delivers view boundaries in draw order.
namespace
{
struct SceneLayer
{
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> view;
    bool Create( DXGI_FORMAT format, bool half = false )
    {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = half ? ( Width()+1 )/2 : Width(); d.Height = half ? ( Height()+1 )/2 : Height();
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = format;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> texture;
        return SUCCEEDED( Device()->CreateTexture2D( &d, nullptr, &texture ) ) &&
               SUCCEEDED( Device()->CreateRenderTargetView( texture.Get(), nullptr, &target ) ) &&
               SUCCEEDED( Device()->CreateShaderResourceView( texture.Get(), nullptr, &view ) );
    }
};
struct SceneData
{
    SceneLayer layer[6], lastSurface, ao, gi, lastGi, ssr;
    ComPtr<ID3D11PixelShader> aoPS, giPS, ssrPS;
    ComPtr<ID3D11Buffer> effects;
    Snapshot lastDepth;
    ComPtr<ID3D11PixelShader> shaders[4], composite;
    ComPtr<ID3D11VertexShader> fullscreen;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11BlendState> projected;
    TemporalView current{}, previous{};
    bool active = false, composed = false, reportedHistory = false;
    unsigned frames = 0;
};
SceneData scene;
DX11Test::State testState;
bool reportTest = false;
struct alignas(16) SceneInputs
{
    VMatrix inverseProjection, view, projection;
    float dimensions[4];
    unsigned debug, valid, quality, frame;
    TemporalReprojection temporal;
};
static_assert( sizeof( SceneInputs ) == 320 && offsetof( SceneInputs, temporal ) == 224 );

bool CreateSceneBuffers()
{
    if ( scene.constants ) return true;
    constexpr auto rgba = DXGI_FORMAT_R8G8B8A8_UNORM, hdr = DXGI_FORMAT_R11G11B10_FLOAT;
    const DXGI_FORMAT formats[] = { rgba, hdr, hdr, rgba, hdr, rgba };
    for ( int i = 0; i < 6; ++i ) if ( !scene.layer[i].Create( formats[i] ) ) return false;
    if ( !scene.lastSurface.Create( rgba ) ) return false;
    auto *d = Device();
    if ( FAILED( d->CreatePixelShader( g_WorldScenePS, sizeof( g_WorldScenePS ), nullptr, &scene.shaders[0] ) ) ||
         FAILED( d->CreatePixelShader( g_ModelScenePS, sizeof( g_ModelScenePS ), nullptr, &scene.shaders[1] ) ) ||
         FAILED( d->CreatePixelShader( g_ModelPbrScenePS, sizeof( g_ModelPbrScenePS ), nullptr, &scene.shaders[2] ) ) ||
         FAILED( d->CreatePixelShader( g_WorldPbrScenePS, sizeof( g_WorldPbrScenePS ), nullptr, &scene.shaders[3] ) ) ||
         FAILED( d->CreatePixelShader( g_SceneCompositePS, sizeof( g_SceneCompositePS ), nullptr, &scene.composite ) ) ||
         FAILED( d->CreateVertexShader( g_PostVS, sizeof( g_PostVS ), nullptr, &scene.fullscreen ) ) ) return false;
    D3D11_BLEND_DESC blend{};
    blend.IndependentBlendEnable = TRUE;
    auto &rt = blend.RenderTarget[0];
    rt.BlendEnable = TRUE;
    rt.SrcBlend = D3D11_BLEND_SRC_ALPHA; rt.DestBlend = D3D11_BLEND_ONE;
    rt.SrcBlendAlpha = D3D11_BLEND_ONE; rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    blend.RenderTarget[2] = rt;
    blend.RenderTarget[2].SrcBlend = D3D11_BLEND_ONE;
    if ( FAILED( d->CreateBlendState( &blend, &scene.projected ) ) ) return false;
    D3D11_BUFFER_DESC desc{};
    const auto &q = DX11Quality::Current();
    constexpr auto fp = DXGI_FORMAT_R16G16B16A16_FLOAT;
    if ( q.gtao && ( !scene.ao.Create( DXGI_FORMAT_R16_FLOAT, true ) ||
         FAILED( d->CreatePixelShader( g_GtaoPS, sizeof( g_GtaoPS ), nullptr, &scene.aoPS ) ) ) ) return false;
    if ( q.ssgi && ( !scene.gi.Create( fp, true ) || !scene.lastGi.Create( fp, true ) ||
         FAILED( d->CreatePixelShader( g_SsgiPS, sizeof( g_SsgiPS ), nullptr, &scene.giPS ) ) ) ) return false;
    if ( q.ssr && ( !scene.ssr.Create( fp ) ||
         FAILED( d->CreatePixelShader( g_SsrPS, sizeof( g_SsrPS ), nullptr, &scene.ssrPS ) ) ) ) return false;
    const unsigned flags[4] = { q.gtao && testState.gtao, q.ssgi && testState.ssgi,
                                q.ssr && testState.Reflections(), 0 };
    D3D11_SUBRESOURCE_DATA initial{ flags, 0, 0 };
    desc.ByteWidth = sizeof( flags ); desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if ( FAILED( d->CreateBuffer( &desc, &initial, &scene.effects ) ) ) return false;
    desc.ByteWidth = sizeof( SceneInputs );
    return SUCCEEDED( d->CreateBuffer( &desc, nullptr, &scene.constants ) );
}

bool RestoreSceneLayers( bool useDepth )
{
    if ( !scene.active ) return false;
    ID3D11RenderTargetView *targets[7] = { SceneTarget() };
    for ( int i = 0; i < 6; ++i ) targets[i+1] = scene.layer[i].target.Get();
    Context()->OMSetRenderTargets( 7, targets, useDepth ? renderer.depth.Get() : nullptr );
    return true;
}

bool CompositeOpaque()
{
    auto *ctx = Context();
    GpuStage( Stage::Composite );
    auto *target = SceneTarget();
    ctx->OMSetRenderTargets( 1, &target, nullptr );
    renderer.sceneCopy.current = renderer.depthCopy.current = false;
    if ( !BindSceneCopy( 0 ) || !BindDepthCopy( 1 ) ) return false;
    SceneInputs cb{};
    const auto &camera = scene.current;
    cb.view = camera.view; cb.projection = camera.projection;
    if ( !MatrixInverseGeneral( cb.projection, cb.inverseProjection ) ) return false;
    cb.dimensions[0] = float( Width() ); cb.dimensions[1] = float( Height() );
    cb.dimensions[2] = 1.f / Width(); cb.dimensions[3] = 1.f / Height();
    cb.debug = SceneDebugMode(); cb.frame = camera.frame; cb.quality = DX11Quality::Preset();
    cb.valid = BuildTemporalReprojection( camera, scene.previous, cb.temporal );
    if ( !scene.frames || ( cb.valid && !scene.reportedHistory ) )
    {
        Msg( "DX11_SCENE frame=%u size=%dx%d mode=%u history=%u projection=%.4f,%.4f,%.4f\n",
             cb.frame, Width(), Height(), cb.debug, cb.valid, cb.projection[2][2], cb.projection[2][3], cb.projection[3][2] );
        scene.reportedHistory |= cb.valid != 0;
    }
    ID3D11ShaderResourceView *views[8]{};
    for ( int i = 0; i < 6; ++i ) views[i] = scene.layer[i].view.Get();
    views[6] = scene.lastDepth.view.Get(); views[7] = scene.lastSurface.view.Get();
    ctx->PSSetShaderResources( 2, 8, views );
    ctx->UpdateSubresource( scene.constants.Get(), 0, nullptr, &cb, 0, 0 );
    ctx->PSSetConstantBuffers( 0, 1, scene.constants.GetAddressOf() );
    const auto saved = renderer.stencil;
    renderer.stencil = {};
    const bool bound = BindState( false, DepthMode::Disabled );
    renderer.stencil = saved;
    if ( !bound ) return false;
    ctx->IASetInputLayout( nullptr );
    ctx->IASetPrimitiveTopology( D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST );
    ctx->VSSetShader( scene.fullscreen.Get(), nullptr, 0 );
    const bool ao = scene.aoPS && testState.gtao;
    const bool gi = scene.giPS && testState.ssgi;
    const bool ssr = scene.ssrPS && testState.Reflections();
    if ( reportTest )
    {
        const unsigned flags[4] = { ao, gi, ssr, 0 };
        ctx->UpdateSubresource( scene.effects.Get(), 0, nullptr, flags, 0, 0 );
    }
    if ( ao || gi )
    {
        SetViewport( 0, 0, ( Width()+1 )/2, ( Height()+1 )/2, 0, 1 );
        if ( ao )
        {
            GpuStage( Stage::Gtao );
            ctx->OMSetRenderTargets( 1, scene.ao.target.GetAddressOf(), nullptr );
            ctx->PSSetShader( scene.aoPS.Get(), nullptr, 0 );
            ctx->Draw( 3, 0 );
            CountFullscreenDraw();
        }
        if ( gi )
        {
            GpuStage( Stage::Ssgi );
            ctx->OMSetRenderTargets( 1, scene.gi.target.GetAddressOf(), nullptr );
            ctx->PSSetShaderResources( 13, 1, scene.lastGi.view.GetAddressOf() );
            ctx->PSSetShader( scene.giPS.Get(), nullptr, 0 );
            ctx->Draw( 3, 0 );
            CountFullscreenDraw();
        }
        SetViewport( 0, 0, Width(), Height(), camera.minZ, camera.maxZ );
    }
    if ( ssr )
    {
        GpuStage( Stage::Ssr );
        ctx->OMSetRenderTargets( 1, scene.ssr.target.GetAddressOf(), nullptr );
        ctx->PSSetShader( scene.ssrPS.Get(), nullptr, 0 );
        ctx->Draw( 3, 0 );
        CountFullscreenDraw();
    }
    GpuStage( Stage::Composite );
    ctx->OMSetRenderTargets( 1, &target, nullptr );
    ID3D11ShaderResourceView *outputs[] = { ao ? scene.ao.view.Get() : nullptr,
        gi ? scene.gi.view.Get() : nullptr, ssr ? scene.ssr.view.Get() : nullptr };
    ctx->PSSetShaderResources( 10, 3, outputs );
    ctx->PSSetConstantBuffers( 1, 1, scene.effects.GetAddressOf() );
    ctx->PSSetShader( scene.composite.Get(), nullptr, 0 );
    ctx->Draw( 3, 0 );
    CountFullscreenDraw();
    ID3D11ShaderResourceView *empty[14]{};
    ctx->PSSetShaderResources( 0, 14, empty );
    if ( gi ) std::swap( scene.gi, scene.lastGi );
    std::swap( scene.layer[0], scene.lastSurface );
    std::swap( renderer.depthCopy, scene.lastDepth );
    renderer.sceneCopy.current = renderer.depthCopy.current = false;
    scene.previous = camera;
    ++scene.frames;
    if ( reportTest )
    {
        Msg( "DX11_TEST frame=%u gtao=%d ssgi=%d ssr=%d ibl=%d shadow=%d view=%u history=%u\n",
             cb.frame, ao, gi, ssr, SceneIbl(), SceneShadowFilter(), cb.debug, cb.valid );
        reportTest = false;
    }
#ifdef L4D2_RENDERDOC_CAPTURE
    // The RenderDoc launcher owns the DLL. Never load it from game search paths.
    static const int capture = CommandLine()->ParmValue( "-dx11capture", 0 );
    static bool requested = false;
    if ( !requested && capture > 0 && scene.frames == unsigned( capture ) &&
         CommandLine()->FindParm( "-localbaseline" ) && CommandLine()->FindParm( "-insecure" ) )
    {
        requested = true;
        auto module = GetModuleHandleW( L"renderdoc.dll" );
        auto getApi = module ? reinterpret_cast<pRENDERDOC_GetAPI>( GetProcAddress( module, "RENDERDOC_GetAPI" ) ) : nullptr;
        RENDERDOC_API_1_0_0 *api = nullptr;
        if ( getApi && getApi( eRENDERDOC_API_Version_1_0_0, reinterpret_cast<void **>( &api ) ) == 1 && api )
        {
            api->TriggerCapture();
            Msg( "DX11: requested RenderDoc capture after composite %u\n", scene.frames );
        }
        else Warning( "DX11: RenderDoc capture requested without active launcher\n" );
    }
#endif
    GpuStage( Stage::Scene );
    BindTarget( nullptr, nullptr, true );
    return true;
}
}

bool SceneIbl() { return DX11Quality::Ibl() && testState.ibl; }
bool SceneShadowFilter()
{
    static const bool enabled = DX11Quality::Preset() >= 2 && !CommandLine()->CheckParm( "-dx11legacyshadowfilter" );
    return enabled && testState.shadow;
}
unsigned SceneDebugMode() { return testState.view ? testState.view : DX11Quality::SceneDebug(); }

void ReleaseSceneBuffers()
{
    if ( scene.frames ) Msg( "DX11_SCENE composites=%u history_seen=%d gtao=%d ssgi=%d ssr=%d\n", scene.frames, scene.reportedHistory, !!scene.aoPS, !!scene.giPS, !!scene.ssrPS );
    scene = {};
}
ID3D11PixelShader *SceneShader( SceneVariant variant, bool projected )
{
    if ( !scene.active || !IsMainTarget() ) return nullptr;
    if ( projected ) Context()->OMSetBlendState( scene.projected.Get(), nullptr, ~0u );
    return scene.shaders[unsigned( variant )].Get();
}
void SceneMarker( unsigned frame, const char *name, const VMatrix &view, const VMatrix &projection )
{
    if ( !name || !Ready() ) return;
    if ( !std::strcmp( name, "DX11_TEST:apply" ) && DX11Test::Enabled() )
    {
        const auto request = DX11Test::State::Unpack( frame );
        if ( request.view > 14 ) return;
        testState = request;
        scene.previous = {};
        reportTest = true;
        return;
    }
    if ( std::strncmp( name, "DX11_ORDER:", 11 ) ) return;
    const char *stage = name + 11;
    if ( !std::strcmp( stage, "frame" ) )
    {
        scene.composed = false;
        scene.current.frame = frame;
    }
    else if ( !std::strcmp( stage, "level" ) ) ++scene.current.epoch;
    else if ( !std::strcmp( stage, "view.main" ) && !scene.composed && IsMainTarget() && !renderer.resolved )
    {
        D3D11_VIEWPORT vp{};
        UINT count = 1;
        Context()->RSGetViewports( &count, &vp );
        if ( !count || vp.TopLeftX || vp.TopLeftY || vp.Width != Width() || vp.Height != Height() ) return;
        if ( !CreateSceneBuffers() ) Error( "DX11: failed to allocate scene lighting buffers.\n" );
        auto &camera = scene.current;
        camera.view = view; camera.projection = projection;
        camera.width = Width(); camera.height = Height(); camera.minZ = vp.MinDepth; camera.maxZ = vp.MaxDepth;
        const float zero[4]{};
        for ( auto &layer : scene.layer ) Context()->ClearRenderTargetView( layer.target.Get(), zero );
        scene.active = true;
        RestoreSceneLayers( true );
    }
    else if ( scene.active && !std::strcmp( stage, "opaque_decals_done" ) )
    {
        scene.active = false;
        scene.composed = true;
        if ( !IsMainTarget() || !CompositeOpaque() ) Error( "DX11: main scene composite failed.\n" );
    }
}
