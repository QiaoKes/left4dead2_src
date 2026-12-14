# 4.1 统一运行路径设计

[单入口 ZIP](architecture.md#压缩包里有什么)是目标。当前[开发构建](build.md#一键构建)仍用 `game/bin/` 和 `game/left4dead2/bin/`，不可直接安装。迁移后开发、测试和装配共享同一套相对路径，只改变根目录。开发根始终在仓库隔离目录。

已接入[路径解析](../src/public/runtime_paths.h)和 [Windows 入口](../src/public/runtime_paths_win.h)。构建 `game_runtime` 时在 game 同级生成 `runtime-layout.json`，记录目标相对路径、当前隔离目录、文件长度和 SHA-256。入口、启动器和 runtime_tests 使用同一份 Lua 表生成头文件。另建 `launcher_install` 从同一套源码生成隔离 ZIP 入口。仅此入口导出[自带模块解析函数](../src/public/runtime_host.h)，供 Tier1 和文件系统识别安装布局。两种入口均从自身路径定位，不能通过改名或放入旧目录切换布局。

## 一份路径定义

1. 在 [Xmake 装配规则](../scripts/runtime.lua)集中定义目录与模块归属，生成装配清单和编译期相对路径常量。装配和启动共用定义，避免两份手写表。
2. [入口](../src/launcher_main/main.cpp)与[启动器](../src/launcher/launcher.cpp)用同一纯函数从主 EXE 的绝对路径取得根目录，按用途解析目录。保留 Unicode，拒绝越界、截断与无效路径。无需依据位数、文件名、当前工作目录或磁盘上是否存在旧 bin 选择布局。
3. 在 [Source 文件系统初始化](../src/public/filesystem_init.cpp)集中注册路径。处理 `FileSystem_GetExecutableDir` 自动补 bin 和 `AddGameBinDir` 从内容目录派生 bin 的行为。重复初始化不叠加路径。普通模块继续使用原 Path ID，不自行拼接 bin64 或 enhanced。

| 用途 | 相对根目录的目标 | 规则 |
| --- | --- | --- |
| `EXECUTABLE_PATH` | `bin64/` | 引擎、launcher 和配套运行库 |
| `GAMEBIN` | `left4dead2/bin64/` | client、server、matchmaking。DLC 和 Mod 不提供程序搜索路径 |
| `GAME`、`MOD` | 现有 gameinfo 和会话搜索路径 | 保留 DLC、地图、散装资源、插件及服务器的优先级 |
| `DEFAULT_WRITE_PATH` | `left4dead2/` | 沿用游戏写入根，保留显式 `MOD` 操作及配对读取 |
| 增强数据 | `enhanced/packs/`、`enhanced/cache/`、`enhanced/logs/` | 分别用于增强成品、可重建索引和诊断。禁止把整个 enhanced 加到 GAME 前面 |

## 残留 DLL 与加载边界

两处旧 bin 和根目录第三方 DLL 原地保留。改目录只能解决显式定位，还须验证入口执行前的隐式导入、模块的间接依赖、延迟加载和运行时加载。

- 入口和启动器均从 GetModuleFileNameW 解析进程映像根，使用 LoadLibraryExW 加载 launcher.dll，首批依赖搜索限定于该 DLL 所在目录和 System32。开发入口仍更新进程 PATH。安装入口用 SetDefaultDllDirectories 和 AddDllDirectory 注册系统及引擎目录，启动器不将游戏根加入 DLL 搜索。安装入口下 `EXECUTABLE_PATH` 和 `GAMEBIN` 分别固定到两处 bin64。旧窄字符接口不能无损表示路径或缓冲区不足时报告错误。中文路径能否运行还取决于系统代码页，不能由宽字符解析测试推断完整兼容。
- runtime_tests 对每次显式加载回读 GetModuleFileNameW，比较实际目录。启动器另按入口的加载参数核对 tier0、vstdlib、steam_api64 的实际来源。目标按归属从指定 bin64 解析自带模块，保留系统组件、Steam 及运行库各自合法来源和原有安全检查。
- [文件系统加载](../src/filesystem/basefilesystem.cpp)在指定路径失败后会按裸文件名重试。自带模块禁用这条回退。必需模块缺失、位数错误或来源不符时停止启动，记录模块、预期路径和失败原因。入口执行前的失败由装配检查和启动测试捕获。
- 本机只读检查发现游戏根目录有 x86 `dxgi.dll`，当前 `shaderapidx11.dll` 导入同名依赖。隔离样板默认放置无效占位文件。指定 `-LegacyRoot` 后从原安装只读复制旧 bin 的 launcher、engine 和游戏 bin 的 client、server，根目录有 dxgi.dll 时也单独复制。复制前核对 PE32、x86 和 DLL 标志。这些副本只放在测试目录，不进 ZIP。实机脚本检查 DXGI 和 D3D11 是否来自 System32。不得通过批量删除旧 DLL 解决。

## 清单和缓存的边界

| 数据 | 维护者与用途 |
| --- | --- |
| 装配清单 | 构建时核对 ZIP 文件归属、相对路径、大小和摘要。不能改写运行时模块路径，不承担 Steam Build 检测或恢复 |
| 随包资源清单 | 可选。当前[材质加载器](../src/materialsystem/pbr_pack.cpp)在 `enhanced/packs/` 下只查 `local/` 和 `base/`，不自动读取 `maps/`。随包成品如有变更，升级后不得启用已撤下的条目。清单损坏时仅停用无法确认的增强 |
| 用户成品 | 每包的 [materials.kv 与 DDS](pbr-materials.md#独立增强包格式)由外部工具输出到 `enhanced/packs/local/`，按[有效来源](pbr-materials.md#选择与回退)匹配。引擎 ZIP 不写入此目录，目录缺失或为空时照常启动 |
| `left4dead2/addonlist.txt` | 沿用已有启用状态与顺序。按用户操作正常保存，扫描、索引或网络异常不能清空列表 |
| `enhanced/cache/` | 仅保存索引和依赖摘要。删除后从当前来源重建，不恢复已禁用项、不删除成品 |

## 脚本与 Mod 写入兼容

已有数据直接读写，不导入、不镜像、不按 Workshop ID 增加目录。安装和升级不能覆盖用户数据。游戏正常保存与只读挂载分别验证。

- [服务端 VScript](../src/game/server/vscript_server.cpp) 的 `StringToFile` 和 `FileToString` 使用 `DEFAULT_WRITE_PATH` 下的 `ems/`。本地主机传入 `MyMod/settings.txt` 时，建目录、写入和读回应落在 `left4dead2/ems/MyMod/settings.txt`。建目录和打开文件均显式指定同一 Path ID，保留原路径限制及尾随空字符。读取保留 16 KiB 上限，另留终止符位置，超限时关闭句柄。远程服脚本由服务器保存。[导演表](../src/game/server/terror/director_challenge.cpp)沿用原生命周期，不能代替 EMS 测试。
- [配置](../src/engine/host.cpp)与[存档](../src/engine/host_saverestore.cpp)沿用 `cfg/`、`save/`，核对已有数据、异步写入、重命名及重启读回。目录不可写时报告失败，避免误写到当前工作目录。直接操作物理目录的原生扩展和外部工具单独验证，x86 DLL 不能直接加载。
- [Workshop 同步与挂载](official-compatibility.md#只读接入顺序)分开处理。挂载、索引和增强工具不得改写源包。只有正常订阅流程按授权更新相应订阅文件。开发参数 `-readonlyaddons` 仅用于隔离读取对照，不决定模块路径或正式同步策略。

## ZIP 装配与验收

完成隔离资源准备后，在仓库根运行以下命令。只读[装配检查](../scripts/check-runtime-layout.cjs)按清单逐项核对当前程序的长度、SHA-256、AMD64 和 PE32+ 头、DLL 类型、目标目录及大小写重复，检查关键入口与模块是否齐全。`launcher_install` 依赖 `game_runtime`。打包和实机脚本使用 Release 与 x64 PowerShell，每轮换一个新的 Run 名称。

~~~powershell
xmake build -j 2 runtime_tests
xmake run runtime_tests
xmake build -j 2 launcher_install
node --test tests/runtime/check-runtime-layout.test.cjs
node scripts/check-runtime-layout.cjs release
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package-runtime.ps1 -Run sample01 -PrepareGame
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check-install-entry.ps1 -Run sample01
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check-installed-runtime.ps1 -Run sample01 -Persistence
~~~

[打包脚本](../scripts/package-runtime.ps1)在 `build/perf/install-sample01/` 新建 `install.json`、`runtime.zip` 和摘要。ZIP 只包含安装版 `left4dead2.exe` 和两处 bin64 的 30 个 DLL。逐项回读 ZIP 并核对名称、大小和 SHA-256。省略 `-PrepareGame` 时只制作样包。使用该参数时，[隔离样板](../scripts/prepare-runtime.cjs)从本仓库开发树准备 `Game Root/`，仅 VPK、WAV、VCD 共享只读资源硬链接。配置和缓存单独复制。安装、模拟缺失及损坏 client.dll、覆盖升级均在这个新目录内完成。[启动前校验](../scripts/runtime-files.ps1)拒绝两种残缺样板，不启动坏包。检查覆盖后文件摘要及配置、存档、EMS、本地增强与旧 DLL 保留情况。实测旧 DLL 时在打包命令末尾加 `-LegacyRoot 'D:\SteamLibrary\steamapps\common\Left 4 Dead 2'`，按本机实际目录替换。另起一次打包时可加 `-ChineseRoot`，改用“游戏 Game Root”。验收脚本自动识别目录，若同时存在两套根目录则拒绝启动。

[入口检查](../scripts/check-install-entry.ps1)在另一份仅含程序的“游戏 Root”目录逐次构造缺失 x64 engine、缺失 x64 client 和完整安装，保留旧目录同名文件。安装入口启动前只按指定路径检查通用必需 DLL，单独传入 `-checkinstall` 时在同一检查后立即退出，预期分别为 126、126、0。该项只验证宽字符路径与文件存在性，DLL 位数、内容及运行时依赖分别由装配检查和实机验证。

[运行测试](../scripts/check-installed-runtime.ps1)从游戏根之外启动一次街道地图，每 500 毫秒抽样核对已加载的随包模块及 DXGI、D3D11 来源，写入 `modules.json`。检查地图脚本完成标记、五张截图、进程退出码和运行后文件摘要。抽样无法覆盖短暂加载的全部模块，截图存在也不能代替画质审阅。

带 `-Persistence` 时，街道地图用[本地主机脚本](../tests/runtime/installed_ems.nut)读取已有 EMS 文本、恰好 16 KiB 的未终止文本并拒绝 16 KiB 加一字节的文件，再写入子目录并核对落盘内容。退出后重新解压同一 ZIP，比对游戏写出的配置和 EMS 摘要，第二个进程在[酒店](../tests/runtime/installed_restart.txt)只读打开该 EMS 并执行已有配置片段。两次使用不同日志，必须分别出现 `EMS_WRITE_PASS`、`EMS_RESTART_PASS` 和 `INSTALLED_CFG_PASS`。

2026-12-13 的 `m6legacy1` 在两处旧 bin 四个真实 x86 游戏 DLL 及根目录 x86 DXGI 共存时跑完以上两次游戏，均返回 0。街道留下五张截图，酒店读回通过。另用 `m6zh1` 装配含中文路径的样板，回读 31 项，入口检查实测 126、126、0。“游戏 Game Root”内的街道和酒店进程各观察到 30 个程序或系统模块，退出码均为 0，EMS 和配置读回通过。启动检查脚本直接指定单个参数，避免 Windows PowerShell 5.1 的 `Start-Process` 给原始命令行追加空格。这些结果仅覆盖对应的离线样板，未验证其他代码页、真实存档读写和订阅同步。

从空暂存目录按[目标树](architecture.md#压缩包里有什么)装配，检查必需依赖、PE 架构、重复或越界路径和大小写冲突。回读 ZIP 与构建清单逐项对照。程序 ZIP 只需根入口和两处 bin64，可另附获准的通用成品。禁止打包旧 bin、外部制作工具、第三方材质、用户成品、配置、存档、脚本数据、插件列表、源包、缓存与日志。

在隔离样板先放入已有用户文件、旧模块和原版资源，记录摘要。首次解压只替换原入口并增加项目文件。运行后再覆盖升级，分别比较安装前后和游戏运行前后的变化。分别验证无本地增强包时独立启动、旧随包成品撤下、用户成品保留和清缓存后数据完整。另测不完整解压、缺依赖、中文及空格路径和非默认工作目录。普通解压不会自动删除旧文件。

## 4.1 实施与通过条件

| 顺序 | 通过条件 |
| --- | --- |
| A 路径与装配 | 用 GoogleTest 核对相对路径、异常输入和模块归属。同步迁移开发装配、启动和测试脚本，保持隔离根 |
| B 启动 | 核对早期、间接、延迟及显式加载的实际来源。旧目录存在同名 DLL 时，缺失必需 x64 模块仍明确失败 |
| C 数据与订阅 | 复用已有配置、存档和 EMS，验证换图、重启和升级后读回。分别验证只读包、真实订阅变更和无变化重启。挂载验收不用 `-localbaseline` |
| D 集成 | 4.1 生成隔离 ZIP 样板，4.5 汇总双地图与 Mod 对照，5.9 使用完整交付包复查首次安装和覆盖升级。开发与自动化测试不写入 Steam 安装 |
