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

TEST( NativeCommands, OrdinaryFlashlightConsumesUberlightBlockBeforeShaderIndex )
{
    // 491f7e1 vertexlitgeneric_dx9_helper.cpp:1231-1253 emits both blocks
    // for a regular PC flashlight whenever DXLevel > 92.
    static_assert( CBCMD_SET_PIXEL_SHADER_UBERLIGHT_STATE == 15 );
    const int commands[]{
        CBCMD_SET_PIXEL_SHADER_FLASHLIGHT_STATE, 7, 8, 6, 28, 22, 23, 2, 31, 24, 1, 0,
        CBCMD_SET_PIXEL_SHADER_UBERLIGHT_STATE, 33, 34, 35, 36, 37, 38,
        CBCMD_SET_PSHINDEX, 12, CBCMD_END
    };
    DX11::CommandReader reader{ reinterpret_cast<const unsigned char *>( commands ) };
    DX11::UberlightConstants cached{};
    int writes = 0, index = -1;
    ASSERT_TRUE( reader.Run( [&]( int op, DX11::CommandReader &stream ) {
        if ( op == CBCMD_SET_PIXEL_SHADER_FLASHLIGHT_STATE )
        {
            const auto slots = stream.Read<DX11::PixelFlashlightCommand>();
            EXPECT_EQ( slots.lightSampler, 7 );
            EXPECT_EQ( slots.depthSampler, 8 );
            EXPECT_EQ( slots.noiseSampler, 6 );
            EXPECT_EQ( slots.color, 28 );
            EXPECT_EQ( slots.attenuation, 22 );
            EXPECT_EQ( slots.origin, 23 );
            EXPECT_EQ( slots.depthTweak, 2 );
            EXPECT_EQ( slots.screenScale, 31 );
            EXPECT_EQ( slots.worldToTexture, 24 );
            EXPECT_EQ( slots.noLambert, 1 );
            EXPECT_EQ( slots.singlePass, 0 );
        }
        else if ( op == CBCMD_SET_PIXEL_SHADER_UBERLIGHT_STATE )
        {
            cached.Upload( stream, [&]( int reg, const float *values, int count ) {
                EXPECT_EQ( reg, 33 + writes );
                EXPECT_EQ( count, writes == 5 ? 4 : 1 );
                for ( int i = 0; i < count * 4; ++i ) EXPECT_EQ( values[i], 0.f );
                ++writes;
            } );
        }
        else if ( op == CBCMD_SET_PSHINDEX ) index = stream.Read<int>();
        else return false;
        return true;
    } ) );
    EXPECT_EQ( writes, 6 );
    EXPECT_EQ( index, 12 );
    EXPECT_EQ( reader.pc, reinterpret_cast<const unsigned char *>( commands ) + sizeof commands );
}

TEST( NativeCommands, UberlightUsesEncodedRegistersAndAllFourMatrixRows )
{
    DX11::UberlightConstants cached{};
    UberlightState_t light;
    light.m_fShearx = 2.f;
    light.m_fSheary = -3.f;
    light.m_fRoundness = 0.5f;
    float matrix[16];
    for ( int i = 0; i < 16; ++i ) matrix[i] = float( i + 1 );
    cached.Update( light, matrix );
    matrix[15] = 0.f;
    const int registers[]{ 48, 39, 57, 42, 43, 50 };
    float output[64][4]{};
    DX11::CommandReader stream{ reinterpret_cast<const unsigned char *>( registers ) };
    cached.Upload( stream, [&]( int reg, const float *values, int count ) {
        ASSERT_GE( reg, 0 );
        ASSERT_LE( reg + count, 64 );
        std::memcpy( output[reg], values, count * sizeof output[0] );
    } );
    EXPECT_FLOAT_EQ( output[48][1], 8.f );
    EXPECT_FLOAT_EQ( output[39][2], 750.f );
    EXPECT_FLOAT_EQ( output[57][1], 0.5f );
    EXPECT_FLOAT_EQ( output[57][2], 0.01f );
    EXPECT_FLOAT_EQ( output[42][0], 2.f );
    EXPECT_FLOAT_EQ( output[42][1], -3.f );
    EXPECT_FLOAT_EQ( output[42][2], 4.f );
    EXPECT_FLOAT_EQ( output[42][3], -0.25f );
    EXPECT_FLOAT_EQ( output[43][3], 0.35f );
    for ( int i = 0; i < 16; ++i ) EXPECT_FLOAT_EQ( output[50 + i / 4][i % 4], float( i + 1 ) );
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
