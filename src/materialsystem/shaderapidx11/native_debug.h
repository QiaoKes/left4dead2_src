#pragma once
#include <cstdint>

namespace DX11
{
void BeginTextureFrame( uint64_t frame );
void RecordTextureBinding( unsigned slot, int handle );
void EndTextureFrame();
void ResetTextureInfo();
}
