// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "weapon_pose_catalog_rules.h"

namespace weapon_pose::event_detail {
using catalog_detail::Name;
using catalog_detail::Equal;

// Restrict legacy 5004 options to mechanical cues. A model is not permission
// to dispatch arbitrary animation events, weapon shots, voices or sentences.
inline bool MechanicalCue(Name key) {
    const auto dot = key.find('.');
    if (dot == Name::npos || !dot) return false;
    for (char c : key.substr(0, dot))
        if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') &&
            !(c >= '0' && c <= '9') && c != '_') return false;
    constexpr Name cues[] = {
        "ItemPickupExtend", "ItemPickupRetract", "HelpingHandExtend", "HelpingHandRetract",
        "ClipIn", "ClipOut", "ClipLocked", "SlideBack", "SlideForward", "Deploy",
        "BoltBack", "BoltForward", "T1_inspect_IP", "T1_inspect_IP_servo", "T2_inspect_IP"
    };
    for (auto cue : cues) if (Equal(key.substr(dot+1), cue)) return true;
    return false;
}

inline bool MechanicalWave(Name path) {
    if (!path.empty() && (path.front() == ')' || path.front() == '<')) path.remove_prefix(1);
    if (!catalog_detail::Ends(path, ".wav") || path.find("..") != Name::npos ||
        path.find_first_of(":;!$?*#><()\r\n") != Name::npos) return false;
    if (path.empty() || path.front() == '/' || path.front() == '\\') return false;
    // Both separators occur in published sound scripts.
    const auto first = path.find_first_of("/\\");
    if (first == Name::npos) return false;
    const bool weapon = Equal(path.substr(0, first), "weapons");
    path.remove_prefix(first+1);
    Name prev;
    for (;;) {
        const auto sep = path.find_first_of("/\\");
        if (sep == Name::npos) return false;
        const auto part = path.substr(0, sep);
        if ((weapon && Equal(part, "gunother")) || (Equal(prev, "wpn") && Equal(part, "inspect")))
            return true;
        prev = part;
        path.remove_prefix(sep+1);
    }
}

struct Window {
    float previous, current, start, end;
    bool Crossed(float t) const {
        if (!(t >= 0 && t <= 1)) return false;
        if (previous <= current) return previous < t && t <= current;
        // A held inspect wraps inside a subrange. Do not replay its intro or exit.
        return start >= 0 && start < end && end <= 1 && previous < end && current >= start &&
            ((previous < t && t < end) || (start <= t && t <= current));
    }
};
}
