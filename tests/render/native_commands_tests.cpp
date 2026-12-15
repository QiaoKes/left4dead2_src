#include <gtest/gtest.h>
#include "../../src/materialsystem/shaderapidx11/native_commands.h"

namespace
{
TEST( NativeCommands, PackedCallJumpAndReturnUsePointerWidth )
{
    const int end[]{ CBCMD_SET_VSHINDEX, 11, CBCMD_END };
    unsigned char jump[sizeof( int ) + sizeof( void * )]{};
    unsigned char call[sizeof jump + sizeof end]{};
    auto emit = []( unsigned char *buffer, int op, const void *target ) {
        std::memcpy( buffer, &op, sizeof op );
        std::memcpy( buffer + sizeof op, &target, sizeof target );
    };
    emit( jump, CBCMD_JUMP, end );
    emit( call, CBCMD_JSR, jump );
    const int tail[]{ CBCMD_SET_PSHINDEX, 19, CBCMD_END };
    std::memcpy( call + sizeof jump, tail, sizeof tail );
    int step = 0;
    DX11::CommandReader reader{ call };
    EXPECT_TRUE( reader.Run( [&]( int op, DX11::CommandReader &stream ) {
        EXPECT_EQ( op, step ? CBCMD_SET_PSHINDEX : CBCMD_SET_VSHINDEX );
        EXPECT_EQ( stream.Read<int>(), step ? 19 : 11 );
        ++step;
        return true;
    } ) );
    EXPECT_EQ( step, 2 );
}

TEST( NativeCommands, RejectsRecursiveSubroutineAndUnknownCommand )
{
    unsigned char recursive[sizeof( int ) + sizeof( void * )]{};
    const auto *target = recursive;
    const int op = CBICMD_JSR;
    std::memcpy( recursive, &op, sizeof op );
    std::memcpy( recursive + sizeof op, &target, sizeof target );
    auto reject = []( int, DX11::CommandReader & ) { return false; };
    EXPECT_FALSE( DX11::CommandReader{ recursive }.Run( reject ) );
    const int invalid = -1;
    EXPECT_FALSE( DX11::CommandReader{ reinterpret_cast<const unsigned char *>( &invalid ) }.Run( reject ) );
}

TEST( NativeCommands, BoolAndIntegerRegistersAreIndependent )
{
    DX11::ExtraRegisters regs;
    const int data[]{ 3, 4, 5, 6 };
    ASSERT_TRUE( regs.Write( false, 15, data, 1, 16 ) );
    ASSERT_TRUE( regs.Write( true, 12, data, 4, 16 ) );
    EXPECT_FALSE( regs.Write( false, 15, data, 2, 16 ) );
    EXPECT_FALSE( regs.Write( true, 12, data, 4, 14 ) );
    EXPECT_FALSE( regs.Write( true, -1, data, 1, 16 ) );
    EXPECT_TRUE( regs.Write( false, 16, nullptr, 0, 16 ) );
    EXPECT_EQ( regs.integers[15][2], 5 );
    EXPECT_EQ( regs.booleans[15], 6 );
}

TEST( NativeCommands, ModulationConvertsBeforeScalingAndPreservesOverbrightValues )
{
    const float payload[]{ 1.f, .5f, 2.f, 3.f };
    const Vector4D src( .5f, .5f, 1.f, .75f );
    const auto *bytes = reinterpret_cast<const unsigned char *>( payload );
    DX11::CommandReader reader{ bytes };
    auto square = []( float value ) { return value * value; };
    const auto linear = DX11::ReadModulation( CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARCOLORSPACE_LINEARSCALE,
                                             reader, src, false, square );
    EXPECT_FALSE( linear.vertex );
    const std::array<float, 4> expected{ .75f, .1875f, 6.f, .75f };
    EXPECT_EQ( expected, linear.color );
    EXPECT_EQ( bytes + sizeof payload, reader.pc );
    reader.pc = bytes;
    const auto white = DX11::ReadModulation( CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARSCALE_SCALEINW,
                                            reader, src, true, square );
    const std::array<float, 4> scaledWhite{ 1.f, 1.f, 1.f, 3.f };
    EXPECT_EQ( scaledWhite, white.color );
    EXPECT_EQ( bytes + sizeof payload, reader.pc );
    const auto identity = DX11::ReadModulation( CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_IDENTITY,
                                               reader, src, false, square );
    EXPECT_EQ( src.w, identity.color[3] );
    EXPECT_EQ( bytes + sizeof payload, reader.pc );
}
}
