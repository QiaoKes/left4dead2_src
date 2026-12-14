#pragma once

class KeyValues;
struct MaterialAdapterInfo_t;
struct HardwareCaps_t;

namespace DX11
{
// The caller owns the loaded dxsupport.cfg tree. A null root disables overrides.
void ApplyAdapterLevels( KeyValues *root, MaterialAdapterInfo_t &info );
void ApplyHardwareOverrides( KeyValues *root, HardwareCaps_t &caps, int level );
}
