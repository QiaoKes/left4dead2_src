#pragma once

#include <cstddef>

namespace DX11
{
struct SM5Bytecode
{
    const void *data = nullptr;
    std::size_t size = 0;
    bool vertexColor = false; // VS input signature contains COLOR0
};

// Indices are the two original GetIndex() results. Never infer a shader
// from the material or substitute a nearby combination on a miss.
SM5Bytecode FindSM5( bool vertex, const char *program, int staticIndex, int dynamicIndex );
}
