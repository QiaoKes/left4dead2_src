# Left 4 Dead 2: Reborn

An unofficial Windows x64 modernization of Left 4 Dead 2’s Source 1 engine, built with C++23 and Xmake. Native DirectX 11 is the default. The project aims to improve performance and stability with large mod collections while preserving the original AI Director, gameplay and mod behavior.

```sh
git clone --recursive https://github.com/QiaoKes/L4D2-Reborn.git
```

[Development guide](docs/README.md) · [Tools](docs/tools.md) · [Build and test](docs/build.md) · [Roadmap](docs/roadmap.md)

## License

L4D2 Reborn is an unofficial project for local development and testing.
Running the client requires a legally acquired copy of Left 4 Dead 2.

Valve, Turtle Rock Studios and other rights holders retain their respective
rights in the original game code, assets and other third-party materials.
Their terms continue to apply. This project grants no additional rights to
use or redistribute those materials or the combined client.

Contributors license their original work on L4D2 Reborn under the
[GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`),
to the extent they have the right to do so.

### Attribution under GPLv3 section 7(b)

This additional term applies only to contributions whose source files
refer to this section, and only where their copyright holders authorize it.
When distributing those contributions or modified versions of them,
preserve the applicable author attributions in the material or in the
appropriate legal notices of the work containing it.

- **Project contributions** — L4D2 Reborn contributors.
- **Minimap navigation adaptations** — RagDoll (L4N_Minimap 0.1.19) and the Skeeto contributors.

The second credit applies only to the navigation adaptations identified
in the [minimap credits](src/game/client/terror/hud/minimap/CREDITS.txt).
No title screen, menu credit or endorsement is required.

## Acknowledgments

Thanks to RagDoll for L4N_Minimap 0.1.19 and to the
[Skeeto contributors](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation)
for the incremental NAV parser and route planner. We adapted both for
the native x64 HUD and added a cached map texture.
