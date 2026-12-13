#pragma once
#include "materialsystem/imaterial.h"
#include "tier1/strtools.h"

namespace DX11
{
// DecalModulate uses the immediate unlit stream. Both the BSP and displacement
// batchers skip unknown formats before they ever request a dynamic mesh.
inline VertexFormat_t DecalVertexFormat( const char *shader )
{
    if ( V_stricmp( shader, "DecalModulate_dx9" ) && V_stricmp( shader, "DecalModulate" ) )
        return VERTEX_FORMAT_UNKNOWN;
    return VERTEX_POSITION | VERTEX_COLOR | VERTEX_TEXCOORD_SIZE( 0, 2 );
}
}
