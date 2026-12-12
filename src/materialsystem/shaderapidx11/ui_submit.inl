// VGUI_White intentionally has no $basetexture. Other materials resolve
// their current frame through MaterialSystem, including procedural font pages.
DX11::Texture s_uiWhite;
extern float s_meshModulation[4];

void UIReleaseMeshResources()
{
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

void UISubmit( IMaterial *material, const DX11::Vertex *vertices, unsigned vertexCount,
               const unsigned short *indices, unsigned indexCount )
{
    if ( !DX11::Ready() || !material || material->GetMaterialVarFlag( MATERIAL_VAR_NO_DRAW ) )
        return;
    if ( UIProcessPost( material ) )
        return;
    // Full-screen effects have their own inputs and render targets. Treating
    // an unsupported pass as an untextured quad obscures the entire scene.
    const char *shader = material->GetShaderName();
    const bool sky = !V_stricmp( shader, "Sky_HDR_DX9" ) || !V_stricmp( shader, "Sky" );
    const bool dual = !V_stricmp( shader, "UnlitTwoTexture" ) || !V_stricmp( shader, "UnlitTwoTexture_DX9" );
    const bool particle = !V_stricmp( shader, "Spritecard" ) || !V_stricmp( shader, "Sprite" );
    const bool decal = !V_stricmp( shader, "DecalModulate_dx9" ) || !V_stricmp( shader, "DecalModulate" );
    const bool shadow = !V_stricmp( shader, "Shadow" );
    const bool water = !V_stricmp( shader, "Water_DX90" ) || !V_stricmp( shader, "Water" );
    const bool refract = !V_stricmp( shader, "Refract_DX90" ) || !V_stricmp( shader, "Refract" );
    if ( !sky && !dual && !particle && !decal && !shadow && !water && !refract &&
         V_stricmp( shader, "UnlitGeneric" ) && V_stricmp( shader, "UnlitGeneric_DX9" ) )
    {
        static CUtlVector<CUtlString> skipped;
        FOR_EACH_VEC( skipped, i )
            if ( skipped[i] == shader )
                return;
        if ( skipped.Count() < 64 )
        {
            skipped.AddToTail( shader );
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
    else if ( dual )
    {
        draw.effect = Effect::DualTexture;
        draw.secondary = UITextureParameter( material, UIParameter( material, "$texture2" ), "$frame2" );
        if ( !draw.secondary )
            return;
        UITransformUV( material, "$texture2transform", draw.secondaryUV );
    }
    else if ( particle )
    {
        // The engine expands billboard corners, rotation and sheet UVs before
        // submitting the sorted batch. Preserve the ordering of the original mesh.
        draw.translucent = true;
        draw.effect = UIFloat( material, "$mod2x", 0 ) ? Effect::Modulate : Effect::Particle;
        const float scale = UIFloat( material, "$overbrightfactor", 1 );
        for ( int i = 0; i < 3; ++i )
            draw.tint[i] *= scale;
        const auto &projection = s_uiTransform.current[MATERIAL_PROJECTION];
        if ( draw.effect == Effect::Particle && draw.depth == DX11::DepthMode::ReadOnly &&
             projection[2][3] == -1.f && UIFloat( material, "$depthblend", 0 ) &&
             DX11::BindDepthCopy( 3 ) )
        {
            draw.projectionZ[0] = projection[2][2];
            draw.projectionZ[1] = projection[3][2];
            draw.featherDistance = UIFloat( material, "$depthblendscale", 50 );
        }
    }
    else if ( decal || shadow )
    {
        if ( texture == &s_uiWhite )
            return;
        draw.effect = shadow ? Effect::Shadow : Effect::Modulate;
    }
    else if ( water || refract )
    {
        if ( !DX11::BindSceneCopy( 2 ) )
            return;
        draw.effect = water ? Effect::Water : Effect::Refract;
        // BC5 has no sRGB view. Its two signed normal components are packed
        // in linear UNORM channels, unlike the current RGBA uploads.
        auto *normal = UIParameter( material, "$normalmap" )->GetTextureValue();
        draw.linearNormal = normal->GetImageFormat() == IMAGE_FORMAT_ATI2N;
        draw.translucent = true;
        draw.refractAmount = UIFloat( material, "$refractamount", 0 );
        if ( auto *tint = UIParameter( material, "$refracttint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
            tint->GetVecValue( draw.tint, 3 );
        if ( water )
        {
            draw.secondary = UITextureParameter( material, UIParameter( material, "$reflecttexture" ), "$frame" );
            draw.reflectAmount = UIFloat( material, "$reflectamount", 0.8f );
            if ( auto *tint = UIParameter( material, "$reflecttint" ); tint && tint->GetType() == MATERIAL_VAR_TYPE_VECTOR )
                tint->GetVecValue( draw.reflectTint, 3 );
        }
    }
    draw.alphaTest = material->GetMaterialVarFlag( MATERIAL_VAR_ALPHATEST );
    if ( draw.alphaTest )
    {
        IMaterialVar *ref = UIParameter( material, "$alphatestreference" );
        if ( ref && ref->GetFloatValue() > 0.f )
            draw.alphaRef = ref->GetFloatValue();
    }
    if ( !DX11::DrawUnlit( *texture, draw, vertices, vertexCount, indices, indexCount ) )
        Error( "DX11: failed to draw UI material %s.\n", material->GetName() );
    if ( draw.effect != Effect::Plain )
    {
        static bool seen[static_cast<unsigned>( Effect::Count )]{};
        auto &reported = seen[static_cast<unsigned>( draw.effect )];
        if ( !reported )
        {
            Msg( "DX11: first %s batch %s, %u indices, depth fade=%g\n",
                 shader, material->GetName(), indexCount, draw.featherDistance );
            reported = true;
        }
    }
}
