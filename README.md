# Left 4 Dead 2: Reborn

![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D4)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)
![DirectX 11](https://img.shields.io/badge/DirectX-11-76B900)
[![Original contributions: GPL-3.0-only](https://img.shields.io/badge/License-GPLv3-blue)](#license)
[![Latest release](https://img.shields.io/github/v/release/QiaoKes/L4D2-Reborn?display_name=release)](https://github.com/QiaoKes/L4D2-Reborn/releases/latest)

An unofficial Windows x64 modernization of Left 4 Dead 2’s Source 1 engine, focused on performance, stability and mod compatibility.

## Features

- Native 64-bit Windows client with DirectX 11 enabled by default
- Faster map loading and Workshop refreshes with large mod collections
- Built-in minimap and full-screen map with teammate markers and suggested routes
- Custom fonts for menus, the HUD and chat, with live previews
- Original gameplay, AI Director and mod load order preserved

## Getting Started

Running the client requires a legitimate copy of Left 4 Dead 2. [Download the latest release](https://github.com/QiaoKes/L4D2-Reborn/releases/latest) or clone the repository to build with MSVC and Xmake.

```sh
git clone --recursive https://github.com/QiaoKes/L4D2-Reborn.git
```

[Development Guide](docs/README.md) · [Build & Test](docs/build.md) · [Tools](docs/tools.md) · [Roadmap](docs/roadmap.md)

## License

Original contributions are licensed under [GPL-3.0-only](LICENSE) to the extent their authors can grant those rights. Valve, Turtle Rock Studios and other rights holders retain their rights in the original game code, assets and third-party materials.

See [NOTICE](NOTICE) for attribution requirements and third-party terms.

## Acknowledgments

- **RagDoll** — L4N_Minimap 0.1.19
- **[Skeeto contributors](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation)** — incremental NAV parsing and pathfinding
