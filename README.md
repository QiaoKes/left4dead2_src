# Left 4 Dead 2: Reborn

An unofficial Windows x64 modernization of Left 4 Dead 2’s Source 1 engine, built with C++23 and Xmake. Native DirectX 11 is the default. The project aims to improve performance and stability with large mod collections while preserving the original AI Director, gameplay and mod behavior.

```sh
git clone --recursive https://github.com/QiaoKes/L4D2-Reborn.git
```

[Development guide](docs/README.md) · [Tools](docs/tools.md) · [Build and test](docs/build.md) · [Roadmap](docs/roadmap.md)

## License

Original contributions owned by this project are licensed under the
[GNU General Public License, version 3 only](LICENSE). Under section 7(b),
you must preserve the reasonable author attributions in the Acknowledgments
below when distributing those contributions or modified versions of them.

Valve, Turtle Rock Studios and other third-party material remains subject
to its respective terms. This notice grants no rights to the game or its
assets. The combined client is for local development pending a review of
distribution rights and license compatibility.

## Acknowledgments

Thanks to RagDoll for L4N_Minimap 0.1.19 and to the
[Skeeto contributors](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation)
for the incremental NAV parser and route planner. We adapted both for
the native x64 HUD and added a cached map texture.
