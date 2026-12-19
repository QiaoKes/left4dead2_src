# 构建与测试

仓库根目录使用 x64 PowerShell 7。准备 Git、Xmake 3.1.3、MSVC x64（支持 `/std:c++23`）、Windows 11 SDK 10.0.26100.0、Python 3.10+（含 bz2）和 Node.js。首次获取依赖和 GoogleTest 需要网络。编译与离屏测试无需登录 Steam。

## 首次构建

统一入口是仓库根目录的 [build.ps1](../build.ps1)。只编译用第一条。首次实玩时指定含原版 EXE 的只读安装根目录，已有本仓库隔离内容时直接用 `play`。脚本自动查找 PATH 和 `%LOCALAPPDATA%\l4d2-build\xmake\xmake`，也可传 `-Xmake`。Python 必须能导入 bz2。依赖脚本变化后重新准备 Win64 库、视频和物理依赖，缺件可用 `-Refresh`。

```powershell
./build.ps1 dev
./build.ps1 play -Install $Install
```

## 日常增量

```powershell
./build.ps1 play
./build.ps1 dev client -Run
./build.ps1 dev gameui
./build.ps1 debug
./build.ps1 performance -PrepareGame
./build.ps1 diagnostics -PrepareGame
./build.ps1 tests
./build.ps1 release -Package
```

