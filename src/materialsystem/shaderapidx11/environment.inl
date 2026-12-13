struct EnvironmentState
{
    MaterialFogMode_t mode = MATERIAL_FOG_NONE;
    float start = 0, end = 0, z = 0, density = 1, waterStart = 0, waterEnd = 0;
    unsigned char color[3]{};
};
EnvironmentState s_fog;
ShaderStencilState_t s_stencil;

void ApplyStencil( const ShaderStencilState_t &state )
{
    s_stencil = state;
    DX11::SetStencil( { state.m_bEnable, (unsigned char)state.m_FailOp, (unsigned char)state.m_ZFailOp,
        (unsigned char)state.m_PassOp, (unsigned char)state.m_CompareFunc, (unsigned char)state.m_nTestMask,
        (unsigned char)state.m_nWriteMask, (unsigned char)state.m_nReferenceValue } );
}

void SceneCamera( float *eye )
{
    const auto &view = s_uiTransform.current[MATERIAL_VIEW];
    for ( int i = 0; i < 3; ++i )
        eye[i] = -( view[3][0]*view[i][0] + view[3][1]*view[i][1] + view[3][2]*view[i][2] );
}

void BindEnvironment( IMaterial *material )
{
    DX11::Environment env{};
    SceneCamera( env.eye );
    const bool water = s_fog.mode == MATERIAL_FOG_LINEAR_BELOW_FOG_Z;
    const bool waterRange = water && s_fog.waterEnd > s_fog.waterStart;
    const float start = waterRange ? s_fog.waterStart : s_fog.start;
    const float end = waterRange ? s_fog.waterEnd : s_fog.end;
    if ( s_fog.mode != MATERIAL_FOG_NONE && end > start && !material->GetMaterialVarFlag( MATERIAL_VAR_NOFOG ) )
    {
        static unsigned char previous[3]{};
        static float linear[3]{};
        for ( int i = 0; i < 3; ++i )
        {
            if ( previous[i] != s_fog.color[i] )
            {
                previous[i] = s_fog.color[i];
                linear[i] = powf( previous[i] / 255.f, 2.2f );
            }
            env.color[i] = linear[i];
        }
        env.color[3] = clamp( s_fog.density, 0.f, 1.f );
        env.range[0] = start;
        env.range[1] = 1.f / ( end - start );
        env.range[2] = s_fog.z;
        env.range[3] = water ? 1.f : 0.f;
    }
    DX11::BindEnvironment( env );
}
