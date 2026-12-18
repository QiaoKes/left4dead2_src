#pragma once

namespace BonePrepass
{
// Precomputation is optional. Only independent, render-only requests can
// run before the normal ordered attachment and IK consumers.
struct Candidate
{
    bool commonInfected;
    bool linked;
    bool attachmentOrMerge;
    bool usesIK;
    bool ragdoll;
    bool predicted;
    bool viewModel;

    constexpr bool Independent() const
    {
        return commonInfected && !linked && !attachmentOrMerge && !usesIK &&
               !ragdoll && !predicted && !viewModel;
    }
};

// A prepass may warm the cache for the previous render request only.
// Setups requested by attachments, hitboxes or tools stay on demand.
constexpr bool RenderRequest( int requested, int readable, int vertexBits )
{
    return requested != 0 && ( ( requested | readable ) & ~vertexBits ) == 0;
}

template<class Flags>
bool SafeModel( int bones, int capacity, int cached, int sequence, int sequences,
                int procedural, Flags flags )
{
    if ( bones <= 0 || bones > capacity || bones != cached ||
         sequence < 0 || sequence >= sequences )
        return false;
    for ( int i = 0; i < bones; ++i )
        if ( flags( i ) & procedural )
            return false;
    return true;
}

template<class Lock, class Check>
bool TryInspect( Lock &lock, Check check )
{
    if ( !lock.TryLock() ) return false;
    struct Release
    {
        Lock &held;
        ~Release() { held.Unlock(); }
    } release{ lock };
    return check();
}
}
