#pragma once

namespace StudioDecal
{
// 0xff marks an unassigned mesh. Preserve the existing < 255 limit
// across all LODs without overflowing the count before the limit check.
constexpr int MeshSlots( int perLod, int lods )
{
    if ( perLod <= 0 || lods <= 0 ) return 0;
    return perLod > 254 / lods ? 255 : perLod * lods;
}

// A group maps vertices to unsigned short mesh-local indices. The
// projection array spans multiple meshes and has full-width offsets.
constexpr bool ValidMeshVertices( int count )
{
    return count >= 0 && count <= 65536;
}

constexpr bool ValidProjectionIndex( int offset, int local, int count, int total )
{
    return offset >= 0 && local >= 0 && local < count && offset < total && local < total - offset;
}

constexpr bool ValidStrip( int first, int count, int groupSize )
{
    return first >= 0 && count >= 0 && first <= groupSize && count <= groupSize - first;
}

constexpr bool ValidTriangleRange( int first, int count, int total )
{
    return count % 3 == 0 && ValidStrip( first, count, total );
}

constexpr bool NeedsRetirement( int vertices, int indices )
{
    return vertices > 2048 || indices > 2048;
}

constexpr bool FitsDraw( int vertices, int indices, int maxVertices, int maxIndices )
{
    return vertices >= 3 && vertices <= maxVertices && vertices <= 0xffff &&
        indices > 0 && indices % 3 == 0 && indices <= maxIndices;
}

// The linked list uses 0xffff as its invalid index. A clipped triangle
// can append additional vertices after the mesh projection has finished.
constexpr bool CanAppend( int stored )
{
    return stored >= 0 && stored < 0xffff;
}
}
