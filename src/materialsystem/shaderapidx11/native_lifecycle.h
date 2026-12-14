#pragma once
#include <atomic>
#include "materialsystem/imaterialsystem.h"
#include "shaderapi/ishaderutil.h"

namespace DX11
{
// A failed replacement must not turn the next CMaterialSystem::SetMode into
// a first start. The outer layer performs its own texture downloads on first start.
class ModeTransition
{
public:
    bool UsingGraphics() const { return m_started; }
    bool PendingRestore() const { return m_restore; }
    bool Busy() const { return m_busy; }

    template<class Host, class Open> bool Apply( Host &host, bool releaseExisting, Open open )
    {
        if ( m_busy ) return false;
        m_busy = true;
        const bool ok = Replace( host, releaseExisting, open );
        m_busy = false;
        return ok;
    }
private:
    template<class Host, class Open> bool Replace( Host &host, bool releaseExisting, Open &open )
    {
        if ( !m_restore && releaseExisting )
        {
            if ( !host.ReleaseForReplacement() ) return false;
            m_restore = true;
        }
        if ( m_restore && !host.CanReplaceDevice() ) return false;
        host.CloseDevice();
        if ( !open() ) return false;
        if ( !host.StartDevice() || ( m_restore && !host.RestoreAfterReplacement() ) )
        {
            host.CloseDevice();
            return false;
        }
        m_started = true;
        m_restore = false;
        return true;
    }
    bool m_started = false, m_restore = false, m_busy = false;
};

inline ImageFormat WindowFormat( ImageFormat format )
{
    // 491f7e1 colorformatdx8.cpp:570. The native flip chain supports BGRA8.
    switch ( format )
    {
    case IMAGE_FORMAT_RGBA8888: case IMAGE_FORMAT_ABGR8888: case IMAGE_FORMAT_ARGB8888:
    case IMAGE_FORMAT_BGRA8888: case IMAGE_FORMAT_BGRA4444: case IMAGE_FORMAT_BGRA5551:
        return IMAGE_FORMAT_BGRA8888;
    case IMAGE_FORMAT_RGB888: case IMAGE_FORMAT_BGR888: case IMAGE_FORMAT_RGB888_BLUESCREEN:
    case IMAGE_FORMAT_BGRX8888: case IMAGE_FORMAT_RGB565: case IMAGE_FORMAT_BGR565: case IMAGE_FORMAT_BGRX5551:
        return IMAGE_FORMAT_BGRX8888;
    default: return IMAGE_FORMAT_UNKNOWN;
    }
}

// Minimize and other-app notifications may overlap. Only the first condition
// releases objects, and only the last one clearing permits recovery.
class DeviceSuspension
{
public:
    bool Active() const { return m_suspended.load(); }
    void Shutdown() { m_suspended = false; m_replace = m_checking = false; }
    template<class Host> void Check( Host &host, bool minimized, bool otherApp, bool removed, bool queued )
    {
        if ( m_checking ) return;
        m_checking = true;
        m_replace |= removed;
        if ( !m_suspended && ( minimized || otherApp || m_replace ) )
        {
            m_suspended = true;
            host.Suspend( m_replace || !queued );
        }
        if ( m_suspended && !minimized && !otherApp && host.CanResume() )
        {
            // Restore callbacks must see an active device when downloading textures.
            m_suspended = false;
            if ( host.Resume( m_replace ) ) m_replace = false;
            else m_suspended = true;
        }
        m_checking = false;
    }
private:
    std::atomic<bool> m_suspended{ false };
    bool m_replace = false, m_checking = false;
};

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
    void Shutdown()
    {
        m_depth = 0;
        m_queued = 0;
        m_released = false;
        m_managed = false;
    }
    bool Deactivated() const { return m_depth != 0; }
    bool Released() const { return m_released.load(); }
    bool FullyReleased() const { return Released() && m_managed; }
    bool CanResume() const { return !m_queued && m_depth == 1 && Released(); }
    bool CanResize() const { return CanResume() && m_managed; }
    template<class Complete> bool CompleteManagedRelease( Complete complete )
    {
        if ( !CanResume() ) return false;
        if ( !m_managed ) m_managed = complete();
        return m_managed;
    }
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
