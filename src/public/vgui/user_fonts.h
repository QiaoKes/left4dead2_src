// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See README.md#attribution-under-gplv3-section-7b.
#pragma once

#define GAME_FONTS_INTERFACE_VERSION "IGameFonts002"

// Owned by vguimatsurface. Use from the UI thread outside Paint.
// Empty ID selects the original scheme. Labels are UTF-8, IDs are stable ASCII.
// The returned strings remain valid until Refresh. Count excludes the default.
class IGameFonts
{
public:
    virtual void Refresh() = 0;
    virtual int Count() = 0;
    virtual const char *Id(int index) = 0;
    virtual const char *Label(int index) = 0;
    // 80..150 percent. Weight 0 retains the scheme, else 400/500/700.
    // Outline -1 retains the scheme, else off/thin/thick. Minimum -1 auto, 0 off, >0 pixels.
    virtual bool Apply(const char *id, int percent, int weight, int outline, int minimum) = 0;
    virtual bool Preview(unsigned long font, const char *id, int percent, int weight, int outline, int minimum, int tall, int baseWeight) = 0;
};
