#pragma once
#include "vgui/vgui.h"

bool GameFontSet(vgui::HFont font, const char *face, int tall, int weight, int blur,
                 int scanlines, int flags, int low, int high);
void InvalidateGameFont(vgui::HFont preview);
void ShutdownGameFonts();
