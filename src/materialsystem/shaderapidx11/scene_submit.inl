// Source binds the lightmap for the current BSP batch through IShaderUtil.
ShaderAPITextureHandle_t s_lightmap = INVALID_SHADERAPI_TEXTURE_HANDLE;
int s_boneWeights = 0;
FlashlightState_t s_flashlight;
VMatrix s_flashlightProjection;
ITexture *s_flashlightDepth = nullptr;

const DX11::Texture *SceneTexture( ITexture *texture, int frame = 0 )
{
    auto *internal = static_cast<ITextureInternal *>( texture );
    if ( !internal || IsTextureInternalEnvCubemap( internal ) || internal->GetNumAnimationFrames() <= 0 )
        return nullptr;
    if ( frame < 0 || frame >= internal->GetNumAnimationFrames() )
        frame = 0;
    return UITexture( internal->GetTextureHandle( frame ) );
}

bool SceneProjector( DX11::Projector &projector )
{
    if ( !g_pShaderUtil || !g_pShaderUtil->InFlashlightMode() )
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
        p.colorEnabled[i] = 2.0f * state.m_Color[i]; // DX9's PC LDR flashlight factor.
    p.colorEnabled[3] = 1;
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

void UISubmitWorld( IMaterial *material, const DX11::WorldVertex *vertices, unsigned count,
                    const unsigned short *indices, unsigned indexCount )
{
    const auto *base = UIBaseTexture( material );
    if ( !base || !g_pShaderUtil )
        return;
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
    // CMatLightmaps uses three different encodings. The SRV decodes LDR
    // sRGB, while float and UNORM16 pages are already linear.
    const auto *record = UIRecord( s_lightmap );
    if ( record->format == IMAGE_FORMAT_RGBA16161616 )
        draw.lightmapScale = 16;
    else if ( record->format == IMAGE_FORMAT_RGBA16161616F )
        draw.lightmapScale = 1;
    static int lastFormat = -1;
    if ( lastFormat != record->format )
    {
        Msg( "DX11: lightmap format=%d size=%dx%d scale=%f\n", record->format, record->width, record->height, draw.lightmapScale );
        lastFormat = record->format;
    }
    SceneMaterial( material, draw );
    if ( auto *transform = UIParameter( material, "$basetexturetransform" );
         transform && transform->GetType() == MATERIAL_VAR_TYPE_MATRIX )
        memcpy( draw.baseTransform, transform->GetMatrixValue().Base(), sizeof( draw.baseTransform ) );
    if ( !DX11::DrawLightmapped( *base, *lightmap, draw, vertices, count, indices, indexCount ) )
        Error( "DX11: failed to submit BSP material %s.\n", material->GetName() );
}

// Instance palettes are local to a studio batch. Successive strips can
// supply only changed slots. Do not overwrite LoadBoneMatrix's palette.
struct StudioBatch
{
    const MeshInstanceData_t *instance;
    float palette[DX11::ModelBoneLimit][12];
};
const StudioBatch *s_studioBatch = nullptr;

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
    }
    s_studioBatch = previous;
}

void UISubmitModel( IMaterial *material, const DX11::ModelVertex *vertices, unsigned count,
                    const unsigned short *indices, unsigned indexCount )
{
    const auto *base = UIBaseTexture( material );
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
        if ( item.m_pPoseToWorld )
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
    if ( !V_stricmp( material->GetShaderName(), "Infected" ) )
        SceneInfected( material, draw );
    draw.halfLambert = material->GetMaterialVarFlag( MATERIAL_VAR_HALFLAMBERT );
    if ( !DX11::DrawModel( *base, draw, vertices, count, indices, indexCount ) )
        Error( "DX11: failed to submit model material %s.\n", material->GetName() );
}
