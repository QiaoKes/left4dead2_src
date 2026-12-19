// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace combat_hud {
// An optional, in-process interface. Never part of the wire format or a save.
inline constexpr char DamageVersion[]="RebornLocalDamage001";
struct DamageSample {
    int tick, attacker, victim, amount, health, maxHealth, type;
    unsigned handle;
    float x,y,z;
    bool head, special, boss;
};
class ILocalDamage {
public:
    virtual bool Interested(int attacker) = 0;
    virtual void Record(const DamageSample &hit) = 0;
    virtual int Read(int slot,int user,DamageSample *out,int capacity) = 0;
    virtual bool Debug() const = 0;
};

#if defined(GAME_DLL) || defined(CLIENT_DLL)
// One binding per game module; an older engine simply leaves this null.
inline ILocalDamage *localDamage=nullptr;
inline bool DamageDebug(){ return localDamage && localDamage->Debug(); }
inline int ReadDamage(int slot,int user,DamageSample *out,int capacity){
    return localDamage ? localDamage->Read(slot,user,out,capacity) : 0;
}
#endif
}
