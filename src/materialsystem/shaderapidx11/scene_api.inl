    void SetLightingState( const MaterialLightingState_t &state ) override
    {
        Vector4D cube[6];
        for ( int i = 0; i < 6; ++i )
        {
            const auto &rgb = state.m_vecAmbientCube[i];
            cube[i].Init( rgb.x, rgb.y, rgb.z, 0 );
        }
        DX11::SetModelAmbient( cube );
        DX11::SetModelLights( state.m_nLocalLightCount, state.m_pLocalLightDesc );
    }

    void DrawInstances( int count, const MeshInstanceData_t *instances ) override
    {
        SceneDrawInstances( count, instances );
    }

    // RenderFlashlights re-submits affected surfaces in a separate additive pass.
    bool InFlashlightMode() const override
    {
        return g_pShaderUtil && g_pShaderUtil->InFlashlightMode();
    }

    void SetFlashlightState( const FlashlightState_t &state, const VMatrix &projection ) override
    {
        SetFlashlightStateEx( state, projection, nullptr );
    }

    void SetFlashlightStateEx( const FlashlightState_t &state, const VMatrix &projection, ITexture *depth ) override
    {
        s_flashlight = state;
        s_flashlightProjection = projection;
        s_flashlightDepth = depth;
        static ConVarRef brightness( "r_flashlightbrightness", true );
        s_flashlightScale = GetHDREnabled() ? ( brightness.IsValid() ? brightness.GetFloat() : 0.25f ) : 2.f;
    }

    const FlashlightState_t &GetFlashlightState( VMatrix &projection ) const override
    {
        projection = s_flashlightProjection;
        return s_flashlight;
    }

    const FlashlightState_t &GetFlashlightStateEx( VMatrix &projection, ITexture **depth ) const override
    {
        if ( depth )
            *depth = s_flashlightDepth;
        return GetFlashlightState( projection );
    }

    bool SupportsShadowDepthTextures() const override { return true; }
    // INTZ is Source's tag for a PC depth target. Storage is native R24G8.
    ImageFormat GetShadowDepthTextureFormat() const override { return IMAGE_FORMAT_NV_INTZ; }
    ImageFormat GetNullTextureFormat() const override { return IMAGE_FORMAT_BGRA8888; }
    float GetShadowDepthBias() const override { return 0.002f; }
    float GetShadowSlopeScaleDepthBias() const override { return 8.f; }

    void GetFlashlightShaderInfo( bool *shadows, bool *uber ) const override
    {
        if ( shadows )
            *shadows = SceneProjectorDepth() != nullptr;
        if ( uber )
            *uber = false;
    }
