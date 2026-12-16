#pragma once
#ifndef L4D2_BONE_PROBE
namespace BoneProbeSource
{
    struct Scope { explicit Scope(const char *) {} };
}
#else
#include <atomic>

// Attribution follows the immediate requester, including nested merges and
// attachment reads. Keep inactive gameplay off the thread-local write path.
namespace BoneProbeSource
{
    inline std::atomic<bool> enabled{false};
    inline thread_local const char *source = "unknown";
    inline void Enable(bool on) { enabled.store(on, std::memory_order_relaxed); }
    inline const char *Current() { return source; }

    class Scope
    {
        const char *previous = nullptr;
    public:
        explicit Scope(const char *name)
        {
            if (enabled.load(std::memory_order_relaxed))
            {
                previous = source;
                source = name;
            }
        }
        ~Scope() { if (previous) source = previous; }
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;
    };
}
#endif
