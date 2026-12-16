#pragma once
#include "studio.h"

// Validate before Studio_VertexDataSize or publishing an entry to the model cache.
inline bool ValidVvdLayout( const vertexFileHeader_t &h, int bytes, int lod )
{
	if ( h.numLODs <= 0 || h.numLODs > MAX_NUM_LODS || lod < 0 || lod >= h.numLODs ||
		 h.vertexDataStart < (int)sizeof(h) || h.vertexDataStart > bytes ||
		 h.tangentDataStart < h.vertexDataStart || h.tangentDataStart > bytes || h.numFixups < 0 )
		return false;

	const int total = h.numLODVertexes[0];
	const int count = h.numLODVertexes[lod];
	if ( count < 0 || count > total ||
		 total > ( h.tangentDataStart - h.vertexDataStart ) / (int)sizeof(mstudiovertex_t) ||
		 total > ( bytes - h.tangentDataStart ) / (int)sizeof(Vector4D) ||
		 count >= ( INT_MAX - h.vertexDataStart ) / (int)( sizeof(mstudiovertex_t) + sizeof(Vector4D) ) )
		return false;
	if ( !h.numFixups )
		return true;
	if ( h.fixupTableStart < (int)sizeof(h) || h.fixupTableStart > h.vertexDataStart ||
		 h.numFixups > ( h.vertexDataStart - h.fixupTableStart ) / (int)sizeof(vertexFileFixup_t) )
		return false;

	const byte *table = (const byte *)&h + h.fixupTableStart;
	int remaining = count;
	for ( int i = 0; i < h.numFixups; ++i )
	{
		vertexFileFixup_t f;
		memcpy( &f, table + i * sizeof(f), sizeof(f) );
		if ( f.lod < lod )
			continue;
		if ( f.sourceVertexID < 0 || f.numVertexes < 0 || f.numVertexes > remaining ||
			 f.sourceVertexID > total - f.numVertexes )
			return false;
		remaining -= f.numVertexes;
	}
	return remaining == 0;
}
