    Vector m_toneMapping{ 1, 1, 1 };
    void SetToneMappingScaleLinear( const Vector &scale ) override
    {
        m_toneMapping = scale;
        s_pendingExposure = scale.x;
    }
    const Vector &GetToneMappingScaleLinear() const override { return m_toneMapping; }
    void GetCurrentColorCorrection( ShaderColorCorrectionInfo_t *info ) override
    {
        if ( g_pShaderUtil )
            g_pShaderUtil->GetCurrentColorCorrection( info );
        else
            *info = {};
    }
    ShaderAPIOcclusionQuery_t CreateOcclusionQueryObject() override
    {
        return reinterpret_cast<ShaderAPIOcclusionQuery_t>( DX11::CreatePixelQuery() );
    }
    void DestroyOcclusionQueryObject( ShaderAPIOcclusionQuery_t handle ) override
    {
        DX11::DestroyPixelQuery( reinterpret_cast<DX11::PixelQuery *>( handle ) );
    }
    void BeginOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t handle ) override
    {
        DX11::BeginPixelQuery( reinterpret_cast<DX11::PixelQuery *>( handle ) );
    }
    void EndOcclusionQueryDrawing( ShaderAPIOcclusionQuery_t handle ) override
    {
        DX11::EndPixelQuery( reinterpret_cast<DX11::PixelQuery *>( handle ) );
    }
    int OcclusionQuery_GetNumPixelsRendered( ShaderAPIOcclusionQuery_t handle, bool flush ) override
    {
        return DX11::QueryPixels( reinterpret_cast<DX11::PixelQuery *>( handle ), flush );
    }
