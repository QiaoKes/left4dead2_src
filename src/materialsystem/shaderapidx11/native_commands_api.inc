    void ExecuteCommandBuffer( uint8 *data ) override;
    bool ExecuteInstanceCommands( const unsigned char *commands, const MeshInstanceData_t &instance );
    void SetStandardTextureHandle( StandardTextureId_t id, ShaderAPITextureHandle_t handle ) override;
    void BindStandardTexture( Sampler_t sampler, StandardTextureId_t id ) override;
    void BindStandardVertexTexture( VertexTextureSampler_t sampler, StandardTextureId_t id ) override;
    void GetStandardTextureDimensions( int *width, int *height, StandardTextureId_t id ) override;
    void SetBooleanVertexShaderConstant( int first, const BOOL *data, int count = 1, bool force = false ) override;
    void SetBooleanPixelShaderConstant( int first, const BOOL *data, int count = 1, bool force = false ) override;
    void SetIntegerVertexShaderConstant( int first, const int *data, int count = 1, bool force = false ) override;
    void SetIntegerPixelShaderConstant( int first, const int *data, int count = 1, bool force = false ) override;

    void FogStart( float value ) override { m_fog.start = value; }
    void FogEnd( float value ) override { m_fog.end = value; }
    void FogStartWater( float value ) override { m_fog.waterStart = value; }
    void FogEndWater( float value ) override { m_fog.waterEnd = value; }
    void FogMaxDensity( float value ) override { m_fog.density = value; }
    void SetFogZ( float value ) override;
    void SceneFogMode( MaterialFogMode_t mode ) override { m_fog.mode = mode; }
    MaterialFogMode_t GetSceneFogMode() override { return m_fog.mode; }
    void SceneFogColor3ub( unsigned char r, unsigned char g, unsigned char b ) override;
    void GetSceneFogColor( unsigned char *rgb ) override;
    void GetFogDistances( float *start, float *end, float *z ) override;
    void GetWaterFogDistances( float *start, float *end ) override;
    // Both deprecated queries assert in the frozen backend.
    int GetPixelFogCombo() override { Assert( false ); return 0; }
    MaterialFogMode_t GetCurrentFogType() const override { Assert( false ); return MATERIAL_FOG_NONE; }
    void SetPixelShaderFogParams( int reg ) override;
    void InvalidateDelayedShaderConstants() override { m_fog.delayed = -1; }
    void SetDepthFeatheringPixelShaderConstant( int reg, float scale ) override;
    void SetToneMappingScaleLinear( const Vector &scale ) override;
    const Vector &GetToneMappingScaleLinear() const override { return m_fog.tone.AsVector3D(); }
    void SetFlashlightState( const FlashlightState_t &state, const VMatrix &matrix ) override;
    void SetFlashlightStateEx( const FlashlightState_t &state, const VMatrix &matrix, ITexture *depth ) override;
    const FlashlightState_t &GetFlashlightState( VMatrix &matrix ) const override;
    const FlashlightState_t &GetFlashlightStateEx( VMatrix &matrix, ITexture **depth ) const override;
    void GetFlashlightShaderInfo( bool *shadows, bool *uber ) const override;
    float GetFlashlightAmbientOcclusion() const override { return m_commandFlashlight.m_flAmbientOcclusion; }
    void EnableSinglePassFlashlightMode( bool enabled ) override { m_singlePassFlashlight = enabled; }
    bool SinglePassFlashlightModeEnabled() override { return m_singlePassFlashlight; }
    bool InFlashlightMode() const override;

private:
    void ResetCommands();
    bool BindExtraConstants();
    void ApplyCommandFog();
    bool TrackLocalCubemap( Sampler_t sampler, int handle );
    bool DynamicCommand( int op, CommandReader &stream );
    bool InstanceCommand( int op, CommandReader &stream, const MeshInstanceData_t &instance );
    bool LightCommand( int op, CommandReader &stream, const MeshInstanceData_t &instance );
    bool FlashlightCommand( int op, CommandReader &stream );
    void CommandError( const char *kind, int code );
    ExtraRegisters m_extraVS, m_extraPS;
    std::array<int, TEXTURE_MAX_STD_TEXTURES> m_standardHandles{};
    unsigned m_localCubemapMask = 0;
    CommandFog m_fog;
    FlashlightState_t m_commandFlashlight;
    UberlightConstants m_uberlight;
    VMatrix m_flashlightMatrix;
    ITexture *m_flashlightDepth = nullptr;
    bool m_singlePassFlashlight = false, m_flashlightValid = false;
    float m_flashlightScale = 0;
public:
