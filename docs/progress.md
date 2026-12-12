# 开发进度

## 当前状态

截至 2026-12-12，已完成[第一阶段 1.2](roadmap.md) 的 Windows x64 编译和链接验收。Release 和 Debug 各通过 66 项离线测试。下一步验证 DX9 实际运行。命令见 [构建与测试](build.md)。

| 工作项 | 状态 | 证据或待解决问题 |
| --- | --- | --- |
| 技术选型与文档 | 已完成 | [技术路线](roadmap.md) |
| 参考 Fork 调研 | 已完成静态检查 | [参考提交 24f6278](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a)，未独立复现构建 |
| Xmake 与 tier0 | 已验证 | Windows x64、MSVC 19.52、C++23，Debug 和 Release 均生成 DLL 及导入库，均通过 7 个 tier0 用例 |
| 基础库与第三方依赖 | 已接入 | 自编译 tier1 至 tier3、mathlib、vstdlib、gcsdk 和 bzip2。Steam API x64、D3DX9 和 JPEG 有独立检查。IVP 与 VPhysics 使用固定提交的外部源码 |
| x64 DX9 客户端 | 两种配置已验证 | 每种配置自动装配 1 个 EXE 和 28 个 DLL，离线加载和接口查询通过 |
| Mod、性能与真实 Steam 联机 | 未验证 | 分开记录本地资源加载、Workshop、好友大厅及原版服务器结果 |
| DX12 | 未开始 | 等待可复现的 DX9 运行基线 |

## 下一步

1. 进入 1.3，在独立运行目录配置原版资源路径，不覆盖 Steam 安装。验证无 Mod 时可进入 DX9 主菜单。
2. 加载 `c1m1_hotel`，核对渲染、碰撞、音频、脚本、存档、换图和退出，记录警告与崩溃栈。
3. 在 1.4 分别验证资源 Mod、Workshop、好友大厅和原版服务器互通。

## 开发记录

### 2026-12-12 · 1.2 全量构建与离线验证

- **入口** [一键脚本](../scripts/build-win64.ps1)准备 x64 SDK、物理源码和 Xrepo 包，按配置调用 Xmake。引擎与游戏使用 MSVC 19.52、C++23、动态 CRT。参考工程仅用于移植和提取固定物理源码，无需同时运行 CMake。
- **构建** 设置 `$env:L4D2_CONTENT` 为原版 left4dead2 目录，运行 `.\scripts\build-win64.ps1 -Mode both -Jobs 9 -Tests -Content $env:L4D2_CONTENT`。Release 和 Debug 均完成链接和自动装配，各运行 9 个 GoogleTest 程序、66 项通过，无跳过。另用独立输出目录验证 `--game=n` 的 tier0 干净构建，编译命令含 `/std:c++23`。运行目录测试从 `game/bin` 和 `game/left4dead2/bin` 加载全部 28 个 DLL，包含引擎、客户端、服务端及匹配接口。
- **架构** 使用 `dumpbin /headers` 和 `dumpbin /dependents` 检查 Release 和 Debug 目录。每套 29 个文件均为 AMD64 PE32+。启动 EXE 不直接导入 tier0。launcher、engine、gameui、client、server 和 matchmaking 均导入 steam_api64.dll。shaderapidx9 导入 d3d9.dll 和 d3dx9_43.dll。
- **资源** 使用 Steam 构建 23990068 的原版资源，验证酒店地图 BSP、VPK 内 MDL 和 VTF，以及 infected_ps30、lightmappedgeneric_vs30、engine_post_ps20b 三个 .vcs 头。另用自建小型 VPK 回归同名资源优先级、定位与卸载。未修改游戏安装目录。
- **改动** 原生 Windows fibers 用于协程。修正 Win64 窗口回调、GameUI 句柄、启动器 PATH 和服务端 string_t 宽度断言。保留旧模型字段布局及网络位流。脚本自动嵌入 Squirrel 源文件，语音使用原 Speex，MP3 改用 minimp3。
- **限制** 仍有旧代码指针转换、宏重定义等警告。Bink、AVI 和 TrackIR 缺少配套 x64 组件，未验证相关功能。未运行主菜单、实际渲染、存档、多人会话、Workshop 或性能测试。

