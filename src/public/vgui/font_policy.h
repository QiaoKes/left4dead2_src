// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once
#include <cstring>

namespace font_policy
{
    // Match scheme family names before VGUI performs language substitution.
    // Unknown HUD faces may encode icons as ordinary letters.
    inline bool Replace(const char *family)
    {
        static constexpr const char *text[] = {
            "Tahoma", "Stubble bold", "Trade Gothic", "Trade Gothic Bold",
            "Arial", "Arial Bold", "Helvetica", "Helvetica Italic", "Helvetica Bold",
            "Helvetica Bold Italic", "Verdana", "Verdana Bold", "Verdana Bold Italic",
            "Trebuchet MS", "Segoe UI", "Microsoft YaHei", "Microsoft YaHei UI",
            "Microsoft JhengHei", "SimSun", "SimHei"
        };
        for (auto name : text)
            if (!_stricmp(family, name)) return true;
        return false;
    }

    inline int Height(int tall, int percent, int minimum, bool replacement)
    {
        const int floor = minimum < 0 ? (replacement ? 12 : 1) : minimum;
        const auto scaled = (static_cast<long long>(tall) * percent + 50) / 100;
        return scaled > 240 ? 240 : scaled < floor ? floor : scaled < 1 ? 1 : int(scaled);
    }

    inline int Outline(int mode, int height)
    {
        if (mode <= 0) return mode;
        return (mode == 2 ? height >= 24 : height >= 56) ? 2 : 1;
    }
}
