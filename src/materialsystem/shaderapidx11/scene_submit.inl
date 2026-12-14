bool SceneIntegerHDR();
int s_boneWeights = 0;
FlashlightState_t s_flashlight;
VMatrix s_flashlightProjection;
ITexture *s_flashlightDepth = nullptr;
float s_flashlightScale = 2.f;

const DX11::Texture *SceneTexture( ITexture *texture, int frame = 0 )
{
    auto *internal = static_cast<ITextureInternal *>( texture );
    if ( !internal || IsTextureInternalEnvCubemap( internal ) || internal->GetNumAnimationFrames() <= 0 )
        return nullptr;
    if ( frame < 0 || frame >= internal->GetNumAnimationFrames() )
        frame = 0;
    return UITexture( internal->GetTextureHandle( frame ) );
}

const UITextureRecord *SceneProjectorDepth()
{
    if ( s_projectorDepthPass || !s_flashlight.m_bEnableShadows || !s_flashlightDepth )
        return nullptr;
    auto *internal = static_cast<ITextureInternal *>( s_flashlightDepth );
    auto *record = UIRecord( internal->GetTextureHandle( 0 ) );
    return record && record->texture.Depth() ? record : nullptr;
}

bool SceneProjector( DX11::Projector &projector )
{
    if ( s_projectorDepthPass || !g_pShaderUtil || !g_pShaderUtil->InFlashlightMode() )
        return true;
    const auto &state = s_flashlight;
    projector.cookie = SceneTexture( state.m_pSpotlightTexture, state.m_nSpotlightTextureFrame );
    if ( !projector.cookie || state.m_FarZ <= 0 )
        return false;
    auto &p = projector.data;
    memcpy( p.worldToTexture, s_flashlightProjection.Base(), sizeof( p.worldToTexture ) );
    memcpy( p.originRange, state.m_vecLightOrigin.Base(), 3 * sizeof( float ) );
    p.originRange[3] = state.m_FarZAtten > 0 ? state.m_FarZAtten : state.m_FarZ;
    p.attenuation[0] = state.m_fConstantAtten;
    p.attenuation[1] = state.m_fLinearAtten;
    p.attenuation[2] = state.m_fQuadraticAtten;
    for ( int i = 0; i < 3; ++i )
        p.colorEnabled[i] = s_flashlightScale * state.m_Color[i];
    p.colorEnabled[3] = 1;
    if ( const auto *record = SceneProjectorDepth() )
    {
        record->texture.BindDepth( DX11::Context(), 14 );
        p.shadow[0] = float( record->width );
        p.shadow[1] = MAX( state.m_flShadowFilterSize, 0.f ) * 0.5f;
        p.shadow[2] = state.m_flShadowDepthBias;
        p.shadow[3] = clamp( state.m_flShadowAtten, 0.f, 1.f );
        const bool smoothFilter = DX11::SceneShadowFilter();
        p.attenuation[3] = smoothFilter ? 1.f : 0.f;
        static bool firstShadow = true;
        if ( firstShadow )
        {
            Msg( "DX11: sampled flashlight shadow depth %dx%d, filter %.1f area=%d\n",
                 record->width, record->height, state.m_flShadowFilterSize,
                 smoothFilter && p.shadow[1] > 0.f && p.shadow[1] <= 1.5f );
            firstShadow = false;
        }
    }
    static bool first = true;
    if ( first )
    {
        Msg( "DX11: first projected light, range %.1f\n", p.originRange[3] );
        first = false;
    }
    return true;
}

void SceneInfected( IMaterial *material, DX11::ModelDraw &draw )
{
    // The infected shader repurposes instance modulation as palette indices,
    // sheet index and burn amount. Never apply these as ordinary RGB multipliers.
    draw.tint[0] = draw.tint[1] = draw.tint[2] = 1;
    auto *gradient = UIParameter( material, "$gradienttexture" );
    ITexture *palette = gradient && gradient->IsTexture() ? gradient->GetTextureValue() : nullptr;
    draw.gradient = SceneTexture( palette );
    if ( !draw.gradient )
        return;
    auto param = [material]( const char *name, float fallback ) {
        auto *var = UIParameter( material, name );
        return var ? var->GetFloatValue() : fallback;
    };
    const bool prop = param( "$staticprop", 0 ) != 0;
    const float height = float( MAX( palette->GetActualHeight(), 1 ) );
    const unsigned packed = static_cast<unsigned>( clamp( s_meshModulation[2], 0.f, 262143.f ) );
    const int sheet = prop ? clamp( int( param( "$sheetindex", 0 ) ), 0, 3 ) : int( packed >> 16 );
    draw.sheetGradient[0] = ( sheet / 2 ) * 0.5f;
    draw.sheetGradient[1] = ( sheet % 2 ) * 0.5f;
    draw.sheetGradient[2] = ( ( prop ? param( "$skintintgradient", 0 ) : s_meshModulation[0] ) + 0.5f ) / height;
    draw.sheetGradient[3] = ( ( prop ? param( "$colortintgradient", 0 ) : s_meshModulation[1] ) + 0.5f ) / height;
    if ( auto *blood = UIParameter( material, "$bloodcolor" ) )
        blood->GetVecValue( draw.bloodColor, 3 );
    draw.bloodColor[3] = 1;
    if ( auto *range = UIParameter( material, "$bloodmaskrange" ) )
        range->GetVecValue( draw.maskDetail, 2 );
    if ( auto *detail = UIParameter( material, "$detail" ); detail && detail->IsTexture() )
        draw.detail = SceneTexture( detail->GetTextureValue() );
    draw.maskDetail[2] = param( "$detailscale", 4 );
    draw.maskDetail[3] = draw.detail ? 1.f : 0.f;
    if ( param( "$burning", 0 ) )
    {
        draw.burn = UITextureParameter( material, UIParameter( material, "$burndetailtexture" ), "$frame" );
        if ( draw.burn )
            draw.surface.options[2] = 2.f * ( prop ? param( "$burnstrength", 0 ) : ( packed & 65535 ) / 65535.f );
    }
    static bool first = true;
    if ( first )
    {
        Msg( "DX11: first Infected palette %s, %d rows, skinned=%d\n",
             palette->GetName(), palette->GetActualHeight(), draw.skinned );
        first = false;
    }
}

