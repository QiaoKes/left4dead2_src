#include "native_device_base.h"
#include "../shaderapidx9/hardwareconfig.h"
#include "tier0/dbg.h"
#include <cstring>

namespace DX11
{
void NativeDeviceBase::MatrixMode( MaterialMatrixMode_t mode )
{
    if ( !m_matrices.Mode( mode ) ) Warning( "DX11: invalid matrix stack %d.\n", int( mode ) );
}

void NativeDeviceBase::PopMatrix()
{
    if ( !IsDeactivated() && !m_matrices.Pop() ) Warning( "DX11: matrix stack underflow.\n" );
}

void NativeDeviceBase::LoadCameraToWorld()
{
    if ( !IsDeactivated() && !m_matrices.CameraToWorld() ) Warning( "DX11: singular camera matrix.\n" );
}

void NativeDeviceBase::LoadMatrix( float *m )
{
    if ( !IsDeactivated() ) m_matrices.Load( m );
}

void NativeDeviceBase::MultMatrix( float *m )
{
    if ( !IsDeactivated() ) m_matrices.Multiply( m, false );
}

void NativeDeviceBase::MultMatrixLocal( float *m )
{
    if ( !IsDeactivated() ) m_matrices.Multiply( m, true );
}

void NativeDeviceBase::GetMatrix( MaterialMatrixMode_t mode, float *dst )
{
    if ( mode < 0 || mode >= NUM_MATRIX_MODES || !dst )
    {
        Warning( "DX11: invalid matrix query for stack %d.\n", int( mode ) );
        return;
    }
    std::memcpy( dst, m_matrices.Get( mode ).data(), sizeof( float ) * 16 );
}

void NativeDeviceBase::Rotate( float angle, float x, float y, float z )
{
    if ( !IsDeactivated() ) m_matrices.Rotate( angle, x, y, z );
}

void NativeDeviceBase::Translate( float x, float y, float z )
{
    if ( !IsDeactivated() ) m_matrices.Translate( x, y, z );
}

void NativeDeviceBase::Scale( float x, float y, float z )
{
    if ( !IsDeactivated() ) m_matrices.Scale( x, y, z );
}

void NativeDeviceBase::Ortho( double left, double top, double right, double bottom, double zn, double zf )
{
    if ( !IsDeactivated() ) m_matrices.Ortho( left, top, right, bottom, zn, zf );
}

void NativeDeviceBase::PerspectiveX( double fov, double aspect, double zn, double zf )
{
    if ( !IsDeactivated() ) m_matrices.Perspective( fov, aspect, zn, zf );
}

void NativeDeviceBase::PerspectiveOffCenterX( double fov, double aspect, double zn, double zf,
                                               double bottom, double top, double left, double right )
{
    if ( !IsDeactivated() ) m_matrices.Perspective( fov, aspect, zn, zf, bottom, top, left, right );
}

void NativeDeviceBase::PickMatrix( int x, int y, int width, int height )
{
    if ( IsDeactivated() ) return;
    ShaderViewport_t viewport;
    if ( !GetViewports( &viewport, 1 ) || !m_matrices.Pick( x, y, width, height, viewport ) )
        Warning( "DX11: invalid picking region or viewport.\n" );
}

void NativeDeviceBase::GetWorldSpaceCameraPosition( float *pos ) const
{
    std::memcpy( pos, m_matrices.Camera().data(), 3 * sizeof( float ) );
}

void NativeDeviceBase::GetWorldSpaceCameraDirection( float *dir ) const
{
    std::memcpy( dir, m_matrices.Direction().data(), 3 * sizeof( float ) );
}

void NativeDeviceBase::LoadBoneMatrix( int index, const float *m )
{
    if ( !IsDeactivated() && !m_matrices.LoadBone( index, m ) )
        Warning( "DX11: invalid bone matrix %d.\n", index );
}

void NativeDeviceBase::SetClipPlane( int index, const float *plane )
{
    if ( plane && index >= 0 && index < MAXUSERCLIPPLANES && index < g_pHardwareConfig->MaxUserClipPlanes() )
        m_matrices.UserPlane( index, plane );
    else
        Warning( "DX11: invalid user clip plane %d.\n", index );
}

void NativeDeviceBase::EnableClipPlane( int index, bool enable )
{
    if ( index >= 0 && index < MAXUSERCLIPPLANES && index < g_pHardwareConfig->MaxUserClipPlanes() )
        m_matrices.UserClip( index, enable );
    else
        Warning( "DX11: invalid user clip plane %d.\n", index );
}

void NativeDeviceBase::SetFastClipPlane( const float *plane )
{
    if ( plane ) m_matrices.FastPlane( plane );
    else Warning( "DX11: missing fast clip plane.\n" );
}

bool NativeDeviceBase::CommitSkinningMatrices( const MeshInstanceData_t &instance, bool instanced )
{
    if ( m_matrices.CommitSkinning( RenderContext(), instance, instanced ) ) return true;
    Warning( "DX11: invalid skinning matrix range or remap.\n" );
    return false;
}

bool NativeDeviceBase::CommitMatrices( bool perPass )
{
    const auto *snapshot = RenderContext().FindSnapshot( RenderContext().CurrentSnapshot() );
    const bool bias = snapshot && snapshot->offset != SHADER_POLYOFFSET_DISABLE &&
                      !g_pHardwareConfig->Caps().m_ZBiasAndSlopeScaledDepthBiasSupported;
    if ( m_matrices.Commit( RenderContext(), perPass, bias ) ) return true;
    Warning( "DX11: could not project clip planes or commit transform constants.\n" );
    return false;
}
}
