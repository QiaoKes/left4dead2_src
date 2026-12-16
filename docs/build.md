# Windows x64 构建与测试

构建目标为 Windows x64 的 Source 1 客户端，使用原生 DX11 和 DX9、VPhysics / IVP 及 Steamworks。编译无需安装游戏或登录 Steam，实际启动需要准备原版资源。默认使用 DX11，沿用原版视频设置。DX9 仅作手动对照。下文隔离测试不能用于验证[原版 Workshop 与自建服](official-compatibility.md#原版-workshop-与自建社区服)。

> 构建和启动均不依赖本地增强包、OpenUSD 或外部材质制作工具。安装边界见[一键构建](#一键构建)。

## GitHub Actions 打包

[Windows x64 package](../.github/workflows/windows-release.yml) 在推送 main、推送标签或手动运行时构建共存版。Windows 2025 使用 Xmake 3.1.3，复用下方一键构建和 [ZIP 装配](runtime-paths.md#zip-装配与验收)。无需安装游戏。Actions 产物 `left4dead2-x64` 中包含 `left4dead2-x64.zip` 和 `left4dead2-x64.zip.sha256`。安装使用内层程序 ZIP。

只有新标签的推送会发布 GitHub Release。标签须指向包含工作流和共存改造的提交。发布任务使用内置令牌的 contents 写权限，复核 SHA-256 后上传同一份产物。新建 Release 时自动生成说明，已有 Release 保留原说明并替换同名附件。手动运行仅打包，发布失败可重跑原标签任务。CI 不执行实机验收。

### CI 缓存

按 Windows 镜像版本和 Xmake 版本隔离缓存。C/C++ 使用 Xmake 原生编译缓存，同一工具链可复用上次提交的结果。SM5 只在生成脚本、着色器源码、外部头和组合表完全匹配时复用归档，打包仍校验目录和摘要。Xmake 包、SDK 与物理源码按依赖版本和准备脚本缓存。首次运行先填充缓存，命中情况见三个 Cache 步骤。若更换编译器或扩展着色器输入范围，记得同步更新工作流的缓存键。

## 工具链

- Xmake 3.1.3，使用近期的 xmake-repo。首次启用测试时需联网获取 GoogleTest。
- Visual Studio Build Tools 2026 的 MSVC x64/x86 工具和 Windows 11 SDK 10.0.26100.0。验证用编译器为 MSVC 19.52，工程直接传入 `/std:c++23`，并检查 `_MSVC_LANG >= 202302L`。
- 本机 Xmake 解压在用户目录。若已能运行 `xmake --version`，跳过下面这一步。命令只影响当前 PowerShell 会话。

```powershell
$env:Path = "$env:LOCALAPPDATA\l4d2-build\xmake\xmake;$env:Path"
```

## clice 代码导航

在 VS Code 中打开仓库根目录，安装推荐的 [clice 扩展](https://github.com/clice-io/clice)。工作区启用 clice 并关闭 clangd。首次检出先按下节准备构建依赖，再运行 VS Code 任务“clice: 刷新编译数据库”，或在根目录执行以下命令。

```powershell
.\scripts\update-clice.ps1
```

脚本默认生成 Release x64 游戏和测试的编译命令，可传 `-Mode debug` 切换或用 `-Xmake` 指定程序路径。编辑器配置独立保存在 `build/clice`，不改变主构建选项。增删源文件或修改 Xmake 参数后重新运行。部分旧文件使用非 UTF-8 编码，clice 对其中的非 ASCII 文本可能显示乱码或定位偏移。

## 一键构建

下方命令仅生成当前隔离开发目录。最终[共存 ZIP](architecture.md#压缩包里有什么)新增 `left4dead2_x64.exe`，自带模块改用两处 `bin64/`。当前装配与加载仍使用下表中的 `bin/`，尚未完成[路径迁移和验收](runtime-paths.md#41-实施与通过条件)。禁止把现有输出直接覆盖到 Steam 目录。

在仓库根目录使用 PowerShell 7、Git for Windows 和 Windows 自带的 tar.exe。首次运行需要联网获取依赖。脚本会初始化缺失的 `src/lib`，准备 SDK 和物理源码，然后调用 Xmake。若 Xmake 不在 PATH 中，可传 `-Xmake <xmake.exe 的完整路径>`。

```powershell
# 默认构建 Release 游戏模块
.\scripts\build-win64.ps1

# 分别构建 Release 和 Debug，运行 GoogleTest
.\scripts\build-win64.ps1 -Mode both -Jobs 6 -Tests

# 用实际安装路径替换示例，-Content 会自动启用测试
.\scripts\build-win64.ps1 -Mode both -Jobs 6 -Content 'D:\SteamLibrary\steamapps\common\Left 4 Dead 2\left4dead2'
```

`-Jobs` 控制并发数，内存不足时可降到 2。两种配置分别写入 `build/windows/x64/release/` 和 `build/windows/x64/debug/`。脚本最后保留最后一种模式的 Xmake 配置。

| 相对配置目录的路径 | 内容 |
| --- | --- |
| `game/left4dead2.exe` | 启动入口，通过 `bin/launcher.dll` 进入引擎 |
| `game/bin/` | 引擎、文件系统、DX11、DX9、界面、物理、脚本、声音、Steam API 和 D3DX9 等 DLL |
| `game/left4dead2/bin/` | `client.dll`、`server.dll`、`matchmaking.dll` |
| 配置目录本身 | 编译输出、导入库及启用的测试程序 |

[装配规则](../scripts/runtime.lua)复制二进制文件和 FFmpeg 许可说明。目录不含地图、VPK、gameinfo.txt 或原版预编译着色器。脚本不写入 Steam 安装目录，也不启动游戏。不要将生成的 DLL 与原版 x86 DLL 混用。

完整构建会执行[视频依赖准备](../scripts/prepare-video.ps1)，已有环境直接运行 Xmake 前也要先执行一次。使用固定 SHA-256 的 x64 LGPL 共享库解码原始 BIK，依赖与许可文件随 valve_avi 装入 bin64。将 `L4D2_TEST_MEDIA` 设为隔离目录的 left4dead2/media，执行 `xmake build video_tests` 和 `xmake run video_tests` 检查背景循环、片头混音与非法输入。用 `-localbaseline -profile` 在 timestamped.log 查看控制台初始化前的播放进度。

## DX11 主菜单

使用同一隔离目录中匹配的模块。禁止用遗留 DLL 代替当前分支。

先按[双地图复测步骤](official-compatibility.md#独立目录双地图复测)准备独立目录中的游戏资源，确认 Steam 已登录。关闭运行中的游戏后再重新装配。以下命令在仓库根目录执行。

```powershell
$stage = (Resolve-Path build/windows/x64/release/game).Path
$argsGame = '-game left4dead2 -localbaseline -insecure -windowed -w 960 -h 540 -novid -nojoy -nobreakpad +sv_lan 1'
$p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -ArgumentList $argsGame -PassThru -RedirectStandardOutput "$PWD/build/dx11-window.log"
$p.WaitForExit()
$p.ExitCode
Select-String -Path build/dx11-window.log -Pattern 'ShaderAPI:|DX11:'
```

默认加载 shaderapidx11.dll。确认 `-insecure` 提示后，使用左右方向键检查主菜单卡片和中文说明。可在控制台执行 `mat_setvideomode 1024 768 1`，检查改变分辨率后仍可导航。`-localbaseline` 仅用于隔离测试，跳过首次 Steam 云和文件关联选择，不修改这些偏好。启动早期日志使用标准输出，菜单和地图日志可另加 `-condebug`。

### DX11 双地图复测

先按[双地图复测步骤](official-compatibility.md#独立目录双地图复测)放好地图与 compatibility.nut。运行[双地图检查](../scripts/check-dx11-map.ps1)，可加 `-Trace` 记录首次绘制组合。手动对照用 `-Dx9`，默认使用客户端自身选择的 DX11。

```powershell
./scripts/check-dx11-map.ps1 -Trace
```

一次启动采集菜单、酒店和街道。首图可复用启动期间的 FinishedMapLoad，换图必须等待新的回执。截图等 screenshot 回执，过场和玩家出生另留稳定时间。脚本在独立目录保存日志、模块摘要和三张图，核对两次 COMPAT_PASS、移动、换图、退出码和 DX11 提交失败数。仍需打开图像检查实际场景、HUD 和漏绘。单独的 COMPAT_PASS 只验证脚本绑定与本地游戏状态。

### 固定视角画面对照

原生 MSAA 专项使用 `xmake build -j 8 render_tests`、`xmake run render_tests`，再将 release 下的 shaderapidx11.dll、materialsystem.dll、gameui.dll 同步到已有隔离 game/bin。运行 [check-msaa.ps1](../scripts/check-msaa.ps1)，仅支持部分档位时传 `-Modes 2,4`。需要两张地图 c1m2_streets 和 c1m1_hotel、可写的隔离配置及 2560×1440 窗口。脚本核对模块哈希、设备档位、视角、保存、重启和换图，输出截图、日志和 summary.csv。Test_VideoAA 仅在 -localbaseline 和 -testscript 同时存在时调用菜单共用设置函数。控件操作需单独复核。

先完成隔离资源和匹配构建。街道对照使用同一份 `tests/runtime/street_lighting.txt`，固定曝光和颗粒设置，记录五次取景、模块哈希、截图和退出码。

```powershell
./scripts/check-visual.ps1 -Scene street_lighting
./scripts/check-visual.ps1 -Scene street_lighting -Dx9
```

[共存装配与升级](runtime-paths.md#zip-装配与验收)使用独立隔离目录。`check-addon-refresh.ps1` 和 `check-c1-addon-cycle.ps1` 使用 PowerShell 7 和支持 `node:zlib.crc32` 的 Node.js，分别在新安装样板执行。完整增强预览和画质档位操作见 `git show a2468fb:docs/build.md`。

## DX11 材质预览

历史步骤见 `git show 3b18b7c:docs/build.md`。原生分支已删除 `-dx11preview` 和 `-dx11snapshot` 专用循环。材质对照使用上方固定视角及 [Render Lab](render-lab.md)。

手动对照 DX9 时将上述 `-ArgumentList $argsGame` 改为 `-ArgumentList "$argsGame -shaderapi shaderapidx9.dll"`。指定错误的模块或无效硬件适配器应返回非零退出码，不会自动切到 DX9。复测地图时使用[带脚本的 DX9 命令](official-compatibility.md#独立目录双地图复测)。

## 手动构建与分模块调试

运行以下完整构建命令前，先准备好下文的 `src/lib` 及物理源码。

```powershell
.\src\lib\prepare-win64.ps1
.\src\ivp\prepare-physics.ps1
xmake f -y -p windows -a x64 -m release --game=y --tests=n --sdk_checks=n
xmake build -j 6 game_runtime
```

调试单个模块可将 `game_runtime` 换为 `engine`、`client`、`server`、`vphysics`、`shaderapidx11` 或 `shaderapidx9`。完成后再次构建 `game_runtime` 更新装配目录。若只检查最小工具链，无需准备游戏依赖。

```powershell
xmake f -c -p windows -a x64 -m release --game=n --tests=n --sdk_checks=n
xmake -v tier0
```

## 依赖仓库与 Git LFS

`src/lib` 来自 [QiaoKes/left4dead2_libs](https://github.com/QiaoKes/left4dead2_libs)，由主仓库的 Git 子模块指针固定版本。首次检出或从旧地址切换时，在主仓库执行以下命令。只有还原旧版 LFS 文件才需要 Git LFS。

```powershell
git submodule sync -- src/lib
$oldSkip = $env:GIT_LFS_SKIP_SMUDGE
try {
    $env:GIT_LFS_SKIP_SMUDGE = '1'
    git submodule update --init -- src/lib
} finally {
    $env:GIT_LFS_SKIP_SMUDGE = $oldSkip
}
.\src\lib\prepare-win64.ps1
```

依赖提交 [f8485b4](https://github.com/QiaoKes/left4dead2_libs/commit/f8485b44883de49591bd2d0a166f8bb66efc3d35) 将 `.gitattributes` 恢复为普通文本。以上命令跳过历史 LFS 库，可按需运行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 取回旧 x86 导入库。

已抽查 `src/lib/public/tier0.lib` 为 x86。x64 工程使用 Xmake 的 `add_deps("tier0")` 链接本次生成的导入库，不将整个预编译目录加入搜索路径。接入其他模块时先核对每个库的目标架构。

### 物理和音频

[物理准备脚本](../src/ivp/prepare-physics.ps1)从 [WOA 的固定提交](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a) 导出 IVP 和 VPhysics，保留许可文件。优先使用含该提交的相邻检出，否则从 GitHub 拉取。也可为一键脚本指定 `-PhysicsRepository` 路径或 Git 地址。源码缓存在被忽略的 `src/ivp/vendor/`。若缓存不完整或版本不同，请先将其移出再重试。

语音使用源码编译的 Speex，MP3 使用 minimp3。缺少 x64 Bink 时跳过相关视频，未接入旧 AVI 和 TrackIR 组件。两个后端均不需要 DXVK。DX11 链接 Windows SDK 的 d3d11、dxgi。DX9 着色器继续使用安装资源中的 .vcs，旧预览 FXC 规则已移除。2.1 的资源复制由 `dx11.blit` 规则在构建时调用 Windows SDK x64 的 `fxc.exe`，为 DLL 和渲染单测分别生成 VS/PS 头文件。运行时无需编译。[`dx11.sm5`](../src/materialsystem/shaderapidx11/native_sm5.lua) 也在构建时按 [离线变体约定](dx11-rebuild.md#shader-迁移约定)生成原生材质程序表。运行时 D3DCompiler 只用于反射 VS 输入。

### 可选的 x64 SDK 检查

准备脚本从 Valve Source SDK 2013 和 Microsoft.DXSDK.D3DX 获取固定版本文件，校验 SHA-256，输出到 `src/lib/win64/`。其中 `lib/` 用于链接，`bin/` 存放运行库，`licenses/` 保留许可说明。先完成准备步骤再运行以下命令。

```powershell
xmake f -c -y -p windows -a x64 -m release --game=n --tests=y --sdk_checks=y
xmake build win64_sdk_tests
xmake run win64_sdk_tests
```

测试使用项目的 Steam 头文件和 `VERSION_SAFE_STEAM_API_INTERFACES`，验证客户端和服务端初始化入口、上下文所需符号能链接并加载，不调用 Steam 初始化。旧库与新库的导出集合不同，客户端仍需核对接口版本。另两个用例检查 D3DX9 版本及 JPEG 解压结构体兼容性。JPEG 使用 Xrepo 的 libjpeg-turbo 3.1.4+1（JPEG 6 ABI），与引擎的 `JPEG_LIB_VERSION=62` 对齐。

## Render Lab

见[基础版离屏检查](render-lab.md)。

## GoogleTest

```powershell
xmake f -c -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y
xmake build -j 6
xmake test -v
xmake run tier0_tests --gtest_filter=Tier0.AtomicOperationsCross32BitBoundary
```

将模式替换为 `debug` 即可验证调试版本。配置命令的 `-c` 清除旧配置，构建时的 `-r` 强制重编译。日常迭代可省去这两个选项。`xmake test -v` 可能触发其他目标重编译。小改动优先构建并运行受影响的测试目标，直接运行已有测试程序前确认它和相关 DLL 已更新。需要逐个查看全部用例时运行 `xmake run tier0_tests`。Xmake 汇总中的一个测试项对应一个 GTest 可执行程序，实际用例数看 GTest 输出。

[测试配置](../tests/xmake.lua) 固定 GoogleTest v1.17.0，通过 Xrepo 的原生 Xmake 配方构建，使用 `gtest_main`。测试程序链接本仓库生成的 DLL 导入库。新增用例时优先扩展对应模块的测试，使用标准 GTest 断言和筛选参数。

运行 `xmake test -v` 前可将环境变量 `L4D2_CONTENT` 指向含 `pak01_dir.vpk` 和 `maps/c1m1_hotel.bsp` 的目录。着色器测试还读取同级 `hl2/shaders/fxc/`。未设置时会跳过这两项，其他用例仍会运行。自动化验证覆盖缓存高位 ID、VPK 覆盖与卸载、模型布局、物理、脚本、音频、模块加载及接口查询。Steam 检查不登录账号，地图和 Shader 文件头检查不涉及游戏渲染。

## tier0 差异与复核

源文件清单见 [tier0/xmake.lua](../src/tier0/xmake.lua)。对照 [原始 VPC](../src/tier0/tier0.vpc) 和 [参考 Fork 的 tier0 配置](https://github.com/stephen-cusi/left4dead2_src/blob/24f62787776a038b0f97eaa0375be46762b2bd2a/src/tier0/CMakeLists.txt) 时，注意以下差异。

- Windows x64 复用参考提交的部分数学函数、CPUID、64 位对齐、线程与内存适配。没有引入 ARM64 专用依赖。与原 VPC 一样，`tier0` 不编入 `memoverride.cpp`。
- x64 下关闭旧小块堆和 dlmalloc，使用动态 CRT（Release 用 MD，Debug 用 MDd）。后续模块需保持同一配置下的运行库一致，并验证跨 DLL 分配释放。
- 使用 Windows SDK 资源头。第一阶段关闭 RAD Telemetry 和 ETW，Pentium 4 性能计数器使用现有空实现。保留断言对话框和小型转储，只有 `minidump.cpp` 使用 `/EHa`。
- 在 VS 开发者终端运行以下命令。预期机器类型为 `8664`，映像为 PE32+，测试框架不应出现在 DLL 依赖中。

```powershell
dumpbin /headers build\windows\x64\release\tier0.dll
dumpbin /dependents build\windows\x64\release\tier0.dll
dumpbin /exports build\windows\x64\release\tier0.dll
```