template <typename Draw>
void SceneMaterial( IMaterial *material, Draw &draw )
{
    material->GetColorModulation( draw.tint, draw.tint + 1, draw.tint + 2 );
    draw.tint[3] = material->GetAlphaModulation();
    for ( int i = 0; i < 4; ++i )
        draw.tint[i] *= s_meshModulation[i];
    if ( auto *color2 = UIParameter( material, "$color2" ); color2 && color2->GetType() == MATERIAL_VAR_TYPE_VECTOR )
    {
        const float *factor = color2->GetVecValue();
        for ( int i = 0; i < 3; ++i )
            draw.tint[i] *= factor[i];
    }
    draw.translucent = material->GetMaterialVarFlag( MATERIAL_VAR_TRANSLUCENT ) || draw.tint[3] < 1;
    draw.alphaTest = material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST );
    if ( auto *ref = UIParameter( material, "$alphatestreference" ); ref && ref->GetFloatValue() > 0 )
        draw.alphaRef = ref->GetFloatValue();
}

// Source resets its scalar to one immediately before DoEnginePostProcessing.
// Sample it during main-view geometry, where DX9 applies it to lighting.
// Offscreen water views temporarily set a separate quarter-scale value.
float s_pendingExposure = 1.f;
ITexture *SceneFaceProbe( IMaterial *material, const DX11::WorldVertex *vertices,
                          const unsigned short *indices, unsigned first, unsigned end, const Vector &eye )
{
    auto vertex = [&]( unsigned i ) { const auto *p = vertices[indices[i]].position; return Vector( p[0], p[1], p[2] ); };
    const Vector anchor = vertex( first );
    Vector center = anchor + vertex( first + 1 ), normal( 0, 0, 0 );
    for ( unsigned i = first + 2; i < end; i += 3 )
    {
        center += vertex( i );
        normal += CrossProduct( vertex( i - 1 ) - anchor, vertex( i ) - anchor );
    }
    center /= float( 2 + ( end - first ) / 3 );
    if ( VectorNormalize( normal ) < 1e-5f ) return nullptr;
    center += normal * ( DotProduct( eye - center, normal ) < 0.f ? -1.f : 1.f );
    bool miss;
    auto *sample = s_worldProbes.Find( center.Base(), miss );
    static const char *trace = CommandLine()->ParmValue( "-dx11tracetexture", "" );
    if ( *trace && V_stristr( material->GetName(), trace ) && s_worldProbes.FirstReport( center.Base() ) )
    {
        Msg( "DX11_PROBE material=%s position=%.1f,%.1f,%.1f source=%s cached=%d\n",
             material->GetName(), center.x, center.y, center.z, sample ? sample->GetName() : "none", !miss );
    }
    return sample;
}

