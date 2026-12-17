# Left 4 Dead 2

A Windows x64 modernization of Left 4 Dead 2’s Source 1 engine, built with C++23 and Xmake. Native DirectX 11 is the default. The project aims to improve performance and stability with large mod collections while preserving the original AI Director, gameplay and mod behavior.

```sh
git clone --recursive https://github.com/QiaoKes/left4dead2_src.git
```

[Development guide](docs/README.md) · [Build and test](docs/build.md) · [Roadmap](docs/roadmap.md)

## Material research credits

Thanks to [xoxor4d](https://github.com/xoxor4d) for [L4D2 RTX](https://github.com/xoxor4d/l4d2-rtx) and its [Base Remix Mod](https://github.com/xoxor4d/l4d2-rtx-base-mod). We studied their rendering and material setup for our [courtyard comparison](docs/courtyard-surface.md). This project does not bundle their assets or require RTX Remix.
