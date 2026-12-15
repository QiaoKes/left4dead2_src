#pragma once

#include <array>
#include <cstdint>
#include <vector>
#include "materialsystem/imaterialsystem.h"

struct ShaderViewport_t;

namespace DX11
{
class SourceRenderContext;

// VS b3, separate from the original float register file. Planes operate on
// the original homogeneous D3D position, before any raster-space correction.
struct alignas(16) MatrixClipPlanes
{
    float planes[6][4]{};
    uint32_t mask = 0;
    uint32_t padding[3]{};
};
static_assert( sizeof( MatrixClipPlanes ) == 112 );

class SourceMatrices
{
public:
    using Matrix = std::array<float, 16>;
    using Plane = std::array<float, 4>;
    SourceMatrices();
    void Invalidate();
    bool Mode( MaterialMatrixMode_t mode );
    void Push();
    bool Pop();
    void Identity();
    bool CameraToWorld();
    void Load( const float *data );
    void Multiply( const float *data, bool local );
    void Rotate( float degrees, float x, float y, float z );
    void Translate( float x, float y, float z );
    void Scale( float x, float y, float z );
    void Ortho( double left, double top, double right, double bottom, double zn, double zf );
    void Perspective( double fov, double aspect, double zn, double zf,
                      double bottom = 0, double top = 1, double left = 0, double right = 1 );
    bool Pick( int x, int y, int width, int height, const ShaderViewport_t &viewport );
    const Matrix &Get( MaterialMatrixMode_t mode ) const { return m_stack[mode].back(); }
    const Plane &Camera() const { return m_camera; }
    const Plane &Direction() const { return m_direction; }
    Plane NearFar() const;
    void FogZ( float z, SourceRenderContext &context );
    void SetWeights( int count ) { m_weights = count; }
    int Weights() const { return m_weights; }
    bool LoadBone( int index, const float *data );
    void FillInstance( MeshInstanceData_t &instance );
    bool CommitSkinning( SourceRenderContext &context, const MeshInstanceData_t &instance, bool instanced );
    void HeightZ( float value );
    void HeightMode( MaterialHeightClipMode_t mode );
    void FastPlane( const float *data );
    void FastClip( bool enable );
    void UserPlane( int index, const float *data );
    void UserClip( int index, bool enable );
    void OverrideTransform( bool enable );
    void UserTransform( const VMatrix &view );
    const MatrixClipPlanes &Planes() const { return m_planes; }
    bool Commit( SourceRenderContext &context, bool perPass, bool emulateDepthBias = false );

private:
    enum class Kind { General, Identity, CameraToWorld };
    void Change( const Matrix &matrix, Kind kind = Kind::General );
    void UpdateHeight();
    bool ProjectPlanes();
    std::array<std::vector<Matrix>, NUM_MATRIX_MODES> m_stack;
    std::array<Kind, NUM_MATRIX_MODES> m_kind{};
    MaterialMatrixMode_t m_mode = MATERIAL_MODEL;
    Plane m_camera{}, m_direction{ 0, 0, -1, 0 };
    bool m_modelDirty = true, m_viewDirty = true, m_projectionDirty = true;
    bool m_emulateDepthBias = false;
    int m_weights = 0, m_maxBone = 0;
    matrix3x4_t m_bones[NUM_MODEL_TRANSFORMS];
    MaterialHeightClipMode_t m_heightMode = MATERIAL_HEIGHTCLIPMODE_DISABLE;
    float m_height = 0;
    bool m_override = false, m_fast = false, m_planesDirty = true;
    Matrix m_userView, m_fastProjection{};
    Plane m_fastPlane{};
    std::array<Plane, 6> m_userPlanes{};
    MatrixClipPlanes m_planes;
};
}
