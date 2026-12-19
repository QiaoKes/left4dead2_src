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

The packaged game includes GVHBOX by default and [18 extra sound packs](https://github.com/QiaoKes/L4D2-Reborn/releases/tag/assets-v1). Select one in **Options → Enhancements → Sound & stats**. Keep personal edits in a separate folder because updates replace the bundled packs.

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

Open **Options → Enhancements → Feedback** and enable **Kill feedback**. Switch to **Sound & stats**, enable **Kill sound**, choose a pack under **Sound preset** and click **Preview next sound** to cycle through the cues. You can enable **Hit sound** separately on this page. Turn off **Common kill sound** to mute regular and headshot kills of common infected while keeping special infected and boss kill sounds.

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

- **RagDoll** — L4N_Minimap 0.1.19
- **[Skeeto contributors](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation)** — incremental NAV parsing and pathfinding
- **GVHBOX** — hit marker sound effects and skull icon design adapted from [L4D2-Damage-Kill-HUD-Hitmarkers](https://github.com/GVHBOX/L4D2-Damage-Kill-HUD-Hitmarkers) under the [MIT License](src/game/client/terror/hud/feedback/gvhbox/GVHBOX-MIT.txt)
- **[Hit_Kill_Sounds](https://github.com/m4a1deathDawn/Hit_Kill_Sounds/tree/v1.6.3)** — source collection for the 18 additional presets. Audio rights remain with the respective owners.
