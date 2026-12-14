#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "../../src/materialsystem/shaderapidx11/native_lifecycle.h"

namespace
{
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
