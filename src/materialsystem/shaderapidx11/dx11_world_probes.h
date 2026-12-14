#pragma once
#include "shaderapi/iworldprobe.h"
#include <cstring>

namespace DX11
{
// The mutable context cube and error placeholders do not identify a surface.
// A single level cannot represent the filtered response at distant LODs.
inline bool IsWorldProbe( bool cube, int levels, bool placeholder, bool error )
{
    return cube && levels > 1 && !placeholder && !error;
}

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
    // Several visible faces can hash to the same bucket every frame.
    struct Bucket
    {
        Entry entries[4];
        unsigned next;
    };
    Bucket buckets[256]{};
    float reported[96][3]{};
    unsigned reports = 0;
    const void *owner = nullptr;
    Lookup lookup = nullptr;

public:
    void SetWorld(const void *map, Lookup query) override
    {
        owner = map;
        lookup = query;
        std::memset(buckets, 0, sizeof(buckets));
        reports = 0;
    }
    void ClearWorld(const void *map) override
    {
        if (map == owner) SetWorld(nullptr, nullptr);
    }
    bool Active() const { return owner && lookup; }
    bool FirstReport(const float *point)
    {
        if (!Active() || reports == 96) return false;
        for (unsigned i = 0; i < reports; ++i)
            if (!std::memcmp(point, reported[i], sizeof(reported[i]))) return false;
        std::memcpy(reported[reports++], point, sizeof(reported[0]));
        return true;
    }
    ITexture *Find(const float *point, bool &miss)
    {
        miss = false;
        if (!Active()) return nullptr;
        unsigned key = 2166136261u;
        for (unsigned i = 0; i < 3 * sizeof(float); ++i)
            key = (key ^ reinterpret_cast<const unsigned char *>(point)[i]) * 16777619u;
        auto &bucket = buckets[key % 256];
        for (auto &entry : bucket.entries)
            if (entry.valid && !std::memcmp(point, entry.position, sizeof(entry.position)))
                return entry.texture;
        miss = true;
        auto &entry = bucket.entries[bucket.next++ % 4];
        std::memcpy(entry.position, point, sizeof(entry.position));
        entry.texture = lookup(owner, point);
        entry.valid = true;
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
