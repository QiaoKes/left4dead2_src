#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_fault_trace.h"
#include "../../src/materialsystem/shaderapidx11/dx11_timing.h"

namespace
{
using namespace DX11;

TEST(NativeGpuTiming, NestedScopesRestoreTheParentAndKeepShadowOwnership)
{
    GpuScopes scopes;
    EXPECT_EQ( Stage::Other, scopes.Current() );
    ASSERT_TRUE( scopes.Marker( Stage::Models ) );
    ASSERT_TRUE( scopes.Marker( Stage::Particles ) );
    EXPECT_EQ( Stage::Particles, scopes.Current() );
    ASSERT_TRUE( scopes.Marker( Stage::Other ) );
    EXPECT_EQ( Stage::Models, scopes.Current() );
    ASSERT_TRUE( scopes.Marker( Stage::Other ) );

    for ( auto owner : { Stage::Water, Stage::Shadow, Stage::Reflection } )
    {
        ASSERT_TRUE( scopes.Marker( owner ) );
        ASSERT_TRUE( scopes.Marker( Stage::World ) );
        EXPECT_EQ( owner, scopes.Current() );
        ASSERT_TRUE( scopes.Marker( Stage::Other ) );
        EXPECT_EQ( owner, scopes.Current() );
        ASSERT_TRUE( scopes.Marker( Stage::Other ) );
        EXPECT_EQ( Stage::Other, scopes.Current() );
    }
}

TEST(NativeGpuTiming, MalformedOrExcessMarkersFailWithoutOverrunningTheStack)
{
    GpuScopes scopes;
    EXPECT_FALSE( scopes.Marker( Stage::Other ) );
    EXPECT_FALSE( scopes.Marker( Stage::Count ) );
    for ( auto stage : scopes.stack )
        ASSERT_TRUE( scopes.Marker( Stage::Models ) );
    EXPECT_FALSE( scopes.Marker( Stage::UI ) );
    EXPECT_EQ( Stage::Models, scopes.Current() );
}

TEST(NativeGpuTiming, AdditiveLightingHasExclusiveDrawsAndRestoresTheCurrentView)
{
    GpuScopes scopes;
    ApiTrace::Frame work;
    auto submit = [&]( unsigned triangles ) {
        work.stage = scopes.Effective();
        work.Draw( triangles );
    };
    ASSERT_TRUE( scopes.Marker( Stage::Models ) );
    submit( 3 );
    scopes.flashlight = true;
    submit( 7 );
    for ( auto owner : { Stage::Shadow, Stage::Water, Stage::Reflection } )
    {
        ASSERT_TRUE( scopes.Marker( owner ) );
        ASSERT_TRUE( scopes.Marker( Stage::World ) );
        EXPECT_EQ( owner, scopes.Effective() );
        submit( 11 );
        ASSERT_TRUE( scopes.Marker( Stage::Other ) );
        ASSERT_TRUE( scopes.Marker( Stage::Other ) );
        EXPECT_EQ( Stage::Flashlight, scopes.Effective() );
    }
    scopes.flashlight = false;
    submit( 2 );
    EXPECT_EQ( 1u, work.stages[unsigned( Stage::Flashlight )].draws );
    EXPECT_EQ( 7u, work.stages[unsigned( Stage::Flashlight )].triangles );
    EXPECT_EQ( 11u, work.stages[unsigned( Stage::Shadow )].triangles );
    EXPECT_EQ( 5u, work.stages[unsigned( Stage::Models )].triangles );
}

TEST(NativeGpuTiming, DisjointFailedAndIncompleteQueriesAreNotZeroCostFrames)
{
    EXPECT_STREQ( "invalid", GpuIntervals::ClockError( false, false, 1, 2 ) );
    EXPECT_STREQ( "invalid", GpuIntervals::ClockError( true, false, 0, 2 ) );
    EXPECT_STREQ( "invalid", GpuIntervals::ClockError( true, false, 1, 1 ) );
    EXPECT_STREQ( "disjoint", GpuIntervals::ClockError( true, true, 1, 2 ) );
    EXPECT_EQ( nullptr, GpuIntervals::ClockError( true, false, 1, 2 ) );
}

TEST(NativeGpuTiming, EmptyLightPassDoesNotIssueATimestampAndDrawsShareOne)
{
    ApiTrace::Frame work;
    static unsigned issued;
    issued = 0;
    auto stamp = [] { ++issued; };
    work.SelectStage( Stage::Flashlight, stamp );
    work.SelectStage( Stage::Models );
    work.Draw( 3 );
    EXPECT_EQ( 0u, issued );
    work.SelectStage( Stage::Flashlight, stamp );
    work.Draw( 5 );
    work.Draw( 7 );
    EXPECT_EQ( 1u, issued );
    EXPECT_EQ( 12u, work.stages[unsigned( Stage::Flashlight )].triangles );
}

TEST(NativeGpuTiming, MultipleProducersDoNotOverwriteOneAnotherAtPresent)
{
    PerfDetail::Decisions counts;
    EXPECT_EQ( -1, counts.hostFrame );
    counts.HostMarker( 21 );
    counts.HostMarker( 21 );
    EXPECT_EQ( 21, counts.hostFrame );
    counts.HostMarker( 22 );
    counts.HostMarker( 23 );
    EXPECT_EQ( -2, counts.hostFrame );
    counts = {};
    EXPECT_EQ( -1, counts.hostFrame );
}

TEST(NativeGpuTiming, ExclusiveIntervalsAccumulateAcrossViewsAndRejectReversedTicks)
{
    GpuIntervals result;
    constexpr std::uint64_t start = 1ull << 55;
    ASSERT_TRUE( result.Add( Stage::World, start, start + 10 ) );
    ASSERT_TRUE( result.Add( Stage::Models, start + 10, start + 14 ) );
    ASSERT_TRUE( result.Add( Stage::World, start + 14, start + 19 ) );
    ASSERT_TRUE( result.Add( Stage::Resolve, start + 19, start + 19 ) );
    EXPECT_FALSE( result.Add( Stage::Resolve, start + 19, start + 18 ) );
    EXPECT_FALSE( result.Add( Stage::Count, start, start + 19 ) );
    EXPECT_EQ( 15u, result.ticks[unsigned( Stage::World )] );
    EXPECT_EQ( 4u, result.ticks[unsigned( Stage::Models )] );
    EXPECT_EQ( 19u, result.total );
}
}

