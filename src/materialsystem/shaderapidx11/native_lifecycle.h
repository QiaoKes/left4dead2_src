#pragma once
#include <atomic>
#include "materialsystem/imaterialsystem.h"
#include "shaderapi/ishaderutil.h"

namespace DX11
{
struct DisplayConditions
{
    bool wide, highDefinition;
    static DisplayConditions ForSize( int width, int height )
    {
        return { height ? float( width ) / float( height ) >= 1.5999f : width > 0, height >= 720 };
    }
};

// Only the main device owner changes the nesting level. Other threads post
// to CMaterialSystem::OnThreadEvent, which already owns the FIFO.
class ResourceLifecycle
{
public:
    bool Deactivated() const { return m_depth != 0; }
    bool Released() const { return m_released.load(); }
    bool FullyReleased() const { return Released() && m_managed; }
    bool CanResize() const { return !m_queued && m_depth == 1 && FullyReleased(); }
    bool PendingRelease() const { return m_queued != 0; }
    template<class Host> void DispatchRelease( Host &host )
    {
        if ( m_queued ) --m_queued;
        Release( host, true );
    }

    template<class Host> void Release( Host &host, bool managed )
    {
        if ( !host.OnOwnerThread() )
        {
            ++m_queued;
            host.Post( SHADER_THREAD_RELEASE_RESOURCES );
            return;
        }
        if ( m_depth++ ) return;
        m_released = false;
        m_managed = managed;
        host.DrainSync();
        host.ReleaseMaterials( managed ? MATERIAL_RESTORE_RELEASE_MANAGED_RESOURCES : 0 );
        host.ReleaseBuffers();
        host.ReleaseTargets( managed );
        m_released = true;
    }

    template<class Host> bool Acquire( Host &host, bool reset = false, bool force = false )
    {
        if ( !host.OnOwnerThread() )
        {
            if ( reset ) host.Post( SHADER_THREAD_RESET_RENDER_STATE );
            host.Post( SHADER_THREAD_ACQUIRE_RESOURCES );
            return false;
        }
        if ( !force )
        {
            if ( !m_depth ) return false;
            if ( m_depth > 1 ) { --m_depth; return false; }
        }
        if ( !Released() ) return false;
        m_depth = 0;
        if ( reset ) host.ResetState();
        if ( !host.RestoreTargetsAndSync() )
        {
            // A retry must not release material objects a second time.
            m_depth = 1;
            return false;
        }
        m_released = false;
        host.RestoreBuffers();
        host.RestoreMaterials();
        return true;
    }
private:
    std::atomic<unsigned> m_depth{ 0 }, m_queued{ 0 };
    bool m_managed = false;
    std::atomic<bool> m_released{ false };
};
}
