#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>
#include <iterator>
#include "native_sm5.h"

namespace DX11
{
namespace
{
struct Variant
{
    bool vertex;
    const char *program;
    int staticIndex, dynamicIndex;
    SM5Bytecode code;
};
#include "native_sm5_table.h"
}

SM5Bytecode FindSM5( bool vertex, const char *program, int staticIndex, int dynamicIndex )
{
    if ( !program || staticIndex < 0 || dynamicIndex < 0 ) return {};
    // Sorted once by the offline generator. Program keys are ASCII.
    std::size_t first = 0, end = std::size( kVariants );
    while ( first < end )
    {
        const auto mid = first + ( end - first ) / 2;
        const auto &variant = kVariants[mid];
        int order = int( vertex ) - int( variant.vertex );
        if ( !order ) order = _stricmp( program, variant.program );
        if ( !order ) order = staticIndex - variant.staticIndex;
        if ( !order ) order = dynamicIndex - variant.dynamicIndex;
        if ( !order ) return variant.code;
        if ( order < 0 ) end = mid;
        else first = mid + 1;
    }
    return {};
}
}