### 2026-12-12 · 1.2 分模块构建和集成

- **来源** 参考 [WOA 24f6278](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a) 的 Windows x64 文件清单、IVP、VPhysics、模型布局、VGUI 面板句柄、SSE 和 MP3 适配。根据原版 VPC 恢复游戏协调器和匹配任务。主工程直接使用 Xmake，未接入离线 Steam 库或 DXVK。
- **分工** 基础库和引擎、物理和服务端、渲染和 UI 各自使用独立配置与输出目录。主构建负责共享代码、资源、客户端、匹配模块、启动程序及运行目录。
- **阶段验证** Release 下 `xmake -j 4 filesystem_stdio`、`xmake -j 4 datacache`、`xmake -j 4 launcher_main`、`xmake -j 2 matchmaking` 已通过。真实 VPK 读取得到 MDL 和 VTF 文件头，散装地图 `maps/c1m1_hotel.bsp` 返回 VBSP 标记。此项只验证文件访问。
- **发现** 原版 Win64 CPUID 返回失败使 VPhysics 加载时报告不支持 SSE。改用 MSVC 内置指令识别 CPU 能力。数据缓存客户端 ID 改用指针宽度，并修复带通知的回收路径遗留快速查找记录的问题。回归覆盖高 32 位不同的 ID 和帧锁。

### 2026-12-12 · 基础库与物理依赖复核

- **基础库** 对照 WOA `24f6278` 的 CMake 清单，tier1 需要 tier0 和 Rpcrt4，vstdlib 需要 tier0、tier1、odbc32 和 odbccp32，mathlib 依赖 tier0。暂未发现需要额外采购或下载的第三方库，实际编译仍待验证。
- **物理** 对比两仓库 `src/public/vphysics_interface.h` 和 WOA 的接口注册，三个版本均对应 `VPhysics031`、`VPhysicsCollision007`、`VPhysicsSurfaceProps001`。接口版本相同不能证明行为一致。核实来源与许可后，先验证碰撞、布娃娃、物理休眠和旧地图加载。
- **后续模块** 参考分支的 bitmap 在 x64 下改用 stb_dxt 处理部分纹理压缩。原版 `snd_dma.cpp` 动态加载 vaudio_miles，需单独验证 x64 音频与语音。两者都不阻塞当前基础库阶段。

### 2026-12-12 · Windows x64 外部依赖

- **变更** 依赖分支 `codex/win64-dependencies` 的 `f8485b4` 提供 Steam API 和 D3DX9 准备脚本。全新检出已通过脚本验证。主工程增加可选的 [GTest 检查](../tests/win64_sdk_tests.cpp)。
- **验证** 见 [构建与测试](build.md)。开启 `--tests=y --sdk_checks=y` 后，Debug 和 Release 均通过 6 个 tier0 用例与 3 个 SDK 用例。`dumpbin /imports` 确认测试程序导入 `steam_api64.dll` 和 `d3dx9_43.dll`。未验证 Steam 登录、服务器、Workshop 或游戏画面。
- **剩余依赖** `dumpbin /headers` 确认旧 jpeglib、D3DX9、fileextd、mss32 和 binkw32 库是 x86。后续核对 fileextd 的系统 SDK 替代方案、Miles 和 Bink 的实际需求。Protobuf 需匹配生成代码与运行库版本，先核实哪些客户端目标需要它。IVP 和 VPhysics 仍缺实现。

### 2026-12-12 · 1.2 客户端编译范围初查

- **规模** 静态统计参考分支 `24f6278` 的 `src/**/CMakeLists.txt`，排除专服启动目标、空渲染后端及 ARM64 专用 minimp3，计 56 个库或程序定义。包含 Steam 占位库、protoc 和嵌套 Shader 目标。该数量只用于估算范围，尚未核实最小链接闭包。
- **基础库** 对照参考分支的 `src/tier1/CMakeLists.txt`，Windows 清单有 37 个 C++ 源文件，依赖 tier0 和 Rpcrt4。优先验证容器的 64 位元素对齐、符号表与位流兼容性。
- **依赖检查** 执行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 后，用 `dumpbin /headers src/lib/public/steam_api.lib` 确认机器类型为 `14C (x86)`。参考工程使用 `NO_STEAM` 和 `stub_steam`，无法证明真实 Steam x64 可链接或联机。

