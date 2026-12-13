#pragma once
#include "tier0/icommandline.h"

namespace DX11Quality
{
struct Settings
{
    int preset;
    bool pbr, ibl;
};

// -1 inherits the preset. An environment probe requires a PBR material.
constexpr Settings Resolve( int preset, int pbr, int ibl )
{
    if ( preset < 0 || preset > 3 ) preset = 0;
    const bool material = pbr == 1 || ( pbr == -1 && preset >= 1 );
    return { preset, material, material && ( ibl == 1 || ( ibl == -1 && preset >= 1 ) ) };
}

// Read once per module. A change of preset requires a new material load.
inline const Settings &Current()
{
    static const Settings settings = Resolve( CommandLine()->ParmValue( "-dx11quality", 0 ),
        CommandLine()->ParmValue( "-dx11pbr", -1 ), CommandLine()->ParmValue( "-dx11ibl", -1 ) );
    return settings;
}
inline int SceneDebug()
{
    static const int mode = CommandLine()->ParmValue( "-dx11scene", 0 );
    return mode >= 1 && mode <= 10 ? mode : 0;
}
inline bool SceneEnabled() { return SceneDebug() != 0; }
inline int Preset() { return Current().preset; }
inline bool Pbr() { return Current().pbr; }
inline bool Ibl() { return Current().ibl; }
}
