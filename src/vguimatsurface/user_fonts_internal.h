// SPDX-License-Identifier: GPL-3.0-only
// L4D2 Reborn contributors. GPLv3 section 7(b) applies only to authorized
// Reborn contributions. See NOTICE in the repository root.
#pragma once
#include "vgui/vgui.h"

bool GameFontSet(vgui::HFont font, const char *face, int tall, int weight, int blur,
                 int scanlines, int flags, int low, int high);
void InvalidateGameFont(vgui::HFont preview);
void ShutdownGameFonts();
