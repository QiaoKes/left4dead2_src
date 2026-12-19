# Left 4 Dead 2: Reborn

**English** · [简体中文](README.zh.md)

![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D4)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)
![DirectX 11](https://img.shields.io/badge/DirectX-11-76B900)
[![Original contributions: GPL-3.0-only](https://img.shields.io/badge/License-GPLv3-blue)](#license)
[![Latest release](https://img.shields.io/github/v/release/QiaoKes/L4D2-Reborn?display_name=release)](https://github.com/QiaoKes/L4D2-Reborn/releases/latest)

An unofficial Windows x64 modernization of Left 4 Dead 2’s Source 1 engine, focused on performance, stability and mod compatibility.

[Latest release](https://github.com/QiaoKes/L4D2-Reborn/releases/latest) · [Installation](#installation) · [Customization](#customization) · [Developer docs](docs/README.md)

## Features

- Native 64-bit Windows client with DirectX 11 enabled by default
- Faster map loading and Workshop refreshes with large mod collections
- Built-in minimap and full-screen map with teammate markers and suggested routes
- Press I to inspect a firearm. Bind Hold to aim in keyboard settings for supported ADS mods.
- Live crosshair preview with shape, color and dynamic spread controls
- Hit and kill feedback with headshot markers, streaks, kill totals and sound packs
- Custom fonts for menus, the HUD and chat, with live previews
- Original gameplay, AI Director and mod load order preserved

## Installation

You need 64-bit Windows and a legitimate Steam copy of Left 4 Dead 2.

1. Close the game and download `left4dead2-x64.zip` from [Releases](https://github.com/QiaoKes/L4D2-Reborn/releases/latest). The matching `.sha256` file lets you verify the download.
2. In your Steam library, right-click the game and choose **Manage → Browse local files**. Extract the ZIP into the folder containing `left4dead2.exe`.
3. Keep Steam running and launch `left4dead2_x64.exe`. The original `left4dead2.exe` remains available.

## Customization

The x64 client stores settings locally in `left4dead2/cfg/config_x64.cfg` and `video_x64.txt`. Put startup commands in `autoexec_x64.cfg` in the same folder. When Steam Cloud is available, the x64 client checks `cfg/config_x64.cfg` on startup and syncs changed settings and bindings on normal exit. Video settings, startup scripts, font files and sound packs stay local. If both copies changed, sync pauses and the remote copy is saved as `cfg/config_x64.cloud.bak`.

In the example below, `Left 4 Dead 2/` is the installation folder. Both fonts and sound packs go inside its **`left4dead2/` subfolder**. Create any missing folders.

```text
Left 4 Dead 2/
├── left4dead2_x64.exe
└── left4dead2/
    ├── fonts/
    │   └── MyFont.ttf
    └── sound/reborn/loud/
        ├── gvhbox/
        └── MyPack/
            ├── name.txt
            ├── hit1.wav
            ├── kill.wav
            └── headkill.wav
```

### Custom fonts

Place `.ttf` or `.otf` files directly in `left4dead2/fonts/`. Open **Options → Enhancements → Fonts** to select and preview a font. Reopen the page to refresh the list. Select **Original** to restore the default font.

### Custom hit and kill sounds

COD MW3 is the default. If unavailable, the game uses GVHBOX. Choose and preview sounds in **Options → Enhancements → Feedback → Sound**.

Create one folder per pack directly under `left4dead2/sound/reborn/loud/`, for example `MyPack/`. Restart the game to discover new packs. The folder name identifies your selection and doubles as the menu label unless you supply `name.txt`. The bundled [GVHBOX sample](src/game/client/terror/hud/feedback/gvhbox) lives in `gvhbox/` and gets updated with the client.

| File | Purpose |
|---|---|
| `hit1.wav` | **Required** for the pack to be selectable. Plays on ordinary hits |
| `hit2.wav` through `hit8.wav` | Additional hit sounds played in rotation. Number them consecutively from 2 |
| `headhit.wav` | Nonlethal headshot |
| `kill.wav`, `headkill.wav` | Normal kill and headshot kill |
| `special.wav`, `specialhead.wav` | Special Infected kill and Special Infected headshot kill |
| `boss.wav` | Tank or Witch kill |
| `name.txt` | Optional menu label. One UTF-8 line without a BOM, up to 60 bytes. Cannot start with `#` |

Only `hit1.wav` is required. Missing sounds fall back automatically. Use **44.1 kHz, 16-bit PCM, mono WAV** clips up to four seconds each. An [offline converter](scripts/prepare-feedback.cjs) accepts stereo and other supported sample rates.

New profiles use the Full preset with hit and kill sounds enabled at 75% volume. Open **Options → Enhancements → Feedback → Sound**, choose a pack under **Sound preset** and click an event on the right to hear it. **Preview next sound** cycles through the cues. You can toggle **Hit sound** separately on this page. Turn off **Common kill sound** to mute regular and headshot kills of common infected while keeping special infected and boss kill sounds.

## Building from source

Follow the [build guide](docs/build.md) to install MSVC, Xmake and the other prerequisites. Run these commands in PowerShell 7.

```powershell
git clone --recursive https://github.com/QiaoKes/L4D2-Reborn.git
cd L4D2-Reborn
./build.ps1 dev
```

[Development Guide](docs/README.md) · [Build & Test](docs/build.md) · [Tools](docs/tools.md) · [Roadmap](docs/roadmap.md)

## License

Original contributions are licensed under [GPL-3.0-only](LICENSE) to the extent their authors can grant those rights. Valve, Turtle Rock Studios and other rights holders retain their rights in the original game code, assets and third-party materials.

See [NOTICE](NOTICE) for attribution requirements and third-party terms.

## Acknowledgments

- Thanks to **RagDoll** for L4N_Minimap 0.1.19.
- Thanks to **the Skeeto contributors** for their [incremental NAV parsing and pathfinding implementation](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation).
- Thanks to **GVHBOX** for [L4D2-Damage-Kill-HUD-Hitmarkers](https://github.com/GVHBOX/L4D2-Damage-Kill-HUD-Hitmarkers).
- Thanks to **m4a1deathDawn** for [Hit_Kill_Sounds](https://github.com/m4a1deathDawn/Hit_Kill_Sounds).
- Thanks to **[L4N](https://steamcommunity.com/sharedfiles/filedetails/?id=3558049615)**. Weapon inspection and aim-down-sights (ADS) animations made for L4N are supported.
