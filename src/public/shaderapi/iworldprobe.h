#pragma once

class ITexture;

// Optional bridge. The map owns its samples, including the texture references.
// Unregister before releasing them. No change to the Source IShaderAPI vtable.
#define WORLD_PROBE_VERSION "WorldProbe001"
class IWorldProbe
{
public:
    using Lookup = ITexture *(*)(const void *map, const float *position);
    virtual void SetWorld(const void *map, Lookup lookup) = 0;
    virtual void ClearWorld(const void *map) = 0;
};
