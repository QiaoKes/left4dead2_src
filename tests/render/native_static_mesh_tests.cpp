#include <gtest/gtest.h>
#include <climits>
#include "../../src/materialsystem/shaderapidx11/native_stream.h"

namespace
{
using DX11::StreamCursor;
using DX11::ValidMeshRange;

TEST( NativeStaticMesh, WrittenCountControlsNextLock )
{
    StreamCursor cursor( 128 );
    ASSERT_TRUE( cursor.Begin( 4, 32, true, false ) );
    EXPECT_FALSE( cursor.Begin( 1, 16, true, false ) );
    EXPECT_FALSE( cursor.Finish( 5 ) );
    ASSERT_TRUE( cursor.Finish( 2 ) );
    EXPECT_EQ( cursor.End(), 64 );
    EXPECT_EQ( cursor.Remaining( 16 ), 4 );
    ASSERT_TRUE( cursor.Begin( 2, 16, true, true ) );
    EXPECT_TRUE( cursor.Finish( 1 ) );
    EXPECT_EQ( cursor.End(), 80 );
}

TEST( NativeStaticMesh, AppendNeverWrapsAndNonAppendDiscardsWhenFull )
{
    StreamCursor cursor( 12 );
    ASSERT_TRUE( cursor.Begin( 5, 2, true, false ) );
    ASSERT_TRUE( cursor.Finish( 5 ) );
    EXPECT_FALSE( cursor.Begin( 2, 2, true, true ) );
    EXPECT_EQ( cursor.End(), 10 );
    ASSERT_TRUE( cursor.Begin( 3, 4, true, false ) );
    EXPECT_EQ( cursor.End(), 0 );
    ASSERT_TRUE( cursor.Finish( 1 ) );
    cursor.Flush();
    EXPECT_FALSE( cursor.Begin( 1, 4, true, true ) );
    ASSERT_TRUE( cursor.Begin( 1, 4, true, false ) );
    EXPECT_EQ( cursor.End(), 0 );
}

TEST( NativeStaticMesh, StaticRelockDiscardsAndCastWithoutOffsetsAligns )
{
    StreamCursor cursor( 96 );
    ASSERT_TRUE( cursor.Begin( 2, 12, false, false ) );
    ASSERT_TRUE( cursor.Finish( 2 ) );
    ASSERT_TRUE( cursor.Begin( 2, 12, false, true ) );
    EXPECT_EQ( cursor.End(), 24 );
    ASSERT_TRUE( cursor.Finish( 1 ) );
    cursor.Align( 32 );
    EXPECT_EQ( cursor.End(), 64 );
    ASSERT_TRUE( cursor.Begin( 1, 32, false, false ) );
    EXPECT_EQ( cursor.End(), 0 );
}

TEST( NativeStaticMesh, RejectsOutOfBoundsRangesBeforePointerArithmetic )
{
    EXPECT_TRUE( ValidMeshRange( 65534, 1, 65535 ) );
    EXPECT_TRUE( ValidMeshRange( 65535, 0, 65535 ) );
    EXPECT_FALSE( ValidMeshRange( 65535, 1, 65535 ) );
    EXPECT_FALSE( ValidMeshRange( INT_MAX, 8, INT_MAX ) );
    EXPECT_FALSE( ValidMeshRange( -1, 1, 2 ) );
    EXPECT_FALSE( ValidMeshRange( 0, -1, 2 ) );
    StreamCursor cursor( INT_MAX );
    EXPECT_FALSE( cursor.Begin( INT_MAX, 4, true, false ) );
    EXPECT_FALSE( cursor.Begin( 1, 0, true, false ) );
    EXPECT_FALSE( cursor.Begin( 0, 16, true, false ) );
}
}
