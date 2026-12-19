// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tier1/strtools.h"

namespace ClientConfig {
void BeginSync();
void FinishSync();
inline constexpr char File[] = "config_x64.cfg";
inline constexpr char Path[] = "//mod/cfg/config_x64.cfg";
inline constexpr char Autoexec[] = "autoexec_x64.cfg";

// Keep the stock valve.rc and named exports working without touching x86 files.
inline const char *Resolve(const char *name)
{
    if (!Q_stricmp(name, "config") || !Q_stricmp(name, "config.cfg"))
        return File;
    if (!Q_stricmp(name, "autoexec") || !Q_stricmp(name, "autoexec.cfg"))
        return Autoexec;
    return name;
}
}
