    void GetWorldSpaceCameraPosition( float *eye ) const override { SceneCamera( eye ); }
    void GetWorldSpaceCameraDirection( float *dir ) const override
    {
        for ( int i = 0; i < 3; ++i ) dir[i] = -s_uiTransform.current[MATERIAL_VIEW][i][2];
    }
    void SceneFogMode( MaterialFogMode_t mode ) override { s_fog.mode = mode; }
    MaterialFogMode_t GetSceneFogMode() override { return s_fog.mode; }
    MaterialFogMode_t GetCurrentFogType() const override { return s_fog.mode; }
    int GetPixelFogCombo() override { return s_fog.mode == MATERIAL_FOG_LINEAR_BELOW_FOG_Z; }
    void FogStart( float value ) override { s_fog.start = value; }
    void FogEnd( float value ) override { s_fog.end = value; }
    void FogStartWater( float value ) override { s_fog.waterStart = value; }
    void FogEndWater( float value ) override { s_fog.waterEnd = value; }
    void SetFogZ( float value ) override { s_fog.z = value; }
    void FogMaxDensity( float value ) override { s_fog.density = value; }
    void SceneFogColor3ub( unsigned char r, unsigned char g, unsigned char b ) override
    {
        s_fog.color[0] = r; s_fog.color[1] = g; s_fog.color[2] = b;
    }
    void GetSceneFogColor( unsigned char *rgb ) override { memcpy( rgb, s_fog.color, 3 ); }
    void GetFogDistances( float *start, float *end, float *z ) override
    {
        if ( start ) *start = s_fog.start;
        if ( end ) *end = s_fog.end;
        if ( z ) *z = s_fog.z;
    }
    void GetWaterFogDistances( float *start, float *end ) override
    {
        if ( start ) *start = s_fog.waterStart;
        if ( end ) *end = s_fog.waterEnd;
    }
    bool SupportsMipmappedCubemaps() const override { return true; }
    void SetStencilState( const ShaderStencilState_t &state ) override { ApplyStencil( state ); }
    void ClearBuffersObeyStencil( bool color, bool depth ) override { ClearBuffersObeyStencilEx( color, color, depth ); }
    void ClearBuffersObeyStencilEx( bool color, bool alpha, bool depth ) override
    {
        DX11::MaskedClear( rgba, color, alpha, depth );
    }
    void PerformFullScreenStencilOperation() override { DX11::MaskedClear( rgba, false, false, false ); }
    void ClearStencilBufferRectangle( int x, int y, int right, int bottom, int value ) override
    {
        if ( right <= x || bottom <= y ) return;
        const auto saved = s_stencil;
        ShaderStencilState_t clear;
        clear.m_bEnable = true;
        clear.m_PassOp = SHADER_STENCILOP_SET_TO_REFERENCE;
        clear.m_nReferenceValue = value;
        ApplyStencil( clear );
        const DX11::ClipRect rect{ x, y, right, bottom };
        DX11::MaskedClear( rgba, false, false, false, &rect );
        ApplyStencil( saved );
    }
