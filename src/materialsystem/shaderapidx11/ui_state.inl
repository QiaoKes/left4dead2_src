// Included inside shaderapidx11.cpp's anonymous namespace. CMatRenderContext
// transposes its column-vector matrices before calling IShaderAPI. Keep that
// row-vector layout all the way through to the SM5 constant buffer.
struct UITransformState
{
    VMatrix current[NUM_MATRIX_MODES];
    CUtlVector<VMatrix> saved[NUM_MATRIX_MODES];
    MaterialMatrixMode_t mode = MATERIAL_MODEL;
    DX11::ClipRect scissor{};
    bool scissorEnabled = false;

    UITransformState()
    {
        for ( VMatrix &matrix : current )
            matrix.Identity();
    }

    VMatrix &Active() { return current[mode]; }

    // MatrixBuild* helpers produce Source column-vector matrices.
    void ApplyLocal( const VMatrix &matrix )
    {
        VMatrix transposed;
        MatrixTranspose( matrix, transposed );
        Active() = transposed * Active();
    }
};
UITransformState s_uiTransform;

bool UIGetTransform( float *mvp, DX11::ClipRect *clip )
{
    const auto &matrices = s_uiTransform.current;
    const VMatrix transform = matrices[MATERIAL_MODEL] * matrices[MATERIAL_VIEW] * matrices[MATERIAL_PROJECTION];
    memcpy( mvp, transform.Base(), sizeof( float ) * 16 );

    if ( !s_uiTransform.scissorEnabled || !clip )
        return false;

    // Both rectangles use render-target coordinates and exclusive right/bottom.
    const auto &rect = s_uiTransform.scissor;
    const int x = s_viewport.m_nTopLeftX, y = s_viewport.m_nTopLeftY;
    const int right = x + s_viewport.m_nWidth, bottom = y + s_viewport.m_nHeight;
    clip->left = clamp( rect.left, x, right );
    clip->top = clamp( rect.top, y, bottom );
    clip->right = clamp( rect.right, clip->left, right );
    clip->bottom = clamp( rect.bottom, clip->top, bottom );
    return true;
}
