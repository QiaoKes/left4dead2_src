// VGUI_White intentionally has no $basetexture. Other materials resolve
// their current frame through MaterialSystem, including procedural font pages.
DX11::Texture s_uiWhite;
// BSP and water both use the current material system lightmap page.
ShaderAPITextureHandle_t s_lightmap = INVALID_SHADERAPI_TEXTURE_HANDLE;
ShaderAPITextureHandle_t s_localEnvCube = INVALID_SHADERAPI_TEXTURE_HANDLE;
bool s_projectorDepthPass = false;
extern float s_meshModulation[4];

struct SkippedShader
{
    CUtlString name;
    unsigned long long count;
};
CUtlVector<SkippedShader> s_skipped;
bool s_sceneBlurPending = false;

void UIReleaseMeshResources()
{
    if ( CommandLine()->FindParm( "-dx11stats" ) )
        FOR_EACH_VEC( s_skipped, i )
            Msg( "DX11: skipped %llu draws for %s\n", s_skipped[i].count, s_skipped[i].name.Get() );
    s_skipped.Purge();
    s_sceneBlurPending = false;
    s_uiWhite.Reset();
}

IMaterialVar *UIParameter( IMaterial *material, const char *name )
{
    bool found = false;
    IMaterialVar *var = material->FindVar( name, &found, false );
    return found && var->IsDefined() ? var : nullptr;
}

const DX11::Texture *UITextureParameter( IMaterial *material, IMaterialVar *base, const char *frameName )
{
    if ( !base || !base->IsTexture() )
        return nullptr;
    auto *texture = static_cast<ITextureInternal *>( base->GetTextureValue() );
    if ( !texture || IsTextureInternalEnvCubemap( texture ) )
        return nullptr;
    const int frames = texture->GetNumAnimationFrames();
    if ( frames <= 0 )
        return nullptr;
    IMaterialVar *frame = frames > 1 ? UIParameter( material, frameName ) : nullptr;
    const int index = frame ? frame->GetIntValue() : 0;
    return UITexture( texture->GetTextureHandle( index >= 0 && index < frames ? index : 0 ) );
}

float UIFloat( IMaterial *material, const char *name, float fallback )
{
    auto *param = UIParameter( material, name );
    return param ? param->GetFloatValue() : fallback;
}

void UITransformUV( IMaterial *material, const char *name, DX11::UVTransform &uv )
{
    auto *param = UIParameter( material, name );
    if ( param && param->GetType() == MATERIAL_VAR_TYPE_MATRIX )
        memcpy( uv.rows, param->GetMatrixValue().Base(), sizeof( uv.rows ) );
}

const DX11::Texture *UIBaseTexture( IMaterial *material )
{
    if ( !s_projectorDepthPass || material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST ) )
        if ( auto *base = UIParameter( material, "$basetexture" ) )
            return UITextureParameter( material, base, "$frame" );

    if ( !s_uiWhite.Levels() )
    {
        constexpr unsigned char white[] = { 255, 255, 255, 255 };
        if ( !s_uiWhite.CreateAtlas( DX11::Device(), 1, 1, IMAGE_FORMAT_RGBA8888, true ) ||
             !s_uiWhite.UpdateRegion( DX11::Context(), 0, 0, 1, 1, white, sizeof( white ) ) )
        {
            s_uiWhite.Reset();
            return nullptr;
        }
    }
    return &s_uiWhite;
}

bool UIDepthSnapshot( DX11::UnlitDraw &draw )
{
    const auto &p = s_uiTransform.current[MATERIAL_PROJECTION];
    const float span = s_viewport.m_flMaxZ - s_viewport.m_flMinZ;
    if ( !DX11::IsMainTarget() || p[2][3] == 0 || p[3][3] != 0 || p[3][2] == 0 ||
         span <= 0 || !DX11::BindDepthCopy( 3 ) )
        return false;
    // Invert the same perspective divide and viewport mapping as the rasterizer.
    draw.projectionZ[0] = -s_viewport.m_flMinZ - span * p[2][2] / p[2][3];
    draw.projectionZ[1] = span * p[3][2] / p[2][3];
    return true;
}

