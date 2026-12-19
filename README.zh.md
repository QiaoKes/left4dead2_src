# Left 4 Dead 2: Reborn

[English](README.md) · **简体中文**

![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%20x64-0078D4)
![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)
![DirectX 11](https://img.shields.io/badge/DirectX-11-76B900)
[![原创贡献: GPL-3.0-only](https://img.shields.io/badge/License-GPLv3-blue)](#许可)
[![最新版本](https://img.shields.io/github/v/release/QiaoKes/L4D2-Reborn?display_name=release)](https://github.com/QiaoKes/L4D2-Reborn/releases/latest)

《求生之路 2：重生》是基于原版 Source 1 引擎开发的非官方 Windows x64 客户端。项目保留原版玩法、AI 导演和 Mod 加载顺序，重点改善大量 Mod 下的加载速度与稳定性。

[下载最新版本](https://github.com/QiaoKes/L4D2-Reborn/releases/latest) · [安装与启动](#安装与启动) · [自定义配置](#自定义配置) · [开发文档](docs/README.md)

## 主要功能

- 原生 64 位客户端，默认使用 DirectX 11，优化地图加载和创意工坊刷新。
- 小地图与全屏地图显示队友位置和建议路线。
- 自定义准星支持样式、颜色和动态扩散，设置时可实时预览。
- 命中与击杀反馈支持爆头标记、连杀、分类统计和音效包。
- 菜单、HUD 和聊天共用字体设置，支持预览本地字体。

## 安装与启动

需要 64 位 Windows 和正版 Steam《求生之路 2》。

1. 退出游戏，在 [Releases](https://github.com/QiaoKes/L4D2-Reborn/releases/latest) 下载 `left4dead2-x64.zip`。同名的 `.sha256` 文件可用于校验下载。
2. 在 Steam 库中右键游戏，选择「管理 → 浏览本地文件」。将 ZIP 内容解压到能看到 `left4dead2.exe` 的目录。
3. 保持 Steam 运行，双击同级的 `left4dead2_x64.exe` 启动增强版。原版入口 `left4dead2.exe` 仍可使用。

## 自定义配置

下图中的 `Left 4 Dead 2/` 是游戏安装根目录。字体和音效都放在它下面的 **`left4dead2/` 子目录**。缺少的目录可以手动创建。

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

### 自定义字体

将 `.ttf` 或 `.otf` 文件直接放进 `left4dead2/fonts/`。打开「选项 → 增强设置 → 字体」，选择字体并预览。若页面已经打开，退出该页再进入即可刷新列表。选择「原版」可恢复默认字体。

### 自定义击杀音效

游戏发布包内含默认 GVHBOX 和 [18 套扩展音效](https://github.com/QiaoKes/L4D2-Reborn/releases/tag/assets-v1)。在「选项 → 增强设置 → 音效与统计」中切换即可。升级时会覆盖随包文件，个人修改请另建目录。

在 `left4dead2/sound/reborn/loud/` 下为每套音效新建一个文件夹，例如 `MyPack/`。重启游戏后会自动识别。游戏按文件夹名保存选择，菜单优先显示 `name.txt` 中的名称，省略时显示文件夹名。内置的 `gvhbox/` 可作为[样例](src/game/client/terror/hud/feedback/gvhbox)，升级时会随客户端更新。

| 文件 | 用途 |
|---|---|
| `hit1.wav` | **必需**，普通命中。缺少此文件时无法选择该包 |
| `hit2.wav` 至 `hit8.wav` | 普通命中变体，从 2 开始连续编号，依次轮换 |
| `headhit.wav` | 头部命中 |
| `kill.wav`、`headkill.wav` | 普通击杀、爆头击杀 |
| `special.wav`、`specialhead.wav` | 特感击杀、特感爆头击杀 |
| `boss.wav` | Tank 或 Witch 击杀 |
| `name.txt` | 可选的菜单显示名，UTF-8 无 BOM，单行最多 60 字节，不能以 `#` 开头 |

仅需 `hit1.wav` 即可使用。其余音效缺失时自动回退。请使用 **44.1 kHz、16 位 PCM、单声道 WAV**，每段最长 4 秒。其他采样率和立体声可用[离线转换工具](docs/combat-presentation.md#自定义音效)处理。

启动游戏，打开「选项 → 增强设置」，在「战斗反馈」中开启击杀反馈。切换到「音效与统计」，开启击杀音效，在「音效预设」中选择音效包，点击「试听下一种音效」依次试听。击中音效可在该页单独开启。关闭「普通感染者击杀音效」可静音小僵尸的普通击杀和爆头击杀提示，保留特感和首领的击杀提示音。

## 从源码构建

按[构建与测试](docs/build.md)准备 MSVC、Xmake 等工具后，在 PowerShell 7 中运行以下命令。

```powershell
git clone --recursive https://github.com/QiaoKes/L4D2-Reborn.git
cd L4D2-Reborn
./build.ps1 dev
```

[开发指南](docs/README.md) · [工具速查](docs/tools.md) · [技术路线](docs/roadmap.md)

## 许可

项目原创贡献在作者有权授权的范围内采用 [GPL-3.0-only](LICENSE)。原版游戏代码、资源及第三方材料的权利归 Valve、Turtle Rock Studios 和其他相应权利人所有。署名要求与第三方条款见 [NOTICE](NOTICE)。

## 致谢

- **RagDoll** — L4N_Minimap 0.1.19
- **[Skeeto 贡献者](https://github.com/regoists/Skeeto/tree/d1be947468bc16166e99fe81ebc54a982bd868c3/src/skeeto/core/navigation)** — 增量 NAV 解析与寻路
- **GVHBOX** — 命中音效与骷髅图标设计来自 [L4D2-Damage-Kill-HUD-Hitmarkers](https://github.com/GVHBOX/L4D2-Damage-Kill-HUD-Hitmarkers)，遵循 [MIT 许可](src/game/client/terror/hud/feedback/gvhbox/GVHBOX-MIT.txt)
- **[Hit_Kill_Sounds](https://github.com/m4a1deathDawn/Hit_Kill_Sounds/tree/v1.6.3)** — 18 套扩展预设的音效来源，音频权利归各自权利人所有。
