#pragma once
#include "native_lifecycle.h"
#include "shaderapi/ishaderdevice.h"
#include "tier0/threadtools.h"

namespace DX11
{
// Retain the Source device ABI. Mesh, shader and state implementations must
// supply the remaining methods before ShaderDevice001 can be registered.
class NativeDeviceBase : public IShaderDevice
{
public:
    void ReleaseResources( bool managed = true ) override { m_resources.Release( *this, managed ); }
    void ReacquireResources() override { m_resources.Acquire( *this ); }
    void HandleThreadEvent( uint32 event ) override;
    bool IsUsingGraphics() const override;
    void GetBackBufferDimensions( int &width, int &height ) const override;
    // Both non-interactive front buffer operations are Xbox-only at 491f7e1.
    void EnableNonInteractiveMode( MaterialNonInteractiveMode_t, ShaderNonInteractiveInfo_t * ) override {}
    void RefreshFrontBufferNonInteractive() override {}
    void AcquireThreadOwnership() { m_owner = ThreadGetCurrentId(); }
    void ReleaseThreadOwnership() { m_owner = 0xffffffffu; }
    bool OnOwnerThread() const { return m_owner == ThreadGetCurrentId() && ThreadInMainThread(); }
    bool IsDeactivated() const;
    bool ResizeWindow( const ShaderDeviceInfo_t &mode );
protected:
    virtual void ReleaseBuffers() = 0;
    virtual void RestoreBuffers() = 0;
    virtual void ResetState() = 0;
    virtual void OtherAppInitializing( bool active ) = 0;
    virtual void EvictManagedResourcesInternal() = 0;
private:
    friend class ResourceLifecycle;
    void Post( uint32 event );
    void DrainSync();
    void ReleaseMaterials( int flags );
    void ReleaseTargets( bool managed );
    bool RestoreTargetsAndSync();
    void RestoreMaterials();
    std::atomic<ThreadId_t> m_owner{ ThreadGetCurrentId() };
    ResourceLifecycle m_resources;
    bool m_resizing = false, m_resizeRetry = false;
};
}
