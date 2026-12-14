#pragma once
#include "native_formats.h"
#include "../shaderapidx9/hardwareconfig.h"

namespace DX11
{
struct ProfileOptions
{
    int hdrLevel = 2;
    bool noSrgb = false, tools = false, noUserClip = false, softwareTL = false;
    bool disableCompression = false, disableStaticFlow = false, emulateGL = false;
};

HardwareCaps_t MaterialProfile( const MaterialAdapterInfo_t &gpu, const FormatSupport &formats,
                                const ProfileOptions &options );
int ModeLevel( const MaterialAdapterInfo_t &gpu, int requested );
}
