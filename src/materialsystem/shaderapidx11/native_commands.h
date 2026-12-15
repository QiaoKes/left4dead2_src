#pragma once
#include <array>
#include <cstring>
#include "shaderapi/ishaderapi.h"
#include "shaderapi/commandbuffer.h"

struct ID3D11DeviceContext;
namespace DX11
{
void ReleaseExtraConstants( ID3D11DeviceContext *context );

// b1, per stage. Four scalar bool registers occupy one int4.
struct ExtraRegisters
{
    int integers[16][4]{};
    int booleans[16]{};

    bool Write( bool scalar, int first, const int *values, int count, int limit )
    {
        if ( first < 0 || count < 0 || count > 16 || first > 16 - count ||
             count > limit || first > limit - count || ( count && !values ) ) return false;
        if ( !count ) return true;
        if ( scalar ) std::memcpy( booleans + first, values, count * sizeof( int ) );
        else std::memcpy( integers + first, values, count * sizeof( integers[0] ) );
        return true;
    }
};
static_assert( sizeof( ExtraRegisters ) == 320 );

// The Source ABI passes trusted, END-terminated buffers without a length.
// Byte-packed x64 pointers can start at offsets that are only 4-byte aligned.
struct CommandReader
{
    const unsigned char *pc;
    template<class T> T Read()
    {
        T value;
        std::memcpy( &value, pc, sizeof value );
        pc += sizeof value;
        return value;
    }

    template<class Handler> bool Run( Handler &&handle )
    {
        static_assert( int( CBCMD_JSR ) == int( CBICMD_JSR ) && int( CBCMD_JUMP ) == int( CBICMD_JUMP )
                       && int( CBCMD_END ) == int( CBICMD_END ) );
        const unsigned char *returns[20];
        unsigned depth = 0;
        for ( unsigned budget = 1u << 20; pc && budget; --budget )
        {
            const int op = Read<int>();
            if ( op == CBCMD_END )
            {
                if ( !depth ) return true;
                pc = returns[--depth];
            }
            else if ( op == CBCMD_JUMP || op == CBCMD_JSR )
            {
                const auto *target = Read<const unsigned char *>();
                if ( op == CBCMD_JSR )
                {
                    if ( depth == 20 ) return false;
                    returns[depth++] = pc;
                }
                pc = target;
            }
            else if ( !handle( op, *this ) ) return false;
        }
        return false;
    }
};

struct Modulation
{
    bool vertex;
    std::array<float, 4> color;
};

// The stream always contains the material tint and scale for those opcodes,
// even when fullbright overrides their effect. Identity carries neither.
template<class ToLinear>
Modulation ReadModulation( int op, CommandReader &s, const Vector4D &src, bool fullbright, ToLinear toLinear )
{
    const bool vertex = op == CBICMD_SETMODULATIONVERTEXSHADERDYNAMICSTATE ||
                        op == CBICMD_SETMODULATIONVERTEXSHADERDYNAMICSTATE_LINEARSCALE;
    const bool linear = op == CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARCOLORSPACE ||
                        op == CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARCOLORSPACE_LINEARSCALE;
    const bool scaleInW = op == CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARSCALE_SCALEINW;
    const bool scaled = scaleInW || op == CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARCOLORSPACE_LINEARSCALE ||
                        op == CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_LINEARSCALE ||
                        op == CBICMD_SETMODULATIONVERTEXSHADERDYNAMICSTATE_LINEARSCALE;

    std::array<float, 4> color{ 1.f, 1.f, 1.f, src.w };
    if ( op != CBICMD_SETMODULATIONPIXELSHADERDYNAMICSTATE_IDENTITY )
    {
        const auto tint = s.Read<std::array<float, 3>>();
        const float scale = scaled ? s.Read<float>() : 1.f;
        if ( scaleInW ) color[3] = scale;
        if ( !fullbright )
            for ( int i = 0; i < 3; ++i )
            {
                const float value = src[i] * tint[i];
                color[i] = ( linear && !( value > 1.f ) ? toLinear( value ) : value ) * scale;
            }
    }
    return { vertex, color };
}

struct CommandFog
{
    MaterialFogMode_t mode = MATERIAL_FOG_NONE;
    unsigned char color[3]{};
    float start = -1, end = -1, waterStart = -1, waterEnd = -1, z = 0, density = 0;
    int delayed = -1;
    Vector4D tone{ 1, 1, 1, 1 };
};
}
