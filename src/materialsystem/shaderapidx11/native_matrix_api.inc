    void MatrixMode( MaterialMatrixMode_t mode ) override;
    void PushMatrix() override { m_matrices.Push(); }
    void PopMatrix() override;
    void LoadIdentity() override { if ( !IsDeactivated() ) m_matrices.Identity(); }
    void LoadCameraToWorld() override;
    void LoadMatrix( float *m ) override;
    void MultMatrix( float *m ) override;
    void MultMatrixLocal( float *m ) override;
    void GetMatrix( MaterialMatrixMode_t mode, float *dst ) override;
    void Rotate( float angle, float x, float y, float z ) override;
    void Translate( float x, float y, float z ) override;
    void Scale( float x, float y, float z ) override;
    void ScaleXY( float x, float y ) override { Scale( x, y, 1 ); }
    void Ortho( double left, double top, double right, double bottom, double zn, double zf ) override;
    void PerspectiveX( double fov, double aspect, double zn, double zf ) override;
    void PerspectiveOffCenterX( double fov, double aspect, double zn, double zf,
                                double bottom, double top, double left, double right ) override;
    void PickMatrix( int x, int y, int width, int height ) override;
    void GetWorldSpaceCameraPosition( float *pos ) const override;
    void GetWorldSpaceCameraDirection( float *dir ) const override;
    void SetVSNearAndFarZ( int reg ) override { SetVertexShaderConstant( reg, m_matrices.NearFar().data(), 1 ); }
    float GetFarZ() override { return m_matrices.NearFar()[1]; }
    void SetNumBoneWeights( int count ) override { m_matrices.SetWeights( count ); }
    int GetCurrentNumBones() const override { return m_matrices.Weights(); }
    void LoadBoneMatrix( int index, const float *m ) override;
    void SetClipPlane( int index, const float *plane ) override;
    void EnableClipPlane( int index, bool enable ) override;
    void SetHeightClipZ( float z ) override { m_matrices.HeightZ( z ); }
    void SetHeightClipMode( MaterialHeightClipMode_t mode ) override { m_matrices.HeightMode( mode ); }
    void SetFastClipPlane( const float *plane ) override;
    void EnableFastClip( bool enable ) override { m_matrices.FastClip( enable ); }
    void EnableUserClipTransformOverride( bool enable ) override { m_matrices.OverrideTransform( enable ); }
    void UserClipTransform( const VMatrix &view ) override { m_matrices.UserTransform( view ); }

    void ResetMatrices() { m_matrices = SourceMatrices{}; }
    void InvalidateMatrices() { m_matrices.Invalidate(); }
    void SetMatrixFogZ( float z ) { m_matrices.FogZ( z, RenderContext() ); }
    void FillMatrixInstance( MeshInstanceData_t &instance ) { m_matrices.FillInstance( instance ); }
    bool CommitSkinningMatrices( const MeshInstanceData_t &instance, bool instanced = false );
    bool CommitMatrices( bool perPass = false );
    const MatrixClipPlanes &MatrixPlanes() const { return m_matrices.Planes(); }
private:
    SourceMatrices m_matrices;
public:
