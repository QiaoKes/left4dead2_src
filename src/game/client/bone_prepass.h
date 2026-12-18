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

template<class Lock, class Check>
bool TryInspect( Lock &lock, Check check )
{
    if ( !lock.TryLock() ) return false;
    bool allowed = check();
    lock.Unlock();
    return allowed;
}
}
