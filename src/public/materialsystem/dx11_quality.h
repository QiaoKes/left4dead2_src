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

// Keep the comparison run independent of saved profiles and per-effect overrides.
struct LaunchSettings
{
    Settings quality;
    int sceneDebug;
    bool parity;
};

template<class Args> inline LaunchSettings ReadLaunch( const Args &args )
{
    if ( args.FindParm( "-dx11parity" ) ) return { {}, 0, true };
    const int mode = args.ParmValue( "-dx11scene", 0 );
    return { Resolve( args.ParmValue( "-dx11quality", 0 ),
        args.ParmValue( "-dx11pbr", -1 ), args.ParmValue( "-dx11ibl", -1 ),
        args.ParmValue( "-dx11gtao", -1 ), args.ParmValue( "-dx11ssgi", -1 ),
        args.ParmValue( "-dx11ssr", -1 ), args.ParmValue( "-dx11smaa", -1 ) ),
        mode >= 1 && mode <= 14 ? mode : 0, false };
}

inline const LaunchSettings &Launch()
{
    static const LaunchSettings launch = ReadLaunch( *CommandLine() );
    return launch;
}
inline const Settings &Current() { return Launch().quality; }
inline int SceneDebug() { return Launch().sceneDebug; }
inline bool Parity() { return Launch().parity; }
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