TEST( NativeGpuTiming, ActualArgumentsAndBoundedFailureHistory )
{
    DX11::ApiTrace::Signature signature;
    signature.Record( 0 );
    signature.Record( 0 );
    signature.Record( 4 );
    signature.Record( 0 );
    EXPECT_EQ( 4u, signature.calls );
    EXPECT_EQ( 1u, signature.same );
    DX11::ApiTrace::Frame f;
    f.stage = PerfTrace::GpuStage::Reflection;
    f.Draw( 100 );
    f.Draw( 3 );
    EXPECT_EQ( 103u, f.stages[unsigned( f.stage )].triangles );
    EXPECT_EQ( 2u, f.stages[unsigned( f.stage )].draws );
    DX11::FaultTrace::History<2> h;
    DX11::FaultTrace::Draw draw{};
    for ( unsigned i = 1; i <= 3; ++i ) { draw.frame = i; h.Push( draw ); }
    unsigned sequence = 0;
    h.Visit( [&]( const auto &entry ) { sequence = sequence * 10 + entry.frame; } );
    EXPECT_EQ( 23u, sequence );
    char token[6]{};
    DX11::FaultTrace::Copy( token, "a b=cd" );
    EXPECT_STREQ( "a_b_c", token );
}

TEST( NativeGpuTiming, DeviceFailureReportPreservesSubmissionWithoutGpu )
{
    FILE *out = nullptr;
    ASSERT_EQ( 0, tmpfile_s( &out ) );
    DX11::FaultTrace::History<2> history;
    DX11::FaultTrace::Draw draw{};
    draw.texture = 9876543210ull;
    draw.bones = 77;
    draw.psStatic = 9;
    draw.ps = 3;
    DX11::FaultTrace::Copy( draw.material, "test material" );
    history.Push( draw );
    DX11::FaultTrace::Write( out, 33, DXGI_ERROR_DEVICE_REMOVED, {}, history );
    rewind( out );
    char text[1024]{};
    const size_t bytes = fread( text, 1, sizeof text - 1, out );
    fclose( out );
    ASSERT_GT( bytes, 0u );
    EXPECT_NE( nullptr, strstr( text, "PERF_FAULT frame=33" ) );
    EXPECT_NE( nullptr, strstr( text, "material=test_material" ) );
    EXPECT_NE( nullptr, strstr( text, "texture=9876543210" ) );
    EXPECT_NE( nullptr, strstr( text, "ps_static=9 bones=77" ) );
}
