#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "../../src/materialsystem/shaderapidx11/native_lifecycle.h"

namespace
{
struct SuspensionProbe
{
    DX11::DeviceSuspension state;
    std::string calls;
    bool owner = true, success = true;
    void Suspend( bool managed ) { calls += managed ? "full " : "partial "; }
    bool CanResume() const { return owner; }
    bool Resume( bool replace )
    {
        EXPECT_FALSE( state.Active() );
        calls += replace ? "replace " : "resume ";
        return success;
    }
};

TEST( NativeSuspension, MinimizeAndOtherAppShareOneRelease )
{
    SuspensionProbe p;
    p.state.Check( p, true, false, false, true );
    p.state.Check( p, true, true, false, true );
    p.state.Check( p, false, true, false, false );
    EXPECT_TRUE( p.state.Active() );
    EXPECT_EQ( "partial ", p.calls );
    p.state.Check( p, false, false, false, false );
    EXPECT_FALSE( p.state.Active() );
    EXPECT_EQ( "partial resume ", p.calls );
}

TEST( NativeSuspension, RemovalWaitsForOwnerAndRetriesWithoutReleasingTwice )
{
    SuspensionProbe p;
    p.owner = false;
    p.state.Check( p, false, false, true, true );
    EXPECT_EQ( "full ", p.calls );
    p.owner = true;
    p.success = false;
    p.state.Check( p, false, false, false, false );
    EXPECT_TRUE( p.state.Active() );
    p.success = true;
    p.state.Check( p, false, false, false, false );
    EXPECT_FALSE( p.state.Active() );
    EXPECT_EQ( "full replace replace ", p.calls );
}

TEST( NativeSuspension, DeviceRemovedWhileMinimizedReplacesOnlyWhenVisible )
{
    SuspensionProbe p;
    p.state.Check( p, true, false, false, false );
    p.state.Check( p, true, false, true, false );
    EXPECT_EQ( "full ", p.calls );
    p.state.Check( p, false, false, false, false );
    EXPECT_EQ( "full replace ", p.calls );
}

struct ModeProbe
{
    DX11::ModeTransition transition;
    std::string calls;
    bool ready = true, start = true, restore = true;
    bool ReleaseForReplacement() { calls += "release "; return true; }
    bool CanReplaceDevice() const { return ready; }
    void CloseDevice() { calls += "close "; }
    bool StartDevice() { calls += "start "; return start; }
    bool RestoreAfterReplacement() { calls += "restore "; return restore; }
    bool Apply( bool existing, bool open = true )
    {
        return transition.Apply( *this, existing, [&] {
            EXPECT_TRUE( transition.Busy() );
            EXPECT_FALSE( transition.Apply( *this, false, [] { return true; } ) );
            calls += "open ";
            return open;
        } );
    }
};

TEST( NativeMode, FirstStartAndFailedFirstStartDoNotRestoreMaterials )
{
    ModeProbe p;
    p.start = false;
    EXPECT_FALSE( p.Apply( false ) );
    EXPECT_FALSE( p.transition.UsingGraphics() );
    EXPECT_FALSE( p.transition.PendingRestore() );
    EXPECT_EQ( "close open start close ", p.calls );
    p.calls.clear();
    p.start = true;
    EXPECT_TRUE( p.Apply( false ) );
    EXPECT_TRUE( p.transition.UsingGraphics() );
    EXPECT_EQ( "close open start ", p.calls );
}

TEST( NativeMode, ReplacementRetainsOneRestoreAcrossFailedOpenAndInit )
{
    ModeProbe p;
    ASSERT_TRUE( p.Apply( false ) );
    p.calls.clear();
    EXPECT_FALSE( p.Apply( true, false ) );
    EXPECT_TRUE( p.transition.UsingGraphics() );
    EXPECT_TRUE( p.transition.PendingRestore() );
    p.start = false;
    EXPECT_FALSE( p.Apply( false ) );
    p.start = true;
    EXPECT_TRUE( p.Apply( false ) );
    EXPECT_FALSE( p.transition.PendingRestore() );
    EXPECT_EQ( "release close open close open start close close open start restore ", p.calls );
}

TEST( NativeMode, ManagerReleaseWaitsForOutstandingUsersBeforeClosing )
{
    ModeProbe p;
    p.ready = false;
    EXPECT_FALSE( p.Apply( true ) );
    EXPECT_EQ( "release ", p.calls );
    p.ready = true;
    p.restore = false;
    EXPECT_FALSE( p.Apply( true ) );
    EXPECT_TRUE( p.transition.PendingRestore() );
    p.restore = true;
    EXPECT_TRUE( p.Apply( true ) );
    EXPECT_EQ( "release close open start restore close close open start restore ", p.calls );
}

TEST( NativeMode, WindowFormatKeepsDestinationAlphaPolicy )
{
    EXPECT_EQ( IMAGE_FORMAT_BGRA8888, DX11::WindowFormat( IMAGE_FORMAT_RGBA8888 ) );
    EXPECT_EQ( IMAGE_FORMAT_BGRA8888, DX11::WindowFormat( IMAGE_FORMAT_BGRA4444 ) );
    EXPECT_EQ( IMAGE_FORMAT_BGRX8888, DX11::WindowFormat( IMAGE_FORMAT_BGRX8888 ) );
    EXPECT_EQ( IMAGE_FORMAT_BGRX8888, DX11::WindowFormat( IMAGE_FORMAT_RGB888_BLUESCREEN ) );
    EXPECT_EQ( IMAGE_FORMAT_UNKNOWN, DX11::WindowFormat( IMAGE_FORMAT_DXT5 ) );
}

struct LifecycleProbe
{
    DX11::ResourceLifecycle resources;
    bool owner = true, targetsAvailable = true;
    std::string calls;
    std::vector<uint32> events;
    bool OnOwnerThread() const { return owner; }
    void Post( uint32 event ) { events.push_back( event ); }
    void DrainSync() { EXPECT_TRUE( resources.Deactivated() ); calls += "drain "; }
    void ReleaseMaterials( int flags )
    {
        EXPECT_FALSE( resources.Released() );
        EXPECT_TRUE( flags == 0 || flags == MATERIAL_RESTORE_RELEASE_MANAGED_RESOURCES );
        calls += flags ? "full " : "partial ";
    }
    void ReleaseBuffers() { calls += "buffers- "; }
    void ReleaseTargets( bool managed ) { calls += managed ? "targets- " : "keep-managed "; }
    void ResetState() { EXPECT_FALSE( resources.Deactivated() ); calls += "reset "; }
    bool RestoreTargetsAndSync() { calls += "targets+ "; return targetsAvailable; }
    void RestoreBuffers() { calls += "buffers+ "; }
    void RestoreMaterials() { EXPECT_FALSE( resources.Deactivated() ); calls += "materials+ "; }
};

TEST( NativeLifecycle, NestedReleaseKeepsFirstPolicyAndRestoresAtZero )
{
    LifecycleProbe p;
    EXPECT_FALSE( p.resources.Acquire( p ) );
    p.resources.Release( p, false );
    p.resources.Release( p, true );
    EXPECT_TRUE( p.resources.Released() );
    EXPECT_FALSE( p.resources.FullyReleased() );
    EXPECT_FALSE( p.resources.Acquire( p ) );
    EXPECT_TRUE( p.resources.Deactivated() );
    EXPECT_TRUE( p.resources.Acquire( p ) );
    EXPECT_FALSE( p.resources.Released() );
    EXPECT_FALSE( p.resources.Acquire( p ) );
    EXPECT_EQ( "drain partial buffers- keep-managed targets+ buffers+ materials+ ", p.calls );
}

TEST( NativeLifecycle, ForeignThreadPostsExistingEventsInOrder )
{
    LifecycleProbe p;
    p.owner = false;
    p.resources.Release( p, true );
    EXPECT_FALSE( p.resources.Acquire( p, true, true ) );
    EXPECT_TRUE( p.calls.empty() );
    EXPECT_FALSE( p.resources.Released() );
    EXPECT_FALSE( p.resources.Deactivated() );
    const std::vector<uint32> expected{ SHADER_THREAD_RELEASE_RESOURCES,
        SHADER_THREAD_RESET_RENDER_STATE, SHADER_THREAD_ACQUIRE_RESOURCES };
    EXPECT_EQ( expected, p.events );
}

TEST( NativeLifecycle, QueuedNestedReleaseCannotEraseCompletedRelease )
{
    LifecycleProbe p;
    p.resources.Release( p, true );
    EXPECT_TRUE( p.resources.CanResize() );
    p.owner = false;
    p.resources.Release( p, true );
    EXPECT_FALSE( p.resources.CanResize() );
    p.owner = true;
    p.resources.DispatchRelease( p );
    EXPECT_FALSE( p.resources.PendingRelease() );
    EXPECT_FALSE( p.resources.CanResize() );
    EXPECT_FALSE( p.resources.Acquire( p ) );
    EXPECT_TRUE( p.resources.CanResize() );
    EXPECT_TRUE( p.resources.Acquire( p ) );
    EXPECT_EQ( "drain full buffers- targets- targets+ buffers+ materials+ ", p.calls );
}

TEST( NativeLifecycle, Win32KeyValuesUseFrozenAspectAndHeightThresholds )
{
    using DX11::DisplayConditions;
    EXPECT_FALSE( DisplayConditions::ForSize( 1151, 720 ).wide );
    EXPECT_TRUE( DisplayConditions::ForSize( 1152, 720 ).wide );
    EXPECT_TRUE( DisplayConditions::ForSize( 15999, 10000 ).wide );
    EXPECT_FALSE( DisplayConditions::ForSize( 1280, 719 ).highDefinition );
    EXPECT_TRUE( DisplayConditions::ForSize( 960, 720 ).highDefinition );
    EXPECT_FALSE( DisplayConditions::ForSize( 0, 0 ).wide );
}

TEST( NativeLifecycle, PartialReleaseCompletesOnlyRemainingManagedWorkOnce )
{
    LifecycleProbe p;
    int completions = 0;
    auto complete = [&] { ++completions; return true; };
    EXPECT_FALSE( p.resources.CompleteManagedRelease( complete ) );
    p.resources.Release( p, false );
    EXPECT_FALSE( p.resources.CompleteManagedRelease( [] { return false; } ) );
    EXPECT_FALSE( p.resources.CanResize() );
    EXPECT_TRUE( p.resources.CompleteManagedRelease( complete ) );
    EXPECT_TRUE( p.resources.CompleteManagedRelease( complete ) );
    EXPECT_TRUE( p.resources.CanResize() );
    EXPECT_EQ( 1, completions );
    EXPECT_TRUE( p.resources.Acquire( p ) );
    EXPECT_EQ( "drain partial buffers- keep-managed targets+ buffers+ materials+ ", p.calls );
}

TEST( NativeLifecycle, ForcedResetStopsBeforeMaterialsWhenTargetsFail )
{
    LifecycleProbe p;
    p.resources.Release( p, true );
    p.resources.Release( p, true );
    p.targetsAvailable = false;
    EXPECT_FALSE( p.resources.Acquire( p, true, true ) );
    EXPECT_TRUE( p.resources.Deactivated() );
    EXPECT_TRUE( p.resources.FullyReleased() );
    EXPECT_EQ( "drain full buffers- targets- reset targets+ ", p.calls );
    p.calls.clear();
    p.targetsAvailable = true;
    EXPECT_TRUE( p.resources.Acquire( p ) );
    EXPECT_EQ( "targets+ buffers+ materials+ ", p.calls );
}
}
