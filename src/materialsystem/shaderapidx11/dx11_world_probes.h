#pragma once
#include "shaderapi/iworldprobe.h"
#include <cstring>

namespace DX11
{
// Immediate DX11 only. Cache positive and negative queries, never GPU handles.
// Exact position comparison prevents an alias at a wall from leaking a probe.
class WorldProbes final : public IWorldProbe
{
    struct Entry
    {
        float position[3];
        ITexture *texture;
        bool valid;
    };
    Entry entries[1024]{};
    const void *owner = nullptr;
    Lookup lookup = nullptr;

public:
    void SetWorld(const void *map, Lookup query) override
    {
        owner = map;
        lookup = query;
        std::memset(entries, 0, sizeof(entries));
    }
    void ClearWorld(const void *map) override
    {
        if (map == owner) SetWorld(nullptr, nullptr);
    }
    bool Active() const { return owner && lookup; }
    ITexture *Find(const float *point, bool &miss)
    {
        miss = false;
        if (!Active()) return nullptr;
        unsigned key = 2166136261u;
        for (unsigned i = 0; i < 3 * sizeof(float); ++i)
            key = (key ^ reinterpret_cast<const unsigned char *>(point)[i]) * 16777619u;
        auto &entry = entries[key % 1024];
        if (!entry.valid || std::memcmp(point, entry.position, sizeof(entry.position)))
        {
            miss = true;
            std::memcpy(entry.position, point, sizeof(entry.position));
            entry.texture = lookup(owner, point);
            entry.valid = true;
        }
        return entry.texture;
    }
};

// The world builder triangulates a convex face as a fan. Never include
// unreferenced vertices from another surface in the same static buffer.
inline unsigned FanEnd(const unsigned short *indices, unsigned start, unsigned count)
{
    unsigned end = start + 3;
    while (end + 3 <= count && indices[end] == indices[start] && indices[end+1] == indices[end-1])
        end += 3;
    return end;
}
}
