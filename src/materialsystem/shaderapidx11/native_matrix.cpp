#define NOMINMAX
#include <DirectXMath.h>
#include <cmath>
#include <cstring>
#include "native_matrix.h"
#include "native_render_context.h"
#include "materialsystem/imesh.h"
#include "materialsystem/ishader.h"
#include "tier0/dbg.h"

namespace DX11
{
using namespace DirectX;
namespace
{
// Source's ShaderAPI passes D3DX-compatible row-vector transforms. Keep that
// representation until the register boundary (491f7e1 shaderapidx8.cpp:11359).
using Rows = SourceMatrices::Matrix;
XMMATRIX ReadRows( const float *src )
{
    XMFLOAT4X4 value;
    std::memcpy( &value, src, sizeof( value ) );
    return XMLoadFloat4x4( &value );
}

Rows XM_CALLCONV StoreRows( FXMMATRIX matrix )
{
    XMFLOAT4X4 value;
    XMStoreFloat4x4( &value, matrix );
    Rows result;
    std::memcpy( result.data(), &value, sizeof( value ) );
    return result;
}

bool XM_CALLCONV Inverse( FXMMATRIX matrix, XMMATRIX &out )
{
    XMVECTOR det;
    out = XMMatrixInverse( &det, matrix );
    return XMVectorGetX( det ) != 0 && !XMMatrixIsNaN( out ) && !XMMatrixIsInfinite( out );
}

XMVECTOR ReadPlane( const SourceMatrices::Plane &p )
{
    return XMVectorSet( p[0], p[1], p[2], p[3] );
}

constexpr Rows unit{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
}

SourceMatrices::SourceMatrices() : m_userView( unit )
{
    for ( auto &stack : m_stack ) stack.push_back( unit );
    for ( auto &bone : m_bones ) std::memcpy( bone.Base(), unit.data(), 12 * sizeof( float ) );
}

void SourceMatrices::Invalidate()
{
    m_kind.fill( Kind::General );
    m_mode = MATERIAL_MODEL;
    m_modelDirty = m_viewDirty = m_projectionDirty = m_planesDirty = true;
    m_override = m_fast = m_emulateDepthBias = false;
    m_planes = {};
    m_userPlanes = {};
    m_userView = unit;
    m_camera[3] = 0;
    m_weights = 0;
}

bool SourceMatrices::Mode( MaterialMatrixMode_t mode )
{
    if ( mode < 0 || mode >= NUM_MATRIX_MODES ) return false;
    m_mode = mode;
    return true;
}

void SourceMatrices::Change( const Matrix &matrix, Kind kind )
{
    m_stack[m_mode].back() = matrix;
    m_kind[m_mode] = kind;
    if ( m_mode == MATERIAL_MODEL ) m_modelDirty = true;
    if ( m_mode == MATERIAL_PROJECTION ) m_projectionDirty = m_planesDirty = true;
    if ( m_mode != MATERIAL_VIEW ) return;
    m_viewDirty = true;
    if ( !m_override ) m_planesDirty = true;
    for ( int i = 0; i < 3; ++i )
    {
        const float *r = matrix.data() + i * 4;
        m_camera[i] = -( matrix[12] * r[0] + matrix[13] * r[1] + matrix[14] * r[2] );
        m_direction[i] = -r[2];
    }
    // Preserve the water-fog divisor guard in CacheWorldSpaceCamera.
    if ( std::fabs( m_camera[2] ) <= 0.00001f ) m_camera[2] = 0.01f;
}

void SourceMatrices::Push()
{
    m_stack[m_mode].push_back( Get( m_mode ) );
}

bool SourceMatrices::Pop()
{
    auto &stack = m_stack[m_mode];
    if ( stack.size() <= 1 ) return false;
    stack.pop_back();
    Change( stack.back() );
    return true;
}

void SourceMatrices::Identity()
{
    if ( m_kind[m_mode] != Kind::Identity ) Change( unit, Kind::Identity );
}

bool SourceMatrices::CameraToWorld()
{
    if ( m_kind[m_mode] == Kind::CameraToWorld ) return true;
    XMMATRIX inverse;
    if ( !Inverse( ReadRows( Get( MATERIAL_VIEW ).data() ), inverse ) ) return false;
    auto value = StoreRows( inverse );
    value[12] = value[13] = value[14] = 0;
    Change( value, Kind::CameraToWorld );
    return true;
}

void SourceMatrices::Load( const float *data )
{
    for ( size_t i = 0; i < unit.size(); ++i )
    {
        if ( std::fabs( data[i] - unit[i] ) < 1e-3 ) continue;
        Matrix value;
        std::memcpy( value.data(), data, sizeof( value ) );
        Change( value );
        return;
    }
    Identity();
}

void SourceMatrices::Multiply( const float *data, bool local )
{
    const auto lhs = ReadRows( Get( m_mode ).data() ), rhs = ReadRows( data );
    Change( StoreRows( local ? XMMatrixMultiply( rhs, lhs ) : XMMatrixMultiply( lhs, rhs ) ) );
}

void SourceMatrices::Rotate( float degrees, float x, float y, float z )
{
    const auto axis = XMVectorSet( x, y, z, 0 );
    const float radians = float( 3.14159265358979323846 * degrees / 180.0 );
    Multiply( StoreRows( XMMatrixRotationAxis( axis, radians ) ).data(), true );
}

void SourceMatrices::Translate( float x, float y, float z )
{
    Multiply( StoreRows( XMMatrixTranslation( x, y, z ) ).data(), true );
}

void SourceMatrices::Scale( float x, float y, float z )
{
    Multiply( StoreRows( XMMatrixScaling( x, y, z ) ).data(), true );
}

void SourceMatrices::Ortho( double left, double top, double right, double bottom, double zn, double zf )
{
    // The historical implementation interprets arguments 2 and 3 differently
    // from the public parameter names. Preserve the resulting Y orientation.
    Multiply( StoreRows( XMMatrixOrthographicOffCenterRH( float( left ), float( right ), float( top ),
                                                          float( bottom ), float( zn ), float( zf ) ) ).data(), true );
}

void SourceMatrices::Perspective( double fov, double aspect, double zn, double zf,
                                  double bottom, double top, double left, double right )
{
    const float width = float( 2 * zn * std::tan( fov * 3.14159265358979323846 / 360.0 ) );
    const float height = float( width / aspect );
    const auto edge = []( float size, double t ) { return float( -size / 2 * ( 1 - t ) + t * ( size / 2 ) ); };
    const auto matrix = XMMatrixPerspectiveOffCenterRH( edge( width, left ), edge( width, right ),
        edge( height, bottom ), edge( height, top ), float( zn ), float( zf ) );
    Multiply( StoreRows( matrix ).data(), true );
}

bool SourceMatrices::Pick( int x, int y, int width, int height, const ShaderViewport_t &v )
{
    if ( !width || !height || !v.m_nWidth || !v.m_nHeight ) return false;
    // 491f7e1:11250 uses TopLeftX for both axes. Preserve this even for subviews.
    const float px = float( 2.0 * float( x - v.m_nTopLeftX ) / v.m_nWidth - 1 );
    const float py = float( 2.0 * float( y - v.m_nTopLeftX ) / v.m_nHeight - 1 );
    const float pw = float( 2.0 * width / v.m_nWidth ), ph = float( 2.0 * height / v.m_nHeight );
    Matrix value = unit;
    value[0] = 2 / pw;
    value[5] = 2 / ph;
    value[12] = -2 * px / pw;
    value[13] = -2 * py / ph;
    Multiply( value.data(), true );
    return true;
}

void SourceMatrices::FogZ( float z, SourceRenderContext &context )
{
    m_camera[3] = z;
    context.SetVertexConstants( VERTEX_SHADER_CAMERA_POS, m_camera.data(), 1 );
}

bool SourceMatrices::LoadBone( int index, const float *data )
{
    if ( !data || index < 0 || index >= NUM_MODEL_TRANSFORMS ) return false;
    std::memcpy( m_bones[index].Base(), data, 12 * sizeof( float ) );
    if ( index > m_maxBone ) m_maxBone = index;
    if ( !index )
    {
        Mode( MATERIAL_MODEL );
        Matrix pose = unit;
        std::memcpy( pose.data(), data, 12 * sizeof( float ) );
        Load( StoreRows( XMMatrixTranspose( ReadRows( pose.data() ) ) ).data() );
    }
    return true;
}

void SourceMatrices::FillInstance( MeshInstanceData_t &instance )
{
    if ( m_maxBone && m_weights )
    {
        instance.m_nBoneCount = m_maxBone + 1;
        m_maxBone = 0;
    }
    else
    {
        const auto model = StoreRows( XMMatrixTranspose( ReadRows( Get( MATERIAL_MODEL ).data() ) ) );
        std::memcpy( m_bones[0].Base(), model.data(), 12 * sizeof( float ) );
        instance.m_nBoneCount = 1;
    }
    instance.m_pPoseToWorld = m_bones;
}

bool SourceMatrices::CommitSkinning( SourceRenderContext &context, const MeshInstanceData_t &instance, bool instanced )
{
    if ( !m_weights && !instanced ) return true;
    const int count = instance.m_nBoneCount;
    if ( count < 0 || count > NUM_MODEL_TRANSFORMS ) return false;
    if ( instance.m_pBoneRemap )
    {
        if ( !instance.m_pPoseToWorld ) return false;
        // A studio pose has up to MAXSTUDIOBONES (128) entries, while
        // the local dynamic palette has only NUM_MODEL_TRANSFORMS.
        for ( int i = 0; i < count; ++i )
        {
            const auto &r = instance.m_pBoneRemap[i];
            if ( r.m_nActualBoneIndex < 0 || r.m_nActualBoneIndex >= NUM_MODEL_TRANSFORMS ||
                 r.m_nSrcBoneIndex < 0 || r.m_nSrcBoneIndex >= ( instance.m_pPoseToWorld == m_bones ? NUM_MODEL_TRANSFORMS : 128 ) ) return false;
        }
    }
    m_modelDirty = true;
    const int n = count || instance.m_pBoneRemap ? count : 1;
    if ( !instance.m_pPoseToWorld )
        return context.SetVertexConstants( VERTEX_SHADER_MODEL, unit.data(), 3 );
    for ( int i = 0; i < n; ++i )
    {
        const int src = instance.m_pBoneRemap ? instance.m_pBoneRemap[i].m_nSrcBoneIndex : i;
        const int dst = instance.m_pBoneRemap ? instance.m_pBoneRemap[i].m_nActualBoneIndex : i;
        if ( !context.SetVertexConstants( VERTEX_SHADER_BONE_TRANSFORM( dst ),
                                          instance.m_pPoseToWorld[src].Base(), 3 ) ) return false;
    }
    return true;
}

SourceMatrices::Plane SourceMatrices::NearFar() const
{
    const auto &p = Get( MATERIAL_PROJECTION );
    const float n = p[14] / p[10];
    // DX9 only defines x/y. Do not publish uninitialized stack bytes in z/w.
    return { n, ( p[14] * n ) / ( n + p[14] ), 0, 0 };
}

void SourceMatrices::HeightZ( float value )
{
    if ( m_height == value ) return;
    m_height = value;
    UpdateHeight();
}

void SourceMatrices::HeightMode( MaterialHeightClipMode_t mode )
{
    if ( m_heightMode == mode ) return;
    m_heightMode = mode;
    UpdateHeight();
}

void SourceMatrices::UpdateHeight()
{
    m_projectionDirty = true;
    FastClip( m_heightMode != MATERIAL_HEIGHTCLIPMODE_DISABLE );
    if ( !m_fast ) return;
    const float sign = m_heightMode == MATERIAL_HEIGHTCLIPMODE_RENDER_ABOVE_HEIGHT ? 1.f : -1.f;
    const float plane[] = { 0, 0, sign, sign * m_height };
    FastPlane( plane );
}

void SourceMatrices::FastPlane( const float *data )
{
    const Plane plane{ data[0], data[1], data[2], -data[3] };
    if ( m_fastPlane == plane ) return;
    m_fastPlane = plane;
    m_planesDirty = m_projectionDirty = true;
}

void SourceMatrices::FastClip( bool enable )
{
    if ( enable == m_fast ) return;
    m_fast = enable;
    m_planesDirty = m_projectionDirty = true;
}

void SourceMatrices::UserPlane( int index, const float *data )
{
    if ( unsigned( index ) >= m_userPlanes.size() ) return;
    m_userPlanes[index] = { data[0], data[1], data[2], -data[3] };
    m_planesDirty = true;
}

void SourceMatrices::UserClip( int index, bool enable )
{
    if ( unsigned( index ) >= m_userPlanes.size() ) return;
    const auto bit = 1u << index;
    m_planes.mask = enable ? m_planes.mask | bit : m_planes.mask & ~bit;
    m_planesDirty = true;
}

void SourceMatrices::OverrideTransform( bool enable )
{
    if ( m_override == enable ) return;
    m_override = enable;
    m_planesDirty = true;
    if ( m_fast ) m_projectionDirty = true;
}

void SourceMatrices::UserTransform( const VMatrix &view )
{
    m_userView = StoreRows( XMMatrixTranspose( ReadRows( view.Base() ) ) );
    if ( m_override )
    {
        m_planesDirty = true;
        if ( m_fast ) m_projectionDirty = true;
    }
}

bool SourceMatrices::ProjectPlanes()
{
    const auto view = ReadRows( ( m_override ? m_userView : Get( MATERIAL_VIEW ) ).data() );
    const auto proj = ReadRows( Get( MATERIAL_PROJECTION ).data() );
    if ( m_planes.mask )
    {
        XMMATRIX inverse;
        if ( !Inverse( XMMatrixMultiply( view, proj ), inverse ) ) return false;
        const auto transform = XMMatrixTranspose( inverse );
        for ( unsigned i = 0; i < m_userPlanes.size(); ++i )
        {
            if ( !( m_planes.mask & ( 1u << i ) ) ) continue;
            XMFLOAT4 value;
            XMStoreFloat4( &value, XMVector4Transform( ReadPlane( m_userPlanes[i] ), transform ) );
            std::memcpy( m_planes.planes[i], &value, sizeof( value ) );
        }
    }
    if ( m_fast )
    {
        // Frozen CommitFastClipPlane halves _43 even for a rejected plane.
        Matrix adjusted = Get( MATERIAL_PROJECTION );
        adjusted[14] *= 0.5f;
        const auto nearProj = ReadRows( adjusted.data() );
        XMMATRIX invView, invProj;
        if ( !Inverse( view, invView ) || !Inverse( nearProj, invProj ) ) return false;
        auto plane = XMPlaneNormalize( ReadPlane( m_fastPlane ) );
        plane = XMVector4Transform( plane, XMMatrixTranspose( invView ) );
        plane = XMVector4Transform( plane, XMMatrixTranspose( invProj ) );
        auto shear = XMMatrixIdentity();
        if ( XMVectorGetZ( plane ) * XMVectorGetW( plane ) <= -0.4f )
        {
            shear.r[2] = XMVector4Normalize( plane );
            shear = XMMatrixTranspose( shear );
        }
        m_fastProjection = StoreRows( XMMatrixMultiply( nearProj, shear ) );
    }
    m_planesDirty = false;
    return true;
}

bool SourceMatrices::Commit( SourceRenderContext &context, bool perPass, bool emulateDepthBias )
{
    if ( m_planesDirty && !ProjectPlanes() ) return false;
    if ( emulateDepthBias != m_emulateDepthBias )
    {
        m_emulateDepthBias = emulateDepthBias;
        m_projectionDirty = true;
    }
    // Material helpers may overwrite registers between draw and pass. Only
    // projection changes trigger a second transform upload inside a pass.
    const bool viewDirty = !perPass && m_viewDirty;
    const bool modelDirty = !perPass && m_modelDirty && m_weights < 1;
    if ( viewDirty && !context.SetVertexConstants( VERTEX_SHADER_CAMERA_POS, m_camera.data(), 1 ) ) return false;
    if ( modelDirty || viewDirty || m_projectionDirty )
    {
        const auto model = ReadRows( Get( MATERIAL_MODEL ).data() );
        const auto view = ReadRows( Get( MATERIAL_VIEW ).data() );
        auto proj = ReadRows( ( m_fast ? m_fastProjection : Get( MATERIAL_PROJECTION ) ).data() );
        if ( emulateDepthBias )
        {
            const auto &vp = context.PassState().viewport;
            proj = XMMatrixMultiply( proj, XMMatrixTranslation( 0, 0, -( vp.m_flMaxZ - vp.m_flMinZ ) / 16384 ) );
        }
        const auto write = [&]( int reg, const XMMATRIX &value, int rows )
        {
            const auto constants = StoreRows( XMMatrixTranspose( value ) );
            return context.SetVertexConstants( reg, constants.data(), rows );
        };
        if ( ( viewDirty || m_projectionDirty ) &&
             !write( VERTEX_SHADER_VIEWPROJ, XMMatrixMultiply( view, proj ), 4 ) ) return false;
        if ( !write( VERTEX_SHADER_MODELVIEWPROJ, XMMatrixMultiply( XMMatrixMultiply( model, view ), proj ), 4 ) )
            return false;
        if ( modelDirty && !write( VERTEX_SHADER_MODEL, model, 3 ) ) return false;
    }
    m_projectionDirty = false;
    if ( !perPass ) m_viewDirty = m_modelDirty = false;
    return true;
}
}
