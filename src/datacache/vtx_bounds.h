#pragma once

namespace VtxBounds
{
// Relative offsets can point backwards. Check in wide arithmetic before
// forming a pointer, including when count * stride would overflow an int.
constexpr bool Array( int size, int base, int offset, int count, int stride )
{
    const long long start = static_cast<long long>( base ) + offset;
    return base >= 0 && base <= size && start >= 0 && start <= size &&
        stride > 0 && count >= 0 && count <= ( size - start ) / stride;
}

constexpr bool Group( int vertices, int indices, int strips )
{
    return vertices > 0 && vertices <= 65536 && indices > 0 && strips > 0;
}
}