| 配置 | 目的 | 编译与输出 |
|---|---|---|
| dev，play | 改完代码快速验证，play 等同 dev -Run | Release 优化，关闭链接时代码生成，使用 MSVC 增量链接 |
| debug | 断点调试 | Debug、MDd |
| performance | [性能采集](performance.md#自由实玩) | Release 优化及匹配 PDB，关闭 Tracy |
| diagnostics | 深度采集 | 同 performance，增加 Tracy 客户端和模拟追踪，先准备 [Tracy 源码](performance.md#tracy-与材质队列) |
| tests，tests-debug | 全套离线验证 | 分别用 Release、Debug，开启 GoogleTest、SDK 检查并执行分析回归和 Render Lab |
| release | 正式构建 | `/O2 /Ob3 /GL /Gw /fp:precise` 和 `/LTCG /INCREMENTAL:NO /OPT:REF /OPT:ICF`，关闭诊断选项 |

每个配置在 `build/profiles/<配置>/` 独立保存 Xmake 配置、对象和缓存。运行目录是其中的 `windows/x64/<模式>/game`，仅 debug 和 tests-debug 使用 debug 模式。`-Jobs 8` 控制并发。旧 [build-win64.ps1](../scripts/build-win64.ps1) 转发到同一入口。直接运行裸 Xmake 使用另一份配置，不能用它判断新入口部署了什么。

`play` 每次增量检查整个 `game_runtime` 依赖图。可指定 client、gameui、engine、server、materialsystem、shaderapidx11 额外核对构建源文件与部署清单。模块名不会跳过其他变化的依赖。server 在本地进图时才加载，加 -Run 自动进入旅馆首关，单独验证用 `./build.ps1 dev server`。游戏占用时先正常退出，脚本不会强杀游戏。启动参数默认无 Mod、DX11、2560×1440、300 FPS，保留认证。

部署按 SHA-256 跳过相同内容并复验变化的文件。检查本次构建标识、实际选项、运行清单与目标文件。启动后再核对新进程窗口、已加载的项目模块路径和磁盘哈希。失败时查看错误，勿手动启动残留副本。`-PrepareGame` 只准备内容，`-Install` 从原版补齐缺失资源。仓库内的隔离目录可硬链接复用只读 VPK、WAV 和 VCD，禁止原地编辑。个人配置与插件不随配置复制。首次启动由游戏生成完整视频配置，多核渲染启用值为 `-1`。

## 发布与 CI

创建标签前更新[双语发布稿](../.github/release-notes.md)中的两段版本说明，英文在上，中文在下，中间用一行 `---` 分隔，不加语言标题。工作流把两份 README 链接固定到标签对应的提交。新建 Release 和重跑同一标签的发布任务都会用该稿设置正文，重跑会覆盖在 GitHub 上手动编辑的正文。

本机和 [标签工作流](../.github/workflows/windows-release.yml) 共用 `./build.ps1 release -Package`。仅此组合生成发布 ZIP。入口构建安装启动器及完整运行时，执行布局测试和诊断模块拦截，逐项检查 ZIP 内容与 SHA-256。`dist/left4dead2-x64.zip` 和 `.zip.sha256` 用于发布，`dist/left4dead2-x64.build.json` 记录提交、工作区状态、配置、归档哈希和包内模块清单。开发目录旁的 `build-info.json` 记录开发入口对应的清单。按[共存安装](runtime-paths.md)复验安装升级。不同工具链和时间戳可能造成二进制差异。

### 版本化音效包

[音效清单](../.github/soundpacks.json)固定资源标签、ZIP 文件名、SHA-256 和数量。游戏标签工作流优先读取按摘要区分的 Actions 缓存，跨标签还会查找上次成功打包的缓存附件。都未命中才使用只读 GITHUB_TOKEN 和 gh release download，最多尝试三次。校验失败停止发布。资源标签 assets-* 不触发游戏编译。

本地默认打包只包含 GVHBOX。要复现带 18 套扩展音效的发布包，从 [assets-v1](https://github.com/QiaoKes/L4D2-Reborn/releases/tag/assets-v1) 下载 soundpacks-v1.zip，然后执行以下命令。

```powershell
./build.ps1 release -Package -SoundPacks ./soundpacks-v1.zip
```

更新时新建 assets-v2 等预发布，不覆盖旧包。ZIP 内按 left4dead2/sound/reborn/loud/HKS_名称/文件 排列，目录后缀使用 ASCII 字母、数字或下划线，每包至少有 name.txt 与 hit1.wav。只放[规范音效](combat-presentation.md#自定义音效)，不含显式目录项。上传同版本 ZIP 和 .sha256 后，将清单改为新标签、文件名、摘要与数量，再创建游戏标签。预发布不设为 Latest。

## 回归选择

以下底层命令需要在相应测试配置内执行。单独复验时，先完成 `./build.ps1 tests`，在专用 PowerShell 中设置 `$env:XMAKE_CONFIGDIR = "$PWD/build/profiles/tests"` 并确保 Xmake 和 Python 可用。

| 改动 | 最小验证 |
|---|---|
| 引擎、游戏、诊断 | `./scripts/check-analysis.ps1`，覆盖 tier0、foundation、render、vscript、vphysics、Python 与 Node |
| 渲染与画面 | [Render Lab](render-lab.md) 与受影响的渲染测试，可合用 `./scripts/check-analysis.ps1 -RenderLab` |
| 资源、布局或视频 | 分别构建并运行 `resource_tests`、`runtime_tests`、`video_tests`。视频样本用 `L4D2_TEST_MEDIA` 指向隔离 media |
| 性能报告 | [离线复验](performance.md#事件流与快速回归)，需要实测时单选对应场景 |
| 全量验收 | `xmake build -j 6` 后 `xmake test -v`，另核对跳过和禁用项 |
| 纯文档 | 检查本地链接、锚点及 `git diff --check` |

## 固定视角画面对照

先按[双地图准备](official-compatibility.md#独立目录双地图复测)生成隔离 game。运行前核对实际加载的 DLL、Shader 包与本次构建一致。

```powershell
./scripts/check-visual.ps1 -Scene street_lighting
./scripts/check-visual.ps1 -Scene street_lighting -Dx9
```

只在需要对比时运行第二条。固定同一构建、分辨率、MSAA、Mod、位置和视角。检查色差、法线、遮罩、透明和控制台错误。MSAA 改动另跑 `./scripts/check-msaa.ps1`。发布前按[共存安装](runtime-paths.md)复验。
