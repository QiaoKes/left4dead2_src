// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string_view>

namespace weapon_pose {
struct Clip {
    int seq = -1, layer = -1;
    float loopStart = 0, loopEnd = 0;
};
struct Inspect { Clip enter, main, exit; };
struct Catalog {
    Inspect variants[16];
    int count = 0;
    Clip adsIn, adsIdle, adsFire, adsOut;
    Clip adsReload, adsReloadEmpty, adsLast;
    Clip alternateFire[9];
    int alternateCount = 0;
    bool HasAds() const {
        return adsIn.seq >= 0 && adsIdle.seq >= 0 && adsFire.seq >= 0 && adsOut.seq >= 0;
    }
    // serial is local to this weapon and starts at zero. A missing last-shot
    // animation falls back to the same deterministic rotation as ordinary fire.
    Clip FireFor(int serial, bool last) const {
        if (last && adsLast.seq >= 0) return adsLast;
        const int index = serial > 0 ? serial % (alternateCount + 1) : 0;
        return index ? alternateFire[index-1] : adsFire;
    }
};

struct Sequence {
    const char *label = "", *activity = "";
    bool looping = false, lookAt = false;
    float loopStart = 0, loopEnd = 0;
};

namespace catalog_detail {
using Name = std::string_view;
inline bool Equal(Name a, Name b) {
    if (a.size() != b.size()) return false;
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : int(c); };
    for (std::size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}
inline bool Starts(Name name, Name prefix) {
    return Equal(name.substr(0, prefix.size()), prefix);
}
inline bool Ends(Name name, Name suffix) {
    return name.size() >= suffix.size() && Equal(name.substr(name.size()-suffix.size()), suffix);
}
inline bool IsLayer(Sequence s) {
    return Ends(s.label, "_layer") || Ends(s.activity, "_layer");
}
inline Name BaseName(Name name) {
    if (Ends(name, "_layer")) name.remove_suffix(6);
    return name;
}
inline bool InspectName(Name label) {
    return Equal(label, "inspect") || Starts(label, "inspect_") ||
           Equal(label, "js") || Starts(label, "js_");
}
inline bool ValidRange(Sequence s) {
    return s.lookAt && s.loopStart >= 0 && s.loopStart < s.loopEnd && s.loopEnd <= 1;
}

// Resolve the actual companion by label, never by weighted activity. Multiple
// variants can share the same activity and the gameplay RNG must stay untouched.
template<class Read>
inline Clip MakeClip(int i, int size, Read read) {
    const Sequence s = read(i);
    Clip clip{i};
    Sequence loop = s;
    if (!IsLayer(s)) {
        for (int j = 0; j < size; ++j) {
            const Sequence part = read(j);
            if (!IsLayer(part) || !Equal(BaseName(part.label), s.label)) continue;
            clip.layer = j;
            if (!ValidRange(s) && ValidRange(part)) loop = part;
            break;
        }
    }
    if (ValidRange(loop)) {
        clip.loopStart = loop.loopStart;
        clip.loopEnd = loop.loopEnd;
    } else if (s.looping) {
        clip.loopEnd = 1;
    }
    return clip;
}

// The standard reach and assist sequences are gameplay animations. An explicit
// inspect label or author metadata is required even if their activity matches.
enum class Phase { Single, Enter, Loop, Exit };
inline Phase Part(Name activity, Name label) {
    constexpr Name item = "ACT_VM_ITEMPICKUP_", assist = "ACT_VM_HELPINGHAND_";
    if (Starts(activity,item)) activity.remove_prefix(item.size());
    else if (Starts(activity,assist)) activity.remove_prefix(assist.size());
    else activity = {};
    if (Starts(activity,"EXTEND") || Ends(label,"_extend")) return Phase::Enter;
    if (Starts(activity,"RETRACT") || Ends(label,"_retract")) return Phase::Exit;
    if (Starts(activity,"LOOP") || Ends(label,"_loop")) return Phase::Loop;
    return Phase::Single;
}

template<class Read>
inline Inspect MakeInspect(int i, int size, Read read) {
    Inspect result;
    result.main = MakeClip(i, size, read);
    const Sequence s = read(i);
    const Name label = BaseName(s.label);
    if (Part(s.activity, label) != Phase::Loop || !Ends(label, "_loop")) return result;
    const Name stem = label.substr(0, label.size()-5);
    for (int j = 0; j < size; ++j) {
        const Sequence other = read(j);
        const Name base = BaseName(other.label);
        if (IsLayer(other) != IsLayer(s) || !Starts(base, stem)) continue;
        const Name suffix = base.substr(stem.size());
        if (Equal(suffix, "_extend")) result.enter = MakeClip(j, size, read);
        if (Equal(suffix, "_retract")) result.exit = MakeClip(j, size, read);
    }
    return result;
}

// Some L4N author files put the marker on item_extend. Only use that
// declaration for the same named loop, never for all loops of the activity.
template<class Read>
inline int MarkedLoop(Name label, int size, Read read) {
    if (!Ends(label, "_extend") && !Ends(label, "_retract")) return -1;
    const Name stem = label.substr(0, label.rfind('_'));
    for (int j = 0; j < size; ++j) {
        const Name candidate = BaseName(read(j).label);
        if (Starts(candidate, stem) && Equal(candidate.substr(stem.size()), "_loop")) return j;
    }
    return -1;
}

// Do not mix unrelated transition families or infer ADS from a sight bone.
struct AdsSet {
    int enter = -1, idle = -1, exit = -1;
    int reload = -1, empty = -1, last = -1;
    // Numbered variants can occur out of order or skip a number (MP5).
    int fire[10] = {-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
    bool Complete() const { return enter >= 0 && idle >= 0 && (fire[0] >= 0 || fire[1] >= 0) && exit >= 0; }
    void Add(int i, Sequence s, bool kj) {
        const Name label = s.label, activity = s.activity;
        if (Equal(activity, "ACT_PRIMARY_VM_IDLE_TO_LOWERED") &&
            (kj ? Equal(label,"kj") : Equal(label,"ads_in") || Equal(label,"ads_on"))) enter = i;
        if (Equal(activity, "ACT_PRIMARY_VM_IDLE") && Equal(label,kj ? "kj_idle" : "ads_idle")) idle = i;
        const Name prefix = kj ? "kj_fire" : "ads_fire";
        if (Starts(label, prefix)) {
            const Name suffix = label.substr(prefix.size());
            const bool attack = Equal(activity, "ACT_PRIMARY_VM_PRIMARYATTACK");
            // The Magnum model tags kj_fire_last1 as DRYFIRE. Never treat an
            // ordinary dry-fire clip as an actual shot or as a supported ADS set.
            if ((attack || Equal(activity, "ACT_PRIMARY_VM_DRYFIRE")) &&
                (Equal(suffix, "_last") || Equal(suffix, "_last1"))) last = i;
            else if (attack && suffix.empty()) fire[0] = i;
            else if (attack && suffix.size() == 1 && suffix[0] >= '1' && suffix[0] <= '9')
                fire[suffix[0] - '0'] = i;
        }
        if (Equal(activity, "ACT_PRIMARY_VM_RELOAD") &&
            Equal(label, kj ? "kj_reload" : "ads_reload")) reload = i;
        if (Equal(activity, "ACT_PRIMARY_VM_RELOAD_EMPTY") &&
            Equal(label, kj ? "kj_reload_empty" : "ads_reload_empty")) empty = i;
        if (Equal(activity, "ACT_PRIMARY_VM_LOWERED_TO_IDLE") &&
            (kj ? Equal(label,"gj") : Equal(label,"ads_out") || Equal(label,"ads_off"))) exit = i;
    }
};
} // namespace catalog_detail

template<class Read>
inline void BuildCatalogRules(int size, Read read, Catalog &out) {
    using namespace catalog_detail;
    out = Catalog{};
    AdsSet ads, kj;
    for (int i = 0; i < size; ++i) {
        const Sequence s = read(i);
        const bool layer = IsLayer(s);
        if (!layer) {
            ads.Add(i, s, false);
            kj.Add(i, s, true);
        }
        if (out.count >= 16) continue;
        Name label = BaseName(s.label);
        if (!s.lookAt && !InspectName(label)) continue;
        const Phase phase = Part(s.activity, label);
        int mainIndex = i;
        if (phase == Phase::Enter || phase == Phase::Exit) {
            if (!s.lookAt) continue;
            mainIndex = MarkedLoop(label, size, read);
            if (mainIndex < 0) continue;
            label = BaseName(read(mainIndex).label);
        }
        if (IsLayer(read(mainIndex))) {
            for (int j = 0; j < size; ++j) {
                const Sequence base = read(j);
                if (!IsLayer(base) && Equal(label, base.label)) { mainIndex = j; break; }
            }
        }
        int existing = -1;
        for (int j = 0; j < out.count; ++j)
            if (out.variants[j].main.seq == mainIndex) existing = j;
        if (existing < 0) {
            existing = out.count++;
            out.variants[existing] = MakeInspect(mainIndex, size, read);
        }
        // L4N's QC example places the loop interval on the matching extend.
        auto &main = out.variants[existing].main;
        if (ValidRange(s) && !ValidRange(read(mainIndex)) &&
            (main.layer < 0 || !ValidRange(read(main.layer)))) {
            main.loopStart = s.loopStart;
            main.loopEnd = s.loopEnd;
        }
    }
    const auto &set = ads.Complete() ? ads : kj;
    if (set.Complete()) {
        out.adsIn = MakeClip(set.enter, size, read);
        out.adsIdle = MakeClip(set.idle, size, read);
        out.adsOut = MakeClip(set.exit, size, read);
        for (int i : set.fire) {
            if (i < 0) continue;
            Clip &target = out.adsFire.seq < 0 ? out.adsFire : out.alternateFire[out.alternateCount++];
            target = MakeClip(i, size, read);
        }
        if (set.last >= 0) out.adsLast = MakeClip(set.last, size, read);
        if (set.reload >= 0) out.adsReload = MakeClip(set.reload, size, read);
        if (set.empty >= 0) out.adsReloadEmpty = MakeClip(set.empty, size, read);
    }
}
} // namespace weapon_pose
