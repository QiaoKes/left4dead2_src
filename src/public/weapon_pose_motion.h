// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "weapon_pose_catalog_rules.h"
#include <cmath>

namespace weapon_pose {
enum class Stage { Rest, Turn, Enter, Inspecting, Exit, Raise, Aim, Fire, Lower, Reload };
struct Motion {
    Stage stage = Stage::Rest;
    int next = 0, index = 0;
    float started = 0;
    bool inspectHeld = false, aimHeld = false;
    bool toggled = false;
    int fireSerial=0;
    Clip action;
    float reloadDuration=0;

    bool Aiming() const { return stage >= Stage::Raise; }
    void Start(Stage value, float time) { stage = value; started = time; }
    void Cancel() {
        stage = Stage::Rest;
        inspectHeld = aimHeld = toggled = false;
    }
    void InspectDown(const Catalog &c, float now) {
        if (stage != Stage::Rest || inspectHeld) return;
        inspectHeld = true;
        if (!c.count) { Start(Stage::Turn, now); return; }
        index = next;
        next = (index + 1) % c.count;
        Start(c.variants[index].enter.seq >= 0 ? Stage::Enter : Stage::Inspecting, now);
    }
    void AimUp() {
        if (!toggled) aimHeld=false;
    }
    bool ToggleOff() {
        if (!aimHeld) return false;
        aimHeld=toggled=false;
        return true;
    }
    void AimDown(const Catalog &c, float now, float raiseTime=0, float lowerTime=0, bool toggle=false) {
        if (!c.HasAds() || aimHeld) return;
        const float remaining=stage==Stage::Lower && lowerTime>0 ?
            std::fmin(1.f,std::fmax(0.f,1-(now-started)/lowerTime)) : 0;
        Cancel();
        aimHeld = true;
        toggled = toggle;
        Start(Stage::Raise, now-remaining*raiseTime);
    }
    void OnShot(const Catalog &c, int rounds, bool last, float now) {
        if (rounds<=0) return;
        if (!aimHeld || !Aiming()) { Cancel(); return; }
        // A catch-up tick can fire several rounds before one render. Show the
        // latest shot and still advance the variant for every actual round.
        const int count=c.alternateCount+1;
        fireSerial=(fireSerial+rounds%count)%count;
        action=c.FireFor((fireSerial+count-1)%count,last);
        Start(Stage::Fire,now);
    }
    void OnReload(const Catalog &c, bool empty, float now, float end) {
        action=empty ? c.adsReloadEmpty : c.adsReload;
        if (!aimHeld || !Aiming() || action.seq<0 || !(end>now)) { Cancel(); return; }
        reloadDuration=end-now;
        Start(Stage::Reload,now);
    }
    Clip Current(const Catalog &c) const {
        switch (stage) {
        case Stage::Enter: return c.variants[index].enter;
        case Stage::Inspecting: return c.variants[index].main;
        case Stage::Exit: return c.variants[index].exit;
        case Stage::Raise: return c.adsIn;
        case Stage::Aim: return c.adsIdle;
        case Stage::Fire: case Stage::Reload: return action;
        case Stage::Lower: return c.adsOut;
        default: return {};
        }
    }
    // No frame counting or gameplay timers. Preserve elapsed time at boundaries.
    template<class Duration>
    float Advance(const Catalog &c, float now, bool blocked, bool attack, bool inReload, Duration duration) {
        if (blocked || now < started || (!Aiming() && attack)) Cancel();
        if (stage == Stage::Reload) {
            if (!aimHeld) Cancel();
            else if (inReload) return std::fmin(1.f,(now-started)/reloadDuration);
            else Start(Stage::Aim,now);
        }
        if (Aiming() && !aimHeld && stage != Stage::Lower) {
            const float progress = stage == Stage::Raise ?
                std::fmin(1.f, (now-started)/duration(c.adsIn)) : 1.f;
            Start(Stage::Lower, now - (1-progress)*duration(c.adsOut));
        }
        for (int step=0; step<4 && stage != Stage::Rest; ++step) {
            const Clip clip = Current(c);
            const float seconds = stage == Stage::Turn ? 1.3f : duration(clip);
            const float t = (now-started)/seconds;
            if (stage == Stage::Aim) return t - std::floor(t);
            if (stage == Stage::Inspecting && inspectHeld && clip.loopEnd > clip.loopStart && t >= clip.loopEnd) {
                const float phase = clip.loopStart + std::fmod(t-clip.loopStart, clip.loopEnd-clip.loopStart);
                started = now - phase*seconds;
                return phase;
            }
            if (t < 1) return t;
            if (stage == Stage::Enter) Start(Stage::Inspecting, started+seconds);
            else if (stage == Stage::Inspecting && c.variants[index].exit.seq >= 0)
                Start(Stage::Exit, started+seconds);
            else if (stage == Stage::Raise || stage == Stage::Fire) Start(Stage::Aim, started+seconds);
            else stage = Stage::Rest;
        }
        return 0;
    }
};
}
