#pragma once
#include "tier0/icommandline.h"

namespace DX11Quality
{
struct Settings
{
    int preset;
    bool pbr, ibl, gtao, ssgi, ssr;
    int smaa;
};

// -1 inherits the preset. Enhanced probe handling follows the material switch.
constexpr Settings Resolve( int preset, int pbr, int ibl, int gtao = -1, int ssgi = -1, int ssr = -1,
                            int smaa = -1 )
{
    if ( preset < 0 || preset > 3 ) preset = 0;
    if ( smaa == -1 ) smaa = preset >= 2 ? preset - 1 : 0;
    if ( smaa < 0 || smaa > 2 ) smaa = 0;
    const bool material = pbr == 1 || ( pbr == -1 && preset >= 1 );
    const bool probe = material && ( ibl == 1 || ( ibl == -1 && preset >= 1 ) );
    return { preset, material, probe, gtao == 1 || ( gtao == -1 && preset >= 2 ),
             ssgi == 1 || ( ssgi == -1 && preset >= 2 ), probe && ( ssr == 1 || ( ssr == -1 && preset == 3 ) ), smaa };
}

// Read once per module. A change of preset requires a new material load.
inline const Settings &Current()
{
    static const Settings settings = Resolve( CommandLine()->ParmValue( "-dx11quality", 0 ),
        CommandLine()->ParmValue( "-dx11pbr", -1 ), CommandLine()->ParmValue( "-dx11ibl", -1 ),
        CommandLine()->ParmValue( "-dx11gtao", -1 ), CommandLine()->ParmValue( "-dx11ssgi", -1 ),
        CommandLine()->ParmValue( "-dx11ssr", -1 ), CommandLine()->ParmValue( "-dx11smaa", -1 ) );
    return settings;
}
inline int SceneDebug()
{
    static const int mode = CommandLine()->ParmValue( "-dx11scene", 0 );
    return mode >= 1 && mode <= 14 ? mode : 0;
}
inline bool SceneEnabled()
{
    const auto &s = Current();
    return SceneDebug() || s.gtao || s.ssgi || s.ssr;
}
inline int Preset() { return Current().preset; }
inline bool FilteredEffects()
{
    static const bool enabled = Preset() >= 2 && !CommandLine()->FindParm( "-dx11legacyeffects" );
    return enabled;
}
inline bool Pbr() { return Current().pbr; }
inline bool Ibl() { return Current().ibl; }
inline int Smaa() { return Current().smaa; }
}
