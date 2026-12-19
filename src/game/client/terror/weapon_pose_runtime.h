// SPDX-License-Identifier: GPL-3.0-only
#pragma once
class C_TerrorViewModel;
class C_BasePlayer;
class C_TerrorGun;
namespace weapon_pose {
// IK rules accumulate in order, while both poses start from native bones.
// The incoming rule attenuates every earlier rule by (1 - incoming).
struct IkWeights { float previous, current; };
inline IkWeights BlendIk(float previous, float current, float t) {
    const float incoming = current * t;
    return {incoming < 1.f ? previous * ((1.f-t)/(1.f-incoming)) : 0.f, incoming};
}
struct Frame {
    int seq=-1, layer=-1;
    float cycle=0, weight=0, turn=0;
    int base=-1;
    int weaponType=0, previousSeq=-1, previousLayer=-1, previousBase=-1;
    float inspectTime=0, baseCycle=0, previousCycle=0, previousWeight=1;
    float previousTurn=0, previousInspectTime=0, transition=1;
    bool operator==(const Frame &) const = default;
};
void Fired(C_TerrorGun *gun, int rounds, bool last);
void Reloading(C_TerrorGun *gun, bool empty, float endTime);
Frame Update(C_TerrorViewModel *vm, C_BasePlayer *owner);
void Reset(C_TerrorViewModel *vm);
void ClearInput();
float ReticleOpacity(int weapon);
}
