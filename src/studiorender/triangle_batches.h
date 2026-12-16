#pragma once
#include <span>
#include <vector>

namespace StudioMesh
{
// Source group indices may address vertex 65535. Each dynamic batch uses
// compact local indices, retaining the original triangle and corner order.
template<class Emit>
bool BatchTriangles( std::span<const unsigned short> source, int vertexCount,
                     int maxVertices, int maxIndices, Emit emit )
{
    if ( vertexCount <= 0 || vertexCount > 65536 || source.size() % 3 || maxVertices < 3 || maxIndices < 3 )
        return false;
    if ( maxVertices > 65535 ) maxVertices = 65535;
    for ( unsigned short index : source )
        if ( index >= vertexCount ) return false;

    std::vector<int> local( vertexCount, -1 );
    std::vector<unsigned short> vertices, indices;
    auto flush = [&]() {
        if ( !emit( std::span<const unsigned short>( vertices ), std::span<const unsigned short>( indices ) ) )
            return false;
        for ( unsigned short index : vertices ) local[index] = -1;
        vertices.clear();
        indices.clear();
        return true;
    };
    for ( size_t i = 0; i < source.size(); i += 3 )
    {
        const unsigned short a = source[i], b = source[i+1], c = source[i+2];
        const int added = ( local[a] < 0 ) + ( b != a && local[b] < 0 ) +
                          ( c != a && c != b && local[c] < 0 );
        if ( int( vertices.size() ) > maxVertices - added || int( indices.size() ) > maxIndices - 3 )
            if ( !flush() ) return false;
        for ( unsigned short index : source.subspan( i, 3 ) )
        {
            if ( local[index] < 0 )
            {
                local[index] = int( vertices.size() );
                vertices.push_back( index );
            }
            indices.push_back( static_cast<unsigned short>( local[index] ) );
        }
    }
    return indices.empty() || flush();
}
}