// Trace only successful main-view draws. Store names, never borrowed material pointers.
void UITraceParticle( IMaterial *material, const DX11::UnlitDraw &draw )
{
    static CUtlVector<CUtlString> reported;
    if ( !DX11::IsMainTarget() || reported.Count() >= 96 ) return;
    const char *name = material->GetName();
    for ( int i = 0; i < reported.Count(); ++i )
        if ( !V_stricmp( reported[i].Get(), name ) ) return;
    reported.AddToTail( CUtlString( name ) );
    Msg( "DX11_PARTICLE material=%s shader=%s readonly=%d depthblend=%g scale=%g snapshot=%d fade=%g inverse=%d dual=%d frames=%d\n",
         name, material->GetShaderName(), draw.depth == DX11::DepthMode::ReadOnly,
         UIFloat( material, "$depthblend", 0 ), UIFloat( material, "$depthblendscale", 50 ),
         draw.projectionZ[1] != 0, draw.featherDistance, draw.inverseFade,
         ( draw.particleFlags & 1 ) != 0, draw.blendFrames );
}

void UISubmit( IMaterial *material, const DX11::Vertex *vertices, unsigned vertexCount,
               const unsigned short *indices, unsigned indexCount )
{
    if ( !DX11::Ready() || !material || material->GetMaterialVarFlag( MATERIAL_VAR_NO_DRAW ) )
        return;
    if ( s_projectorDepthPass && !V_stricmp( material->GetShaderName(), "DepthWrite" ) )
    {
        float mvp[16];
        UIGetTransform( mvp, nullptr );
        DX11::UnlitDraw depth{ mvp };
        depth.depth = DX11::DepthMode::ReadWrite;
        depth.alphaTest = material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST );
        const float ref = UIFloat( material, "$alphatestreference", 0 );
        if ( ref > 0 ) depth.alphaRef = ref;
        if ( const auto *texture = UIBaseTexture( material ) )
        {
            if ( !DX11::DrawUnlit( *texture, depth, vertices, vertexCount, indices, indexCount ) )
                Error( "DX11: failed to submit shadow depth batch.\n" );
            static bool reported = false;
            if ( !reported )
            {
                Msg( "DX11: first world shadow caster %s, %u indices\n", material->GetName(), indexCount );
                reported = true;
            }
        }
        return;
    }
    if ( UIProcessPost( material ) )
        return;
    // Full-screen effects have their own inputs and render targets. Treating
    // an unsupported pass as an untextured quad obscures the entire scene.
    const char *shader = material->GetShaderName();
    if ( !V_stricmp( shader, "Occlusion_DX9" ) || !V_stricmp( shader, "Occlusion" ) )
    {
        float transform[16];
        DX11::ClipRect bounds{};
        DX11::UnlitDraw proxy{ transform };
        if ( UIGetTransform( transform, &bounds ) )
        {
            if ( bounds.left >= bounds.right || bounds.top >= bounds.bottom )
                return;
            proxy.clip = &bounds;
        }
        if ( !DX11::BeginProxyPixels() )
            return;
        // PixelVisibility draws the same mesh with two viewport depth ranges.
        // Preserve the current view and stencil test without changing its mask.
        proxy.depth = material->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ ) ?
            DX11::DepthMode::Disabled : DX11::DepthMode::ReadOnly;
        const auto saved = s_stencil;
        if ( saved.m_bEnable )
        {
            auto readOnly = saved;
            readOnly.m_nWriteMask = 0;
            ApplyStencil( readOnly );
        }
        const bool ok = DX11::DrawOcclusionProxy( proxy, vertices, vertexCount, indices, indexCount );
        if ( saved.m_bEnable ) ApplyStencil( saved );
        if ( !ok ) Error( "DX11: failed to draw occlusion proxy %s.\n", material->GetName() );
        static bool reported = false;
        if ( !reported )
        {
            Msg( "DX11: first occlusion proxy %s, %u indices, main=%d, depthRange=%g..%g\n",
                 material->GetName(), indexCount, DX11::IsMainTarget(), s_viewport.m_flMinZ, s_viewport.m_flMaxZ );
            reported = true;
        }
        return;
    }
    // Source's regular SmallFB0 blur is computed by ResolvePost. Only the
    // dedicated level-transition path consumes a separate RGB blur (DoBlurFade).
    const bool pairedBlur = s_sceneBlurPending && !V_stricmp( shader, "BlurFilterX" ) &&
                            !V_stricmp( material->GetName(), "dev/blurfilterx_nohdr" );
    s_sceneBlurPending = !DX11::IsMainTarget() && !V_stricmp( shader, "Downsample_nohdr" ) &&
                         !V_stricmp( material->GetName(), "dev/downsample_non_hdr" );
    if ( s_sceneBlurPending || ( pairedBlur && !DX11::IsMainTarget() ) )
    {
        static bool reported[2]{};
        const bool horizontal = !V_stricmp( shader, "BlurFilterX" );
        if ( !reported[horizontal] )
        {
            Msg( "DX11: %s delegated to post resolve for scene blur.\n", material->GetName() );
            reported[horizontal] = true;
        }
        return;
    }
    const bool blocker = !V_stricmp( shader, "Black" ) && !V_stricmp( material->GetName(), "dev/black_cheap" );
    const bool sky = !V_stricmp( shader, "Sky_HDR_DX9" ) || !V_stricmp( shader, "Sky" );
    const bool dual = !V_stricmp( shader, "UnlitTwoTexture" ) || !V_stricmp( shader, "UnlitTwoTexture_DX9" );
    // CEngineSprite creates a separate procedural material per RenderMode_t.
    // Glow visibility is evaluated by C_Sprite. TransAdd still tests scene depth.
    const int spriteMode = !V_stricmp( shader, "Sprite_DX9" ) ?
                           int( UIFloat( material, "$spriterendermode", -1 ) ) : -1;
    const bool glow = spriteMode == kRenderGlow || spriteMode == kRenderWorldGlow;
    const bool spriteAdd = glow || spriteMode == kRenderTransAdd;
    const bool particle = spriteAdd || !V_stricmp( shader, "Spritecard" ) || !V_stricmp( shader, "Sprite" );
    const bool decal = !V_stricmp( shader, "DecalModulate_dx9" ) || !V_stricmp( shader, "DecalModulate" );
    const bool shadow = !V_stricmp( shader, "Shadow" );
    const bool water = !V_stricmp( shader, "Water_DX9_HDR" ) ||
                       !V_stricmp( shader, "Water_DX90" ) || !V_stricmp( shader, "Water" );
    const bool refract = !V_stricmp( shader, "Refract_DX90" ) || !V_stricmp( shader, "Refract" );
    const bool rope = !V_stricmp( shader, "SplineRope" );
    if ( !sky && !dual && !particle && !decal && !shadow && !water && !refract && !rope && !blocker &&
         V_stricmp( shader, "UnlitGeneric" ) && V_stricmp( shader, "UnlitGeneric_DX9" ) )
    {
        FOR_EACH_VEC( s_skipped, i )
            if ( s_skipped[i].name == shader )
            {
                ++s_skipped[i].count;
                return;
            }
        if ( s_skipped.Count() < 64 )
        {
            s_skipped.AddToTail( { CUtlString( shader ), 1 } );
            Warning( "DX11: skipping unsupported shader %s (%s).\n", shader, material->GetName() );
        }
        return;
    }
    float mvp[16];
    DX11::ClipRect clip{};
    DX11::UnlitDraw draw{ mvp };
    if ( sky || ( ( particle || decal || shadow || water || refract ) &&
                  !material->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ ) ) )
        draw.depth = DX11::DepthMode::ReadOnly;
    if ( UIGetTransform( mvp, &clip ) )
    {
        if ( clip.left >= clip.right || clip.top >= clip.bottom )
            return;
        draw.clip = &clip;
    }

    using Effect = DX11::UnlitEffect;
    const DX11::Texture *texture = nullptr;
    float skyScale = 1.f;
    if ( sky )
    {
        texture = UITextureParameter( material, UIParameter( material, "$hdrcompressedtexture" ), "$frame" );
        draw.effect = texture ? Effect::SkyRGBS : Effect::Sky;
        if ( texture )
            skyScale = 8.f;
        else
        {
            auto *hdr = UIParameter( material, "$hdrbasetexture" );
            texture = UITextureParameter( material, hdr, "$frame" );
            if ( texture )
            {
                // Sky_HDR_DX9 runs in the backend's integer HDR mode.
                const ImageFormat format = hdr->GetTextureValue()->GetImageFormat();
                if ( format == IMAGE_FORMAT_RGBA16161616 || format == IMAGE_FORMAT_RGBA16161616F )
                    skyScale = 16.f;
            }
            else
                texture = UITextureParameter( material, UIParameter( material, "$basetexture" ), "$frame" );
        }
    }
    else
        texture = water || refract ?
            UITextureParameter( material, UIParameter( material, "$normalmap" ), "$bumpframe" ) :
            UIBaseTexture( material );
    if ( !texture || !texture->Levels() )
        return;

    material->GetColorModulation( draw.tint, draw.tint + 1, draw.tint + 2 );
    draw.tint[3] = material->GetAlphaModulation();
    for ( int i = 0; i < 4; ++i )
        draw.tint[i] *= s_meshModulation[i];
    draw.translucent = material->GetMaterialVarFlag( MATERIAL_VAR_TRANSLUCENT ) ||
                       material->GetMaterialVarFlag( MATERIAL_VAR_VERTEXALPHA ) || draw.tint[3] < 1.f;
    draw.additive = material->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE );
    UITransformUV( material, water || refract ? "$bumptransform" : "$basetexturetransform", draw.baseUV );
    if ( sky )
    {
        draw.translucent = draw.additive = false;
        for ( int i = 0; i < 3; ++i )
            draw.tint[i] *= skyScale;
    }
    else if ( blocker )
    {
        BindEnvironment( material );
        draw.depth = DX11::DepthMode::ReadWrite;
        draw.translucent = draw.additive = false;
        draw.effect = Effect::FogBlocker;
    }
    else if ( dual )
    {
        draw.effect = Effect::DualTexture;
        draw.secondary = UITextureParameter( material, UIParameter( material, "$texture2" ), "$frame2" );
        if ( !draw.secondary )
            return;
        UITransformUV( material, "$texture2transform", draw.secondaryUV );
    }
    else if ( rope )
    {
        if ( UIFloat( material, "$shadowdepth", 0 ) )
            return;
        BindEnvironment( material );
        draw.depth = DX11::DepthMode::ReadWrite;
        draw.effect = Effect::Rope;
        draw.secondary = UITextureParameter( material, UIParameter( material, "$bumpmap" ), "$bumpframe" );
    }
    else if ( particle )
    {
        // The engine expands billboard corners, rotation and sheet UVs before
        // submitting the sorted batch. Preserve the ordering of the original mesh.
        draw.translucent = !UIFloat( material, "$opaque", 0 );
        if ( !draw.translucent && draw.depth == DX11::DepthMode::ReadOnly )
            draw.depth = DX11::DepthMode::ReadWrite;
        draw.effect = UIFloat( material, "$mod2x", 0 ) ? Effect::Modulate : Effect::Particle;
        const bool card = !V_stricmp( shader, "Spritecard" );
        const bool spline = card && UIFloat( material, "$splinetype", 0 ) != 0;
        if ( card && draw.effect == Effect::Particle )
        {
            draw.addBaseTexture2 = UIFloat( material, "$addbasetexture2", 0 );
            draw.addSelf = UIFloat( material, "$addself", 0 );
            draw.addOverBlend = UIFloat( material, "$addoverblend", 0 ) != 0;
            draw.blendFrames = !spline && UIFloat( material, "$blendframes", 1 ) != 0;
            if ( !spline )
            {
                if ( UIFloat( material, "$dualsequence", 0 ) )
                {
                    const int mode = int( UIFloat( material, "$sequence_blend_mode", 0 ) );
                    draw.particleFlags = 1u | ( unsigned( mode >= 0 && mode <= 2 ? mode : 0 ) << 3 );
                    if ( UIFloat( material, "$maxlumframeblend2", 0 ) ) draw.particleFlags |= 4u;
                }
                if ( UIFloat( material, "$maxlumframeblend1", 0 ) ) draw.particleFlags |= 2u;
            }
            draw.particleFog = UIFloat( material, "$vertexfogamount", 0 );
            if ( draw.particleFog != 0 ) BindEnvironment( material );
            draw.secondary = UITextureParameter( material, UIParameter( material, "$ramptexture" ), "$frame" );
        }
        const float scale = UIFloat( material, "$overbrightfactor", 1 );
        for ( int i = 0; i < 3; ++i )
            draw.tint[i] *= scale;
        static ConVarRef feather( "mat_depthfeather_enable", true );
        static const bool depthEnabled = !CommandLine()->FindParm( "-nodepthtexture" );
        if ( draw.effect == Effect::Particle && !spline && draw.depth == DX11::DepthMode::ReadOnly &&
             depthEnabled && ( !feather.IsValid() || feather.GetBool() ) &&
             UIFloat( material, "$depthblend", 0 ) && UIDepthSnapshot( draw ) )
        {
            draw.filterEdges = DX11Quality::FilteredEffects();
            draw.featherDistance = UIFloat( material, "$depthblendscale", 50 );
            draw.inverseFade = UIFloat( material, "$inversedepthblend", 0 ) != 0;
        }
    }
    else if ( decal || shadow )
    {
        if ( texture == &s_uiWhite )
            return;
        draw.effect = shadow ? Effect::Shadow : Effect::Decal;
        if ( decal )
        {
            BindEnvironment( material );
            draw.decalModel = s_uiTransform.current[MATERIAL_MODEL].Base();
        }
    }
    else if ( water || refract )
    {
        if ( !DX11::IsMainTarget() || !DX11::BindSceneCopy( 2 ) )
            return;
        draw.effect = water ? Effect::Water : Effect::Refract;
        UIDepthSnapshot( draw );
        // BC5 has no sRGB view. Its two signed normal components are packed
        // in linear UNORM channels, unlike the current RGBA uploads.
        auto *normal = UIParameter( material, "$normalmap" )->GetTextureValue();
        draw.linearNormal = normal->GetImageFormat() == IMAGE_FORMAT_ATI2N;
        draw.filterEdges = DX11Quality::FilteredEffects();
        draw.bindLinearNormal = draw.filterEdges && texture->PrepareLinear();
        draw.translucent = true;
        draw.refractAmount = UIFloat( material, "$refractamount", 0 );
        if ( auto *tint = UIParameter( material, "$refracttint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
            tint->GetVecValue( draw.tint, 3 );
        if ( water )
        {
            BindEnvironment( material );
            // Water uses UV.zw directly for its lightmap. Reuse the otherwise
            // unused second UV transform for its horizontal view basis.
            const auto &view = s_uiTransform.current[MATERIAL_VIEW];
            Vector right( view[0][0], view[1][0], 0 );
            if ( VectorNormalize( right ) > 0 )
            {
                draw.secondaryUV.rows[0][0] = right.x;
                draw.secondaryUV.rows[0][1] = right.y;
                draw.secondaryUV.rows[1][0] = -right.y;
                draw.secondaryUV.rows[1][1] = right.x;
            }
            if ( !UIFloat( material, "$forcecheap", 0 ) )
                draw.secondary = UITextureParameter( material, UIParameter( material, "$reflecttexture" ), "$frame" );
            draw.reflectAmount = UIFloat( material, "$reflectamount", 0.8f );
            draw.reflectBlend = UIFloat( material, "$reflectblendfactor", 1.f );
            draw.noFresnel = UIFloat( material, "$nofresnel", 0 ) != 0;
            if ( auto *tint = UIParameter( material, "$reflecttint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                tint->GetVecValue( draw.reflectTint, 3 );
            if ( !draw.secondary )
            {
                auto *env = UIParameter( material, "$envmap" );
                const bool local = env && env->IsTexture() &&
                    IsTextureInternalEnvCubemap( static_cast<ITextureInternal *>( env->GetTextureValue() ) );
                const auto *cube = local ? UITexture( s_localEnvCube ) : UITextureParameter( material, env, "$envmapframe" );
                if ( cube && cube->IsCube() )
                {
                    draw.secondary = cube;
                    const auto format = local ? UIRecord( s_localEnvCube )->format : env->GetTextureValue()->GetImageFormat();
                    if ( format == IMAGE_FORMAT_RGBA16161616 || format == IMAGE_FORMAT_RGBA16161616F )
                        for ( float &channel : draw.reflectTint ) channel *= 16.f;
                }
            }
            if ( const auto *flow = UITextureParameter( material, UIParameter( material, "$flowmap" ), "$frame" ) )
            {
                const float worldScale = UIFloat( material, "$flow_worlduvscale", 1 );
                const float normalScale = UIFloat( material, "$flow_normaluvscale", 1 );
                const float interval = UIFloat( material, "$flow_timeintervalinseconds", 0 );
                if ( worldScale != 0 && normalScale != 0 && interval > 0 )
                {
                    draw.linearFlow = draw.filterEdges && flow->PrepareLinear();
                    if ( draw.linearFlow ) flow->BindLinear( DX11::Context(), 6 );
                    else flow->Bind( DX11::Context(), 6 );
                    draw.flow[0] = 1.f / worldScale;
                    draw.flow[1] = 1.f / normalScale;
                    draw.flow[2] = UIFloat( material, "$flow_bumpstrength", 1 );
                    draw.flow[3] = float( Sys_FloatTime() * UIFloat( material, "$flow_timescale", 1 ) );
                    draw.flowScroll[0] = interval;
                    draw.flowScroll[1] = UIFloat( material, "$flow_uvscrolldistance", 0 );
                    if ( const auto *noise = UITextureParameter( material, UIParameter( material, "$flow_noise_texture" ), "$frame" ) )
                    {
                        draw.linearNoise = draw.filterEdges && noise->PrepareLinear();
                        if ( draw.linearNoise ) noise->BindLinear( DX11::Context(), 7 );
                        else noise->Bind( DX11::Context(), 7 );
                        draw.flowScroll[2] = UIFloat( material, "$flow_noise_scale", 0 );
                        draw.flowScroll[3] = 1;
                    }
                }
            }
            if ( g_pShaderUtil && UIFloat( material, "$lightmapwaterfog", 0 ) )
            {
                s_lightmap = INVALID_SHADERAPI_TEXTURE_HANDLE;
                g_pShaderUtil->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_LIGHTMAP );
                if ( const auto *page = UITexture( s_lightmap ) )
                {
                    page->Bind( DX11::Context(), 5 );
                    const auto format = UIRecord( s_lightmap )->format;
                    draw.waterLightScale = format == IMAGE_FORMAT_RGBA16161616 ? 16.f :
                                           format == IMAGE_FORMAT_RGBA16161616F ? 1.f : 4.59479342f;
                }
            }
            draw.waterFogStart = UIFloat( material, "$fogstart", 0 );
            const float range = UIFloat( material, "$fogend", 0 ) - draw.waterFogStart;
            if ( auto *fog = UIParameter( material, "$fogcolor" ); range > 0 && fog && fog->GetType() == MATERIAL_VAR_TYPE_VECTOR )
            {
                fog->GetVecValue( draw.waterFog, 3 );
                for ( int i = 0; i < 3; ++i )
                {
                    const float c = MAX( 0.f, draw.waterFog[i] );
                    draw.waterFog[i] = c <= 0.04045f ? c / 12.92f : powf( ( c + 0.055f ) / 1.055f, 2.4f );
                }
                draw.waterFog[3] = 1.f / range;
            }
        }
    }
    // World detail sprites share UnlitGeneric with orthographic HUD draws.
    // Test them against the scene without occluding later transparent draws.
    const auto &projection = s_uiTransform.current[MATERIAL_PROJECTION];
    if ( draw.effect == Effect::Plain && draw.translucent && !draw.additive &&
         projection[2][3] != 0 && projection[3][3] == 0 &&
         !material->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ ) )
        draw.depth = DX11::DepthMode::ReadOnly;
    draw.alphaTest = material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST );
    if ( draw.alphaTest )
    {
        IMaterialVar *ref = UIParameter( material, "$alphatestreference" );
        if ( ref && ref->GetFloatValue() > 0.f )
            draw.alphaRef = ref->GetFloatValue();
    }
    DX11::Vertex quad[4];
    if ( spriteAdd )
    {
        draw.additive = true;
        if ( glow ) draw.depth = DX11::DepthMode::Disabled;
        draw.particleFog = 1.f;
        BindEnvironment( material );
        auto *scale = UIParameter( material, "$hdrcolorscale" );
        if ( scale )
        {
            float rgb[3];
            if ( scale->GetType() == MATERIAL_VAR_TYPE_VECTOR ) scale->GetVecValue( rgb, 3 );
            else rgb[0] = rgb[1] = rgb[2] = scale->GetFloatValue();
            for ( int i = 0; i < 3; ++i ) draw.tint[i] *= rgb[i];
        }
        // C_Sprite emits one quad. Do not alter the source mesh in place.
        if ( !glow && vertexCount == 4 && UIFloat( material, "$ignorevertexcolors", 1 ) )
        {
            memcpy( quad, vertices, sizeof( quad ) );
            for ( auto &v : quad ) v.color = 0xffffffffu;
            vertices = quad;
        }
    }
    if ( !DX11::DrawUnlit( *texture, draw, vertices, vertexCount, indices, indexCount ) )
        Error( "DX11: failed to draw UI material %s.\n", material->GetName() );
    static const bool traceParticles = CommandLine()->FindParm( "-dx11traceparticles" ) != 0;
    if ( traceParticles && particle ) UITraceParticle( material, draw );
    if ( spriteAdd )
    {
        static bool reported[2]{};
        if ( !reported[glow] && CommandLine()->FindParm( "-dx11stats" ) )
        {
            Msg( "DX11: first additive sprite %s, vertices=%u\n", material->GetName(), vertexCount );
            reported[glow] = true;
        }
    }
    if ( DX11::orderTrace.active )
    {
        if ( water ) DX11::OrderEvent( "draw.water", 1 );
        else if ( refract ) DX11::OrderEvent( "draw.refract", 2 );
        else if ( particle ) DX11::OrderEvent( "draw.particle", 4 );
        else if ( draw.effect == Effect::Plain && s_uiTransform.current[MATERIAL_PROJECTION][3][3] == 1.f )
            DX11::OrderEvent( "draw.ortho", 8 );
    }
    if ( draw.effect != Effect::Plain )
    {
        static bool seenFade = false;
        if ( draw.featherDistance > 0 && !seenFade )
        {
            Msg( "DX11: first particle depth fade %s, distance=%g\n", material->GetName(), draw.featherDistance );
            seenFade = true;
        }
        static bool seen[static_cast<unsigned>( Effect::Count )]{};
        auto &reported = seen[static_cast<unsigned>( draw.effect )];
        if ( !reported )
        {
            Msg( "DX11: first %s batch %s, %u indices, depth fade=%g\n",
                 shader, material->GetName(), indexCount, draw.featherDistance );
            if ( water )
                Msg( "DX11: water reflection=%s, depth=%d, lightmapScale=%g, flow=%d\n", !draw.secondary ? "none" :
                     draw.secondary->IsCube() ? "cubemap" : "target", draw.projectionZ[1] != 0, draw.waterLightScale, draw.flowScroll[0] > 0 );
            reported = true;
        }
    }
}
