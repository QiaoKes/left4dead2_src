// SPDX-License-Identifier: GPL-3.0-only
#include "cbase.h"
#include "clientterrorplayer.h"
#include "terrorviewmodel.h"
#include "weapons/terrorgun.h"
#include "weapon_pose_catalog.h"
#include "weapon_pose_motion.h"
#include "weapon_pose_events.h"
#include "filesystem.h"
#include "tier1/utlbuffer.h"
#include "in_buttons.h"
#include "tier0/memdbgon.h"

extern ConVar gameui_ingame_menu_active;
extern ConVar r_drawviewmodel;
namespace weapon_pose {
// Never register global overrides for these local inspection sounds.
static CUtlVector<InspectSound> inspectSounds;
const InspectSound *FindInspectSound(const char *key) {
    FOR_EACH_VEC(inspectSounds, i)
        if (!V_stricmp(inspectSounds[i].key, key)) return &inspectSounds[i];
    return nullptr;
}
namespace {
class InspectSoundScripts final : public CAutoGameSystem {
    void ReadScript(const char *path, int size) {
        CUtlBuffer buf(0, size+1, CUtlBuffer::TEXT_BUFFER);
        if (!filesystem->ReadFile(path, "GAME", buf, size) || buf.TellPut() != size) return;
        buf.PutChar(0);
        const char *text = static_cast<const char *>(buf.Base());
        if (V_stristr(text,"#include") || V_stristr(text,"#base")) return;
        KeyValues::AutoDelete script("sounds");
        if (!script->LoadFromBuffer(path, text)) return;
        for (KeyValues *kv = script; kv && inspectSounds.Count()<256; kv=kv->GetNextKey()) {
            const auto *key = kv->GetName();
            const auto *wave = kv->GetString("wave","");
            InspectSound sound{};
            sound.gain = kv->GetFloat("volume",1.f);
            if (V_strlen(key)>=sizeof(sound.key) || V_strlen(wave)>=sizeof(sound.wave) ||
                !event_detail::MechanicalCue(key) || !event_detail::MechanicalWave(wave) ||
                !(sound.gain>0 && sound.gain<=1) || FindInspectSound(key)) continue;
            V_strncpy(sound.key,key,sizeof(sound.key));
            V_strncpy(sound.wave,wave,sizeof(sound.wave));
            inspectSounds.AddToTail(sound);
        }
    }
public:
    InspectSoundScripts() : CAutoGameSystem("InspectSoundScripts") {}
    void LevelShutdownPostEntity() override { inspectSounds.Purge(); }
    void LevelInitPostEntity() override {
        inspectSounds.RemoveAll();
        FileFindHandle_t handle = FILESYSTEM_INVALID_FIND_HANDLE;
        unsigned budget = 4 * 1024 * 1024;
        int files = 128;
        for (auto *name = filesystem->FindFirstEx("l4n/scripts/sound/*.txt", "GAME", &handle);
             name && files-- > 0 && budget; name = filesystem->FindNext(handle)) {
            if (V_strlen(name) > MAX_PATH-20 || strpbrk(name, "/\\:") || V_strstr(name, "..")) continue;
            char path[MAX_PATH];
            V_snprintf(path, sizeof(path), "l4n/scripts/sound/%s", name);
            const auto size = filesystem->Size(path, "GAME");
            if (!size || size > 512*1024 || size > budget) continue;
            budget -= size;
            ReadScript(path, size);
        }
        if (handle != FILESYSTEM_INVALID_FIND_HANDLE) filesystem->FindClose(handle);
    }
} inspectSoundScripts;

struct Slot {
    CHandle<C_TerrorViewModel> vm;
    CHandle<C_TerrorGun> gun;
    Motion motion;
    Catalog catalog;
    InspectEvents events;
    Frame frame, previous;
    int lastFrame=-1, shots=0;
    float opacity=1, aimStart=0, blendStart=0, blendDuration=0;
    int pendingShots=0;
    bool lastRound=false, reloadEmpty=false;
    float pendingReload=-1;
    void Clear() {
        events.Reset();
        *this=Slot{};
    }
};
Slot slots[MAX_SPLITSCREEN_PLAYERS];
ConVar adsToggle("cl_weapon_ads_toggle","0",FCVAR_ARCHIVE,"Toggle ADS instead of holding the aim key",true,0.f,true,1.f);

bool Blocked(C_TerrorPlayer *p, C_TerrorGun *gun, bool ads=false, bool reloading=false) {
    return !p || !gun || p->GetTeamNumber()!=TEAM_SURVIVOR || !p->IsAlive() ||
        p->IsObserver() || p->IsInThirdPersonView() || p->IsInVGuiInputMode() ||
        p->IsIncapacitated() || p->IsUsingMountedWeapon() || !p->CanAttack() ||
        (!ads && p->GetNextAttack()>gpGlobals->curtime) || !r_drawviewmodel.GetBool() ||
        engine->IsPlayingDemo() || engine->IsPaused() || gameui_ingame_menu_active.GetBool() ||
        !gun->IsWeaponVisible() || gun->IsDualWielding() || gun->IsHelpingHandExtended() ||
        (!reloading && gun->IsReloading()) || gun->IsInMeleeAttack() || gun->IsAttacking() ||
        (!ads && (p->m_nButtons & IN_RELOAD)) ||
        (p->m_nButtons & (IN_ATTACK2|IN_USE|IN_ZOOM)) != 0;
}
void Press(bool aim) {
    if (!engine->IsInGame()) return;
    const bool toggle=aim && adsToggle.GetBool();
    auto &s=slots[GET_ACTIVE_SPLITSCREEN_SLOT()];
    // Allow toggle release even during a predicted reload or cooldown.
    if (toggle && s.motion.ToggleOff()) return;
    auto *p=C_TerrorPlayer::GetLocalTerrorPlayer();
    auto *gun=p ? ToTerrorGun(p->GetActiveWeapon()) : nullptr;
    if (Blocked(p,gun) || (!aim && (p->m_nButtons & IN_ATTACK)) || (aim && gun->CanZoom())) return;
    auto *vm=dynamic_cast<C_TerrorViewModel *>(p->GetViewModel());
    if (!vm || vm->GetOwningWeapon()!=gun) return;
    if (s.vm.Get()!=vm || s.gun.Get()!=gun) {
        s.Clear();
        s.vm=vm;
        s.gun=gun;
        MDLCACHE_CRITICAL_SECTION();
        BuildCatalog(vm->GetModelPtr(),s.catalog);
    }
    if (aim) {
        if (!s.motion.aimHeld) s.aimStart=gpGlobals->curtime;
        if (s.catalog.HasAds())
            s.motion.AimDown(s.catalog,gpGlobals->curtime,
                vm->SequenceDuration(s.catalog.adsIn.seq),vm->SequenceDuration(s.catalog.adsOut.seq),toggle);
    }
    else s.motion.InspectDown(s.catalog,gpGlobals->curtime);
}
ConCommand inspectDown("+cl_weapon_inspect", [](){ Press(false); }, "Inspect active weapon");
ConCommand inspectUp("-cl_weapon_inspect", [](){ slots[GET_ACTIVE_SPLITSCREEN_SLOT()].motion.inspectHeld=false; });
ConCommand aimDown("+cl_weapon_ads", [](){ Press(true); }, "Aim with a supported viewmodel");
ConCommand aimUp("-cl_weapon_ads", [](){ slots[GET_ACTIVE_SPLITSCREEN_SLOT()].motion.AimUp(); });

CON_COMMAND_F(cl_weapon_pose_status,"Print the current local viewmodel pose",FCVAR_HIDDEN) {
    const auto &s=slots[GET_ACTIVE_SPLITSCREEN_SLOT()];
    Msg("WeaponPose stage=%d variants=%d ads=%d seq=%d layer=%d cycle=%.3f turn=%.3f shots=%d cues=%d\n",
        int(s.motion.stage),s.catalog.count,int(s.catalog.HasAds()),s.frame.seq,s.frame.layer,s.frame.cycle,s.frame.turn,s.shots,s.events.played);
}

float Ease(float t) {
    t=clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}
} // namespace

void Reset(C_TerrorViewModel *vm) {
    for (auto &s:slots) if (s.vm.Get()==vm) s.Clear();
}

void Fired(C_TerrorGun *gun, int rounds, bool last) {
    for (auto &s:slots) if (s.gun.Get()==gun && s.motion.stage!=Stage::Rest) {
        // Prediction uses the player's tick time, which can be ahead of the
        // rendered frame. Consume these notifications on the render clock.
        s.pendingShots+=rounds;
        s.lastRound=last;
        s.shots+=rounds;
    }
}

void Reloading(C_TerrorGun *gun, bool empty, float endTime) {
    for (auto &s:slots) if (s.gun.Get()==gun && s.motion.stage!=Stage::Rest) {
        s.pendingReload=MAX(0.f,endTime-gpGlobals->curtime);
        s.reloadEmpty=empty;
    }
}

void ClearInput() {
    for (auto &s:slots) {
        s.events.Reset();
        s.motion.Cancel();
        s.blendDuration=0;
        s.pendingShots=0;
        s.pendingReload=-1;
        s.opacity=1;
        s.frame={};
    }
}

Frame Update(C_TerrorViewModel *vm, C_BasePlayer *owner) {
    const int slot=C_BasePlayer::GetSplitScreenSlotForPlayer(owner);
    if (slot<0 || slot>=MAX_SPLITSCREEN_PLAYERS) return {};
    auto &s=slots[slot];
    if (s.vm.Get()!=vm) return {};
    auto *p=C_TerrorPlayer::GetLocalTerrorPlayer(slot);
    auto *gun=s.gun.Get();
    if (!gun || !p || p!=owner || p->GetActiveWeapon()!=gun || vm->GetOwningWeapon()!=gun) {
        s.Clear();
        return {};
    }
    if (s.lastFrame==gpGlobals->framecount) return s.frame;
    s.lastFrame=gpGlobals->framecount;
    const auto last=s.frame;
    s.frame={};
    s.opacity=1;
    const float now=gpGlobals->curtime;
    const bool shot=s.pendingShots>0;
    auto &motion=s.motion;
    if (shot) {
        motion.OnShot(s.catalog,s.pendingShots,s.lastRound,now);
        s.pendingShots=0;
    }
    if (s.pendingReload>=0) {
        motion.OnReload(s.catalog,s.reloadEmpty,now,now+s.pendingReload);
        s.pendingReload=-1;
    }
    if (motion.stage==Stage::Rest && last.seq<0 && last.turn==0) return {};
    auto duration=[vm](Clip clip) {
        const float time=vm->SequenceDuration(clip.layer>=0 ? clip.layer : clip.seq);
        return time>.001f && time<60.f ? time : .25f;
    };
    const bool reload=motion.stage==Stage::Reload && gun->IsReloading();
    const float t=motion.Advance(s.catalog,now,Blocked(p,gun,motion.Aiming(),reload),
                                 (p->m_nButtons & IN_ATTACK)!=0,reload,duration);
    if (motion.stage==Stage::Rest) {
        s.events.Reset();
        s.blendDuration=0;
        return {};
    }
    s.frame.weaponType=gun->GetCSWpnData().GetWeaponType();
    if (motion.stage==Stage::Turn) {
        s.frame.inspectTime=t;
        s.frame.turn=Ease(t*5)*Ease((1-t)*5);
    } else {
        const Clip clip=motion.Current(s.catalog);
        s.frame.seq=clip.seq;
        s.frame.layer=clip.layer;
        s.frame.cycle=t;
        s.frame.weight=1;
        if (motion.Aiming()) {
            if (motion.stage==Stage::Raise || motion.stage==Stage::Lower) {
                if (last.seq!=clip.seq) s.events.Reset();
                s.events.Update(vm,clip.layer>=0 ? clip.layer : clip.seq,t,0,0);
            } else s.events.Reset();
            const float phase=(now-s.aimStart)/duration(s.catalog.adsIdle);
            s.frame.baseCycle=phase-std::floor(phase);
            if (motion.stage==Stage::Aim) s.frame.cycle=s.frame.baseCycle;
            if (motion.stage==Stage::Fire || motion.stage==Stage::Reload) s.frame.base=s.catalog.adsIdle.seq;
            const float amount=motion.stage==Stage::Raise ? t : motion.stage==Stage::Lower ? 1-t : 1;
            s.opacity=1-Ease(amount);
            if (motion.stage==Stage::Raise || motion.stage==Stage::Lower)
                s.frame.weight=Ease(amount*5);
            if (shot || last.seq!=clip.seq || last.turn>0) {
                s.previous=last;
                s.blendStart=now;
                s.blendDuration=shot ? .025f : .075f;
            }
            if (s.blendDuration>0 && now-s.blendStart<s.blendDuration) {
                const auto &prev=s.previous;
                s.frame.previousSeq=prev.seq;
                s.frame.previousLayer=prev.layer;
                s.frame.previousBase=prev.base;
                s.frame.previousWeight=prev.weight;
                s.frame.previousCycle=prev.cycle;
                s.frame.previousTurn=prev.turn;
                s.frame.previousInspectTime=prev.inspectTime;
                s.frame.transition=Ease((now-s.blendStart)/s.blendDuration);
            }
        } else {
            s.events.Update(vm,clip.layer>=0 ? clip.layer : clip.seq,t,clip.loopStart,clip.loopEnd);
            const auto &v=s.catalog.variants[motion.index];
            // Limit fades to 100 ms even on multi-second authored sequences.
            const float scale=MAX(10.f,duration(clip)*10.f);
            if (motion.stage==Stage::Enter || (motion.stage==Stage::Inspecting && v.enter.seq<0))
                s.frame.weight*=Ease(t*scale);
            if (motion.stage==Stage::Exit || (motion.stage==Stage::Inspecting && v.exit.seq<0 &&
                !(motion.inspectHeld && clip.loopEnd>0)))
                s.frame.weight*=Ease((1-t)*scale);
        }
    }
    return s.frame;
}

float ReticleOpacity(int weapon) {
    const auto &s=slots[GET_ACTIVE_SPLITSCREEN_SLOT()];
    return s.lastFrame==gpGlobals->framecount && s.gun.Get() && s.gun->entindex()==weapon ? s.opacity : 1.f;
}
} // namespace weapon_pose