void UISubmitWorld( IMaterial *material, bool staticWorld, const DX11::WorldVertex *vertices, unsigned count,
                    const unsigned short *indices, unsigned indexCount )
{
    const auto *base = UIBaseTexture( material );
    if ( !base || !g_pShaderUtil )
        return;
    if ( s_pendingExposure > 0 && DX11::IsMainTarget() )
    {
        DX11::SetExposure( s_pendingExposure );
        s_pendingExposure = 0;
    }
    s_lightmap = INVALID_SHADERAPI_TEXTURE_HANDLE;
    g_pShaderUtil->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_LIGHTMAP );
    const auto *lightmap = UITexture( s_lightmap );
    if ( !lightmap )
        return;
    float mvp[16];
    UIGetTransform( mvp, nullptr );
    static bool first = true;
    if ( first )
    {
        Msg( "DX11: first LightmappedGeneric batch %s, %u indices, lightmap %d\n",
             material->GetName(), indexCount, s_lightmap );
        first = false;
    }
    DX11::WorldDraw draw{ mvp };
    if ( !SceneProjector( draw.projector ) )
        return;
    draw.model = s_uiTransform.current[MATERIAL_MODEL].Base();
    draw.staticReceiver = staticWorld && s_uiTransform.current[MATERIAL_MODEL].IsIdentity();
    // CMatLightmaps uses three different encodings. The SRV decodes LDR
    // sRGB, while float and UNORM16 pages are already linear.
    const auto *record = UIRecord( s_lightmap );
    if ( record->dynamicLight.Levels() && DX11::IsMainTarget() && !draw.projector.Active() )
        draw.dynamicLight = &record->dynamicLight;
    if ( record->format == IMAGE_FORMAT_RGBA16161616 )
        draw.lightmapScale = 16;
    else if ( record->format == IMAGE_FORMAT_RGBA16161616F )
        draw.lightmapScale = 1;
    static bool reportedFormat[NUM_IMAGE_FORMATS]{};
    if ( unsigned( record->format ) < NUM_IMAGE_FORMATS && !reportedFormat[record->format] )
    {
        Msg( "DX11: lightmap format=%d size=%dx%d scale=%f\n", record->format, record->width, record->height, draw.lightmapScale );
        reportedFormat[record->format] = true;
    }
    SceneMaterial( material, draw );
    if ( auto *transform = UIParameter( material, "$basetexturetransform" );
         transform && transform->GetType() == MATERIAL_VAR_TYPE_MATRIX )
        memcpy( draw.baseTransform, transform->GetMatrixValue().Base(), sizeof( draw.baseTransform ) );
    const bool enhancedWorld = DX11Quality::Pbr();
    auto layer = [material, enhancedWorld]( const char *name, const char *frame, bool *bc5 = nullptr ) -> const DX11::Texture * {
        auto *param = UIParameter( material, name );
        const auto *texture = UITextureParameter( material, param, frame );
        if ( !texture || texture->IsCube() || ( enhancedWorld && param->GetTextureValue()->IsError() ) )
            return nullptr;
        if ( bc5 )
            *bc5 = param->GetTextureValue()->GetImageFormat() == IMAGE_FORMAT_ATI2N;
        return texture;
    };
    draw.second = layer( "$basetexture2", "$frame2" );
    // A missing second texture must not turn displacement blend weights into opacity.
    draw.vertexAlpha = !draw.second && !( enhancedWorld && UIParameter( material, "$basetexture2" ) ) &&
                       material->GetMaterialVarFlag( MATERIAL_VAR_VERTEXALPHA );
    if ( enhancedWorld )
        draw.baseAlphaMask = material->GetMaterialVarFlag( MATERIAL_VAR_BASEALPHAENVMAPMASK );
    auto usableProbe = []( ITexture *source, const DX11::Texture *cube ) {
        if ( !source || IsTextureInternalEnvCubemap( static_cast<ITextureInternal *>( source ) ) || !cube )
            return false;
        return DX11::IsWorldProbe( cube->IsCube(), cube->Levels(),
                                   !V_stricmp( source->GetName(), "engine/defaultcubemap" ), source->IsError() );
    };
    auto readTransform = [material]( const char *name, float (&rows)[2][4] ) {
        if ( auto *transform = UIParameter( material, name ); transform && transform->GetType() == MATERIAL_VAR_TYPE_MATRIX )
            memcpy( rows, transform->GetMatrixValue().Base(), sizeof( rows ) );
    };
    if ( draw.second )
    {
        draw.blend = layer( "$blendmodulatetexture", "$frame" );
        if ( enhancedWorld )
        {
            draw.maskedBlend = UIFloat( material, "$maskedblending", 0 ) != 0;
            draw.noEnvFirst = UIFloat( material, "$basetexturenoenvmap", 0 ) != 0;
            draw.noEnvSecond = UIFloat( material, "$basetexture2noenvmap", 0 ) != 0;
            if ( draw.blend ) readTransform( "$blendmasktransform", draw.blendTransform );
        }
    }
    draw.bump = layer( "$bumpmap", "$bumpframe", &draw.linearBump );
    if ( draw.bump )
    {
        if ( draw.second )
            draw.bump2 = layer( "$bumpmap2", "$bumpframe2", &draw.linearBump2 );
        readTransform( "$bumptransform", draw.bumpTransform );
        draw.flatLightmap = enhancedWorld && UIFloat( material, "$nodiffusebumplighting", 0 ) != 0;
        draw.ssBump = UIFloat( material, "$ssbump", 0 ) != 0;
        const float fix = UIFloat( material, "$ssbumpmathfix", 0 );
        draw.ssBumpScale = fix > 0 ? 0.57735027f * fix : 1.f;
    }
    const bool singleLayer = !draw.second && !V_stricmp( material->GetShaderName(), "LightmappedGeneric" );
    bool detailReady = true;
    const bool transitionDetail = enhancedWorld && draw.second && !UIFloat( material, "$seamless_scale", 0 ) &&
                                  ( !V_stricmp( material->GetShaderName(), "WorldVertexTransition" ) ||
                                    !V_stricmp( material->GetShaderName(), "WorldVertexTransition_DX9" ) );
    if ( auto *detail = singleLayer || transitionDetail ? UIParameter( material, "$detail" ) : nullptr )
    {
        auto *source = detail->IsTexture() ? detail->GetTextureValue() : nullptr;
        draw.detailScale = UIFloat( material, "$detailscale", 4.f );
        const float factor = UIFloat( material, "$detailblendfactor", 1.f );
        auto *mode = UIParameter( material, "$detailblendmode" );
        detailReady = source && !source->IsError() && DX11::IsWorldDetail(
            mode ? mode->GetIntValue() : 0, UIFloat( material, "$detail_alpha_mask_base_texture", 0 ) != 0,
            ( source->GetFlags() & TEXTUREFLAGS_SSBUMP ) != 0, draw.detailScale, factor );
        if ( detailReady && factor > 0.f )
        {
            const auto *texture = UITextureParameter( material, detail, "$detailframe" );
            detailReady = texture && texture->PrepareLinear();
            if ( detailReady )
            {
                draw.detail = texture;
                if ( auto *tint = UIParameter( material, "$detailtint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                    tint->GetVecValue( draw.detailTintBlend, 3 );
                draw.detailTintBlend[3] = factor;
                static const char *trace = CommandLine()->ParmValue( "-dx11tracetexture", "" );
                static bool reported = false;
                if ( !reported && *trace && !V_stricmp( material->GetName(), trace ) )
                {
                    Msg( "DX11_DETAIL material=%s texture=%s mode=0 scale=%.3f factor=%.3f linear=1\n",
                         material->GetName(), source->GetName(), draw.detailScale, factor );
                    reported = true;
                }
            }
        }
    }
    if ( DX11Quality::Pbr() && !s_projectorDepthPass && !draw.translucent && !draw.alphaTest &&
         singleLayer && detailReady && !draw.vertexAlpha &&
         ( !UIFloat( material, "$ssbump", 0 ) || ( draw.ssBump && !draw.linearBump ) ) )
        ScenePbrMaterial( material, draw.pbr );
    if ( auto *env = UIParameter( material, "$envmap" ); !draw.projector.Active() && env && env->IsTexture() )
    {
        auto *texture = static_cast<ITextureInternal *>( env->GetTextureValue() );
        const auto *cube = IsTextureInternalEnvCubemap( texture ) ? UITexture( s_localEnvCube )
                                                                : UITextureParameter( material, env, "$envmapframe" );
        if ( cube && cube->IsCube() )
        {
            draw.environment = cube;
            if ( auto *tint = UIParameter( material, "$envmaptint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                tint->GetVecValue( draw.envTint, 3 );
            // DX9 SetToneMappingScaleLinear.z expands integer-HDR reflection
            // probes. LDR replacement cubes retain their normal sRGB range.
            const auto *local = UIRecord( s_localEnvCube );
            const auto format = IsTextureInternalEnvCubemap( texture ) ? local->format : texture->GetImageFormat();
            if ( record->format == IMAGE_FORMAT_RGBA16161616 &&
                 ( format == IMAGE_FORMAT_RGBA16161616 || format == IMAGE_FORMAT_RGBA16161616F ) )
            {
                draw.scaledProbe = true;
                for ( auto &channel : draw.envTint )
                    channel *= 16.f;
            }
            draw.fresnel = UIFloat( material, "$fresnelreflection", 1.f );
            draw.mask = layer( "$envmapmask", "$envmapmaskframe" );
            draw.normalAlphaMask = material->GetMaterialVarFlag( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK );
            draw.baseAlphaMask = material->GetMaterialVarFlag( MATERIAL_VAR_BASEALPHAENVMAPMASK );
            if ( enhancedWorld && draw.mask ) readTransform( "$envmapmasktransform", draw.maskTransform );
            // A mutable env_cubemap can refer to a preceding model or the fallback
            // black cube. Only a resolved, authored mip chain is replaceable.
            if ( DX11::SceneIbl() && !s_projectorDepthPass && !draw.alphaTest && !draw.translucent &&
                 !draw.vertexAlpha && !material->UsesEnvCubemap() && !IsTextureInternalEnvCubemap( texture ) &&
                 usableProbe( texture, cube ) && DX11::IsMainTarget() &&
                 ( !draw.normalAlphaMask || ( draw.bump && !draw.linearBump && !draw.linearBump2 &&
                   ( !draw.second || !UIParameter( material, "$bumpmap2" ) || draw.bump2 ) ) ) )
            {
                auto *mask = UIParameter( material, "$envmapmask" );
                draw.legacyProbe = !mask || ( draw.mask && !mask->GetTextureValue()->IsError() );
            }
        }
    }
    if ( draw.pbr.base && !draw.projector.Active() && DX11::SceneIbl() )
    {
        if ( draw.ssBump )
            if ( auto *tint = UIParameter( material, "$envmaptint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                tint->GetVecValue( draw.reflectionTint, 3 );
        // Explicit overrides win. Never borrow the mutable local cube of a previous prop.
        auto *probe = UIParameter( material, "$pbrprobe" );
        // GetTextureValue resolves env_cubemap to the mutable render-context
        // texture. Only an actual named cube may override the BSP face lookup.
        if ( !probe && !material->UsesEnvCubemap() ) probe = UIParameter( material, "$envmap" );
        if ( !probe && draw.staticReceiver && DX11::IsMainTarget() && s_worldProbes.Active() &&
             indexCount && indexCount % 3 == 0 )
        {
            Vector eye;
            SceneCamera( eye.Base() );
            unsigned first = 0;
            ITexture *current = nullptr;
            auto submit = [&]( unsigned end ) {
                const auto *cube = SceneTexture( current );
                draw.pbr.environment = usableProbe( current, cube ) ? cube : nullptr;
                draw.pbr.envScale = 1.f;
                if ( draw.pbr.environment )
                {
                    const auto format = current->GetImageFormat();
                    if ( format == IMAGE_FORMAT_RGBA16161616 ||
                         ( format == IMAGE_FORMAT_RGBA16161616F && SceneIntegerHDR() ) )
                        draw.pbr.envScale = 16.f;
                }
                if ( !DX11::DrawLightmapped( *base, *lightmap, draw, vertices, count, indices + first, end - first ) )
                    Error( "DX11: failed to submit BSP material %s.\n", material->GetName() );
                first = end;
            };
            for ( unsigned i = 0; i < indexCount; )
            {
                const unsigned end = DX11::FanEnd( indices, i, indexCount );
                auto *sample = SceneFaceProbe( material, vertices, indices, i, end, eye );
                if ( i && sample != current ) submit( i );
                current = sample;
                i = end;
            }
            submit( indexCount );
            return;
        }
        const auto *cube = UITextureParameter( material, probe, "$envmapframe" );
        if ( cube && usableProbe( probe->GetTextureValue(), cube ) )
        {
            draw.pbr.environment = cube;
            const auto format = probe->GetTextureValue()->GetImageFormat();
            if ( format == IMAGE_FORMAT_RGBA16161616 ||
                 ( format == IMAGE_FORMAT_RGBA16161616F && SceneIntegerHDR() ) )
                draw.pbr.envScale = 16.f;
        }
    }
    static bool reportedLayer[3]{};
    const DX11::Texture *layers[] = { draw.second, draw.bump, draw.environment };
    const char *names[] = { "transition", "bump", "cubemap" };
    for ( int i = 0; i < 3; ++i )
        if ( layers[i] && !reportedLayer[i] )
        {
            Msg( "DX11: first world %s %s\n", names[i], material->GetName() );
            reportedLayer[i] = true;
        }
    if ( !DX11::DrawLightmapped( *base, *lightmap, draw, vertices, count, indices, indexCount ) )
        Error( "DX11: failed to submit BSP material %s.\n", material->GetName() );
}

// Instance palettes are local to a studio batch. Successive strips can
// supply only changed slots. Do not overwrite LoadBoneMatrix's palette.
struct StudioBatch
{
    const MeshInstanceData_t *instance;
    unsigned instances;
    float palette[DX11::ModelBoneLimit][12];
};
const StudioBatch *s_studioBatch = nullptr;

// Cutouts are authored in the bind pose. Keep each instance's atlas and
// projection independent even when multiple actors use the same material.
void SceneWounds( IMaterial *material, DX11::ModelDraw &draw, const InfectedWoundRenderData_t &data )
{
    auto *var = UIParameter( material, "$woundcutouttexture" );
    auto *texture = var && var->IsTexture() ? var->GetTextureValue() : nullptr;
    const auto *map = SceneTexture( texture );
    if ( !map || texture->IsError() )
        return;
    const float aspect = float( texture->GetActualWidth() ) / MAX( texture->GetActualHeight(), 1 );
    const float scale = UIFloat( material, "$cutoutdecalmappingscale", 1 );
    for ( int i = 0; i < 2; ++i )
    {
        auto &out = draw.surface.wounds[i];
        const auto &radii = data.m_ellipsoidScale[i];
        if ( radii.x <= 0 || radii.y <= 0 || radii.z <= 0 || scale <= 0 )
            return;
        Vector front = data.m_ellipsoidLookAt[i], up = data.m_ellipsoidUp[i], side;
        front.NormalizeInPlace();
        up.NormalizeInPlace();
        CrossProduct( front, up, side );
        if ( side.LengthSqr() < 1e-8f )
            return;
        CrossProduct( side, front, up );
        for ( int c = 0; c < 3; ++c )
        {
            out.center[c] = data.m_ellipsoidCenter[i][c];
            out.side[c] = side[c] / radii.x;
            out.up[c] = -up[c] / radii.y;
            out.forward[c] = front[c] / radii.z;
        }
        out.center[3] = i == 1 && data.m_bEllipsoid2IsCleanCull ? 1.f : 0.f;
        const auto &uv = data.m_ellipsoidUvScaleBias[i];
        memcpy( out.uvScaleBias, uv.Base(), sizeof( out.uvScaleBias ) );
        const float width = fabsf( uv.x ) * aspect, height = fabsf( uv.y );
        const float divisor = MAX( MIN( width, height ), 1e-6f ) * scale;
        out.atlas[0] = width / divisor;
        out.atlas[1] = height / divisor;
        out.atlas[2] = data.m_ellipsoidUvBiasPreClamp[i].x;
        out.atlas[3] = data.m_ellipsoidUvBiasPreClamp[i].y;
    }
    draw.wound = map;
    draw.surface.options[3] = clamp( UIFloat( material, "$cutouttexturebias", 0.9f ), 0.0001f, 1.f );
    static bool reported = false;
    if ( !reported )
    {
        Msg( "DX11: first instance wound cutout %s\n", material->GetName() );
        reported = true;
    }
}

void SceneModelSurface( IMaterial *material, DX11::ModelDraw &draw )
{
    const bool infected = !V_stricmp( material->GetShaderName(), "Infected" );
    if ( s_studioBatch && s_studioBatch->instance->m_pWoundRenderData &&
         ( infected || UIFloat( material, "$enablewoundcutout", 0 ) ) )
        SceneWounds( material, draw, *s_studioBatch->instance->m_pWoundRenderData );
    if ( s_projectorDepthPass )
    {
        draw.translucent = false;
        draw.surface.options[0] = -1.f; // Preserve both alpha and per-instance wound coverage.
        static bool reported = false;
        if ( !reported )
        {
            Msg( "DX11: first model shadow caster %s, skinned=%d\n", material->GetName(), draw.skinned );
            reported = true;
        }
        return;
    }
    if ( infected )
        SceneInfected( material, draw );
    if ( infected && !draw.gradient )
        return;

    auto &surface = draw.surface;
    auto *normal = UIParameter( material, "$bumpmap" );
    draw.normal = UITextureParameter( material, normal, "$bumpframe" );
    if ( draw.normal )
        surface.options[0] = normal->GetTextureValue()->GetImageFormat() == IMAGE_FORMAT_ATI2N ? 2.f : 1.f;
    if ( !infected )
    {
        // Low shader settings can leave $phong in the VMT without loading
        // its normal-alpha mask. Never replace a missing mask with solid white.
        static ConVarRef phongEnabled( "mat_phong", true );
        if ( ( phongEnabled.IsValid() && !phongEnabled.GetBool() ) ||
             !UIFloat( material, "$phong", 0 ) ||
             ( !draw.normal && !UIFloat( material, "$basemapalphaphongmask", 0 ) ) )
            return;
    }
    auto vector = [material]( const char *name, float *result ) {
        auto *param = UIParameter( material, name );
        if ( param && param->GetType() == MATERIAL_VAR_TYPE_VECTOR )
            param->GetVecValue( result, 3 );
    };
    vector( "$phongtint", surface.phong );
    vector( "$phongfresnelranges", surface.fresnel );
    surface.phong[3] = UIFloat( material, "$phongboost", 1 );
    surface.options[1] = UIFloat( material, "$basemapalphaphongmask", 0 );
    surface.exponents[0] = UIFloat( material, infected ? "$defaultphongexponent" : "$phongexponent", infected ? 5.f : 0.f );
    if ( !infected )
    {
        // DX9 samples white when no exponent texture is bound. Zero is a
        // request for this lookup, not a very broad specular highlight.
        auto *map = UITextureParameter( material, UIParameter( material, "$phongexponenttexture" ), "$frame" );
        surface.exponents[1] = map ? 1.f : 0.f;
        surface.exponents[2] = map ? UIFloat( material, "$phongalbedotint", 0 ) : 0.f;
        draw.exponentMap = map;
    }
    if ( infected )
    {
        surface.exponents[1] = UIFloat( material, "$skinphongexponent", 5 );
        surface.exponents[2] = UIFloat( material, "$detailphongexponent", 5 );
        surface.exponents[3] = UIFloat( material, "$bloodphongexponent", 5 );
        surface.fresnel[3] = UIFloat( material, "$bloodspecboost", 1 );
    }
}

void SceneDrawInstances( int count, const MeshInstanceData_t *instances )
{
    if ( !instances || count <= 0 || !s_meshMaterial || MaterialLayout( s_meshMaterial ) != MeshLayout::Model )
        return;
    StudioBatch batch{};
    const auto *previous = s_studioBatch;
    s_studioBatch = &batch;
    for ( int i = 0; i < count; ++i )
    {
        const auto &item = instances[i];
        batch.instance = &item;
        batch.instances = 1;
        // Only adjacent, opaque rigid strips with identical draw state can share a draw.
        if ( !s_boneWeights && item.m_pPoseToWorld && !item.m_pStencilState && !item.m_pWoundRenderData &&
             item.m_DiffuseModulation.w == 1 && !s_meshMaterial->IsTranslucent() )
        {
            while ( batch.instances < DX11::ModelBoneLimit && batch.instances < unsigned( count - i ) )
            {
                const auto &next = instances[i + batch.instances];
                if ( !next.m_pPoseToWorld || next.m_pStencilState || next.m_pWoundRenderData ||
                     next.m_nIndexOffset != item.m_nIndexOffset || next.m_nIndexCount != item.m_nIndexCount ||
                     next.m_pVertexBuffer != item.m_pVertexBuffer || next.m_pIndexBuffer != item.m_pIndexBuffer ||
                     next.m_nVertexOffsetInBytes != item.m_nVertexOffsetInBytes || next.m_nPrimType != item.m_nPrimType ||
                     next.m_pColorBuffer != item.m_pColorBuffer || next.m_nColorVertexOffsetInBytes != item.m_nColorVertexOffsetInBytes ||
                     next.m_pLightingState != item.m_pLightingState || next.m_pEnvCubemap != item.m_pEnvCubemap ||
                     next.m_DiffuseModulation != item.m_DiffuseModulation ) break;
                ++batch.instances;
            }
            if ( batch.instances > 1 )
                for ( unsigned j = 0; j < batch.instances; ++j )
                    memcpy( batch.palette[j], instances[i+j].m_pPoseToWorld[0].Base(), sizeof( batch.palette[j] ) );
        }
        if ( s_boneWeights > 0 && item.m_pPoseToWorld )
        {
            if ( unsigned( item.m_nBoneCount ) > DX11::ModelBoneLimit )
                continue;
            const int changes = item.m_pBoneRemap ? item.m_nBoneCount : MAX( 1, item.m_nBoneCount );
            for ( int j = 0; j < changes; ++j )
            {
                const unsigned dst = item.m_pBoneRemap ? item.m_pBoneRemap[j].m_nActualBoneIndex : j;
                const unsigned src = item.m_pBoneRemap ? item.m_pBoneRemap[j].m_nSrcBoneIndex : j;
                if ( dst < DX11::ModelBoneLimit && src < DX11::ModelBoneLimit )
                    memcpy( batch.palette[dst], item.m_pPoseToWorld[src].Base(), sizeof( batch.palette[dst] ) );
            }
        }
        CUIMesh::SubmitInstance( item );
        i += batch.instances - 1;
    }
    s_studioBatch = previous;
}

// StudioRender updates these vectors per eye, even when both use one material.
// Read them at submission time. Never cache the prior actor's gaze or maps.
void SceneEye( IMaterial *material, unsigned mode, DX11::ModelDraw &draw )
{
    auto map = [material]( const char *name, const char *frame = "$frame", bool cube = false ) {
        auto *var = UIParameter( material, name );
        auto *texture = var && var->IsTexture() ? var->GetTextureValue() : nullptr;
        const auto *view = texture && !IsTextureInternalEnvCubemap( static_cast<ITextureInternal *>( texture ) ) &&
            !texture->IsError() ? UITextureParameter( material, var, frame ) : nullptr;
        return view && view->IsCube() == cube ? view : nullptr;
    };
    auto vector = [material]( const char *name, float *dst, int n ) {
        auto *var = UIParameter( material, name );
        if ( !var || var->GetType() != MATERIAL_VAR_TYPE_VECTOR || var->VectorSize() < n ) return false;
        var->GetVecValue( dst, n );
        return true;
    };
    auto &eye = draw.eye;
    draw.iris = map( "$iris", "$irisframe" );
    if ( !draw.iris || !vector( "$irisu", eye.u, 4 ) || !vector( "$irisv", eye.v, 4 ) ) return;
    eye.mode = mode;
    if ( mode == 1 )
    {
        if ( vector( "$glintu", eye.glintU, 4 ) && vector( "$glintv", eye.glintV, 4 ) )
            draw.glint = map( "$glint" );
        return;
    }
    if ( !vector( "$eyeorigin", eye.origin, 3 ) )
    {
        eye.mode = 0;
        return;
    }
    if ( UIFloat( material, "$raytracesphere", 0 ) )
    {
        eye.radius = UIFloat( material, "$eyeballradius", .5f );
        eye.clipSphere = UIFloat( material, "$spheretexkillcombo", 0 ) != 0;
    }
    eye.dilation = UIFloat( material, "$dilation", eye.dilation );
    eye.parallax = UIFloat( material, "$parallaxstrength", eye.parallax );
    eye.bump = UIFloat( material, "$corneabumpstrength", eye.bump );
    eye.gloss = UIFloat( material, "$glossiness", eye.gloss );
    vector( "$ambientocclcolor", eye.occlusion, 3 );
    draw.cornea = map( "$corneatexture" );
    draw.socket = map( "$ambientoccltexture" );
    draw.reflection = map( "$envmap", "$envmapframe", true );
}

void UISubmitModel( IMaterial *material, const DX11::ModelVertex *vertices, unsigned count,
                    const unsigned short *indices, unsigned indexCount )
{
    const unsigned eyeMode = StudioEyeMode( material->GetShaderName() );
    const auto *base = eyeMode == 2 && !s_projectorDepthPass ?
        UITextureParameter( material, UIParameter( material, "$iris" ), "$irisframe" ) : UIBaseTexture( material );
    if ( !base && eyeMode ) base = UIBaseTexture( material );
    if ( !base )
        return;
    const auto &m = s_uiTransform.current;
    const VMatrix vp = m[MATERIAL_VIEW] * m[MATERIAL_PROJECTION];
    DX11::ModelDraw draw{ m[MATERIAL_MODEL].Base(), vp.Base(), s_boneWeights > 0 };
    // The older static-prop route attaches the VHV stream with SetColorMesh
    // and DrawModulated, while the batched route passes it per instance.
    if ( const auto *colors = s_studioBatch ? s_studioBatch->instance : s_boundModelColors )
    {
        unsigned available;
        if ( CUIMesh::InstanceColors( *colors, available, draw.colorStride ) && available >= count )
        {
            draw.colors = CUIMesh::InstanceColorStream( *colors );
            draw.colorOffset = colors->m_nColorVertexOffsetInBytes;
        }
    }
    VMatrix instanceModel;
    if ( s_studioBatch )
    {
        const auto &item = *s_studioBatch->instance;
        draw.instances = s_studioBatch->instances;
        if ( draw.instances > 1 ) draw.instanceBones = s_studioBatch->palette;
        if ( !item.m_pPoseToWorld )
        {
            // Source's instance path uses identity for pretransformed
            // geometry. It must never inherit the preceding actor's pose.
            instanceModel.Identity();
            draw.skinned = false;
            draw.model = instanceModel.Base();
        }
        else
        {
            if ( draw.skinned )
                draw.instanceBones = s_studioBatch->palette;
            else
            {
                instanceModel = VMatrix( item.m_pPoseToWorld[0] ).Transpose();
                draw.model = instanceModel.Base();
            }
        }
        if ( const auto *lighting = item.m_pLightingState )
        {
            draw.ambient = lighting->m_vecAmbientCube;
            draw.lights = lighting->m_pLocalLightDesc;
            draw.lightCount = lighting->m_nLocalLightCount;
        }
        static bool seenInstance[2][2]{};
        bool &seen = seenInstance[draw.skinned][draw.colors != nullptr];
        if ( !seen )
        {
            Msg( "DX11: studio instance %s, skinned=%d VHV stride=%u lights=%d\n", material->GetName(),
                 draw.skinned, draw.colors ? draw.colorStride : 0, draw.lightCount );
            seen = true;
        }
    }
    SceneMaterial( material, draw );
    static bool seen[2]{};
    if ( !seen[draw.skinned] )
    {
        Msg( "DX11: first model batch %s, %u indices, skinned=%d\n",
             material->GetName(), indexCount, draw.skinned );
        seen[draw.skinned] = true;
    }
    if ( !SceneProjector( draw.projector ) )
        return;
    draw.glow = !V_stricmp( material->GetName(), "dev/glow_color" );
    draw.ignoreDepth = draw.glow && material->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ );
    if ( eyeMode && !s_projectorDepthPass ) SceneEye( material, eyeMode, draw );
    else if ( !draw.glow ) SceneModelSurface( material, draw );
    const auto *instance = s_studioBatch ? s_studioBatch->instance : s_boundModelColors;
    auto instanceProbe = [instance]() -> const DX11::Texture * {
        auto *local = instance ? const_cast<ITexture *>( instance->m_pEnvCubemap ) : nullptr;
        const auto *cube = SceneTexture( local );
        if ( !cube || !DX11::IsWorldProbe( cube->IsCube(), cube->Levels(),
               !V_stricmp( local->GetName(), "engine/defaultcubemap" ), local->IsError() ) ) return nullptr;
        return cube;
    };
    if ( DX11Quality::Pbr() && !s_projectorDepthPass && !V_stricmp( material->GetShaderName(), "VertexLitGeneric" ) &&
         draw.AllowsPbr( instance && instance->m_pWoundRenderData,
                         draw.skinned && material->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM ) ) )
    {
        ScenePbrMaterial( material, draw.pbr );
        if ( draw.skinned && draw.pbr.base && UIParameter( material, "$lightwarptexture" ) ) draw.pbr = {};
        if ( draw.pbr.base )
        {
            if ( DX11::SceneIbl() && !draw.projector.Active() )
            {
                // The queued static-prop path supplies a probe per instance.
                // The global binding can still be the default black cube here.
                // Neither a rigid nor a skinned draw may inherit the previous prop's probe.
                if ( const auto *cube = instanceProbe() )
                {
                    draw.pbr.environment = cube;
                    const auto format = const_cast<ITexture *>( instance->m_pEnvCubemap )->GetImageFormat();
                    // Integer HDR also quantizes FP16 file probes through the
                    // UNORM path. Match world reflections without touching LDR.
                    if ( format == IMAGE_FORMAT_RGBA16161616 ||
                         ( format == IMAGE_FORMAT_RGBA16161616F && SceneIntegerHDR() ) )
                        draw.pbr.envScale = 16.f;
                }
            }
        }
    }
    // Native Phong gets its own bounded indirect term. Require an actual
    // per-instance light-cache sample, never the previously bound global cube.
    if ( DX11::SceneIbl() && !s_projectorDepthPass && instance && instance->m_pEnvCubemap &&
         !V_stricmp( material->GetShaderName(), "VertexLitGeneric" ) &&
         draw.AllowsPhongProbe( instance->m_pWoundRenderData != nullptr,
                                material->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM ) ) &&
         !UIParameter( material, "$lightwarptexture" ) )
    {
        auto *local = const_cast<ITexture *>( instance->m_pEnvCubemap );
        if ( const auto *cube = instanceProbe() )
        {
            const auto format = local->GetImageFormat();
            draw.phongProbe = cube;
            draw.surface.probeLastMip = float( cube->Levels() - 1 );
            draw.surface.probeScale = format == IMAGE_FORMAT_RGBA16161616 ||
                ( format == IMAGE_FORMAT_RGBA16161616F && SceneIntegerHDR() ) ? 16.f : 1.f;
        }
    }
    draw.halfLambert = material->GetMaterialVarFlag( MATERIAL_VAR_HALFLAMBERT );
    if ( !DX11::DrawModel( *base, draw, vertices, count, indices, indexCount ) )
        Error( "DX11: failed to submit model material %s.\n", material->GetName() );
}
