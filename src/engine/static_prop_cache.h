#pragma once

// The lighting cache shares its LRU with vertex data. A GetVertexData call
// during an update may evict an otherwise unreferenced color mesh.
namespace StaticPropCache
{
template<class Cache, class Handle>
class Pin
{
    Cache &cache;
    Handle handle;
    decltype(cache.CacheLock(handle)) data;
public:
    Pin(Cache &owner, Handle key) : cache(owner), handle(key),
        data(key ? owner.CacheLock(key) : nullptr) {}
    ~Pin() { if (data) cache.CacheUnlock(handle); }
    Pin(const Pin &) = delete;
    Pin &operator=(const Pin &) = delete;
    auto Get() const { return data; }
};

// Each surviving handle must own exactly one lock for CleanupStaticLightingState.
template<class Cache, class Handle, class Mesh>
void RefreshBatchEntry(Cache &cache, Handle &handle, Mesh *&mesh, Handle current)
{
    if (mesh && handle == current) return;
    if (mesh) cache.CacheUnlock(handle);
    mesh = current ? cache.CacheLock(current) : nullptr;
    handle = mesh ? current : Handle{};
}
}