### 2026-12-12 · 统一仓库地址

- **变更** 根目录 README 的递归克隆命令指向 `QiaoKes/left4dead2_src`，与本地 origin 一致。子模块使用 `QiaoKes/left4dead2_libs`。

### 2026-12-12 · 系统工具链和依赖仓库

- **系统安装** 使用 WinGet 安装 Visual Studio Build Tools 2026、MSVC x64/x86 和 Windows SDK 26100。`vswhere` 检测到两个组件，Build Tools 版本为 18.13.12503.80。WinGet 提示重启，未重启。安装日志中 DCAT 更新注册同步遇到访问拒绝，编译与链接未受影响。
- **依赖** [子模块配置](../.gitmodules) 已切换为 `QiaoKes/left4dead2_libs`，锁定提交仍为 `3bd99127aac44bdfc7ad235840b7a8f47c285880`。已还原 LFS 属性文件和样本 `public/tier0.lib`，`dumpbin /headers` 确认为 x86，其余对象按需下载。
- **验证** 无需指定便携 SDK，Xmake 自动选择系统 VS 2026。按 [构建与测试](build.md) 分别重编译、运行 Debug 和 Release，两种配置均通过所有 6 个 GTest 用例。

### 2026-12-12 · 1.1 首个 x64 DLL 与 GoogleTest

- **变更** 新增根目录及 tier0 的 Xmake 配置。参考 Fork `24f6278` 适配指针宽度、对齐、CPU 查询和原子操作，处理 C++23 兼容问题，使用 SSE 控制浮点异常。x64 采用动态 CRT，暂不启用旧小块堆、dlmalloc、ETW 和 RAD Telemetry。
- **测试** 按项目要求统一使用 GoogleTest v1.17.0，移除临时独立测试入口。用 `xmake test` 运行测试目标，用 `xmake run tier0_tests` 核对 6 个用例，覆盖高位地址对齐、64 位原子操作、内存分配、线程局部整数、浮点控制与取整。
- **验证** Xmake 3.1.3、MSVC 19.52、Windows SDK 10.0.26100.0。首次使用用户目录工具链，配置时追加 `--sdk="$env:LOCALAPPDATA\l4d2-build\Contents"`。已核对 `/std:c++23`、`_MSVC_LANG=202302`、PE32+、AMD64 和导出符号。
- **范围** 仅验证了 tier0 及其测试程序。没有引入参考分支的离线 Steam 实现，未运行客户端、Mod 或联机测试。

### 2026-12-12 · 建立项目基线

- **决策** 采用 Xmake 管理主工程，以 C++23、Windows x64、原生 DX9 为第一阶段，后续直接开发 DX12。保留原版 Mod 与 Steam 联机作为兼容目标。
- **调研** 本仓库基线为 `c6e36f8`。参考分支 `port/woa-arm64` 增加了 x64 DX9 客户端预设、物理实现和测试。其默认 C++14 与离线 Steam 配置和本项目目标有差异。
- **检查** `git submodule status` 显示 `src/lib` 未初始化。`Get-Command xmake,cl` 在当前终端未定位到可执行文件，尚未确认系统安装情况。
- **验证范围** 仅完成静态检查及文档整理。未运行本仓库的编译、游戏、性能或联机测试。

## 后续记录模板

按日期倒序添加。相同日期的相关工作可合并。

```markdown
### YYYY-MM-DD · 阶段与任务

- **变更** 涉及的模块、提交或专题文档，必要时写明决策原因。
- **验证** 环境、实际命令或操作、结果及关键指标。
- **阻塞与未验证项** 复现条件和影响范围。
- **下一步** 一个可执行任务及其通过条件。
```
