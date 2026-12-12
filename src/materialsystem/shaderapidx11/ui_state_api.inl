// IShaderAPI matrix stacks and dynamic scissor state.
void MatrixMode( MaterialMatrixMode_t mode ) override
{
    if ( unsigned( mode ) < NUM_MATRIX_MODES )
        s_uiTransform.mode = mode;
}

void PushMatrix() override
{
    s_uiTransform.saved[s_uiTransform.mode].AddToTail( s_uiTransform.Active() );
}

void PopMatrix() override
{
    auto &stack = s_uiTransform.saved[s_uiTransform.mode];
    if ( stack.Count() )
    {
        s_uiTransform.Active() = stack.Tail();
        stack.RemoveMultipleFromTail( 1 );
    }
}

void LoadMatrix( float *m ) override
{
    memcpy( s_uiTransform.Active().Base(), m, 16 * sizeof( float ) );
}

void GetMatrix( MaterialMatrixMode_t mode, float *dst ) override
{
    if ( unsigned( mode ) < NUM_MATRIX_MODES )
        memcpy( dst, s_uiTransform.current[mode].Base(), 16 * sizeof( float ) );
}

void LoadIdentity() override { s_uiTransform.Active().Identity(); }

void MultMatrix( float *m ) override
{
    VMatrix matrix;
    memcpy( matrix.Base(), m, 16 * sizeof( float ) );
    s_uiTransform.Active() = s_uiTransform.Active() * matrix;
}

void MultMatrixLocal( float *m ) override
{
    VMatrix matrix;
    memcpy( matrix.Base(), m, 16 * sizeof( float ) );
    s_uiTransform.Active() = matrix * s_uiTransform.Active();
}

void LoadCameraToWorld() override
{
    VMatrix inverse;
    if ( MatrixInverseGeneral( s_uiTransform.current[MATERIAL_VIEW], inverse ) )
    {
        inverse[3][0] = inverse[3][1] = inverse[3][2] = 0;
        s_uiTransform.Active() = inverse;
    }
}

void Ortho( double left, double top, double right, double bottom, double zNear, double zFar ) override
{
    VMatrix matrix;
    MatrixBuildOrtho( matrix, left, top, right, bottom, zNear, zFar );
    s_uiTransform.ApplyLocal( matrix );
}

void PerspectiveX( double fov, double aspect, double zNear, double zFar ) override
{
    VMatrix matrix;
    MatrixBuildPerspectiveX( matrix, fov, aspect, zNear, zFar );
    s_uiTransform.ApplyLocal( matrix );
}

void PerspectiveOffCenterX( double fov, double aspect, double zNear, double zFar,
                            double bottom, double top, double left, double right ) override
{
    VMatrix matrix;
    MatrixBuildPerspectiveOffCenterX( matrix, fov, aspect, zNear, zFar, bottom, top, left, right );
    s_uiTransform.ApplyLocal( matrix );
}

void Rotate( float angle, float x, float y, float z ) override
{
    VMatrix matrix;
    MatrixBuildRotationAboutAxis( matrix, Vector( x, y, z ), angle );
    s_uiTransform.ApplyLocal( matrix );
}

void Scale( float x, float y, float z ) override
{
    VMatrix matrix;
    MatrixBuildScale( matrix, x, y, z );
    s_uiTransform.ApplyLocal( matrix );
}

void Translate( float x, float y, float z ) override
{
    VMatrix matrix;
    MatrixBuildTranslation( matrix, x, y, z );
    s_uiTransform.ApplyLocal( matrix );
}

void SetScissorRect( int left, int top, int right, int bottom, bool enabled ) override
{
    s_uiTransform.scissor = { left, top, right, bottom };
    s_uiTransform.scissorEnabled = enabled;
}
