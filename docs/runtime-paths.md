# 4.1 统一运行路径设计

[单入口 ZIP](architecture.md#压缩包里有什么)是目标。当前[开发构建](build.md#一键构建)仍用 `game/bin/` 和 `game/left4dead2/bin/`，不可直接安装。迁移后开发、测试和装配共享同一套相对路径，只改变根目录。开发根始终在仓库隔离目录。

已接入[路径解析](../src/public/runtime_paths.h)和 [Windows 入口](../src/public/runtime_paths_win.h)。构建 game_runtime 时在 game 同级生成 runtime-layout.json，记录目标相对路径、当前隔离目录、文件长度和 SHA-256。入口、启动器和 runtime_tests 使用同一份 Lua 表生成头文件。当前显式选用开发目录。文件系统和实机脚本尚未切换到 bin64。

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

- 入口和启动器均从 GetModuleFileNameW 解析进程映像根。入口按开发目录生成绝对路径，使用 LoadLibraryExW 加载 launcher.dll，首批依赖搜索限定于该 DLL 所在目录和 System32。后续 Source 加载仍更新进程 PATH，启动器仍会设置工作目录和 DLL 搜索目录。旧窄字符接口不能无损表示路径或缓冲区不足时报告错误。中文路径能否运行还取决于系统代码页，不能由宽字符解析测试推断完整兼容。
- runtime_tests 对每次显式加载回读 GetModuleFileNameW，比较实际目录。启动器另按入口的加载参数核对 tier0、vstdlib、steam_api64 的实际来源。目标按归属从指定 bin64 解析自带模块，保留系统组件、Steam 及运行库各自合法来源和原有安全检查。
- [文件系统加载](../src/filesystem/basefilesystem.cpp)在指定路径失败后会按裸文件名重试。自带模块禁用这条回退。必需模块缺失、位数错误或来源不符时停止启动，记录模块、预期路径和失败原因。入口执行前的失败由装配检查和启动测试捕获。
- 本机只读检查发现游戏根目录有 x86 `dxgi.dll`，当前 `shaderapidx11.dll` 导入同名依赖。隔离模块测试检查 DXGI 和 D3D11 是否来自 System32。尚须在存在旧 DLL 的隔离样板内验证真实游戏进程，不能由文件存在推断已发生加载失败。不得通过批量删除旧 DLL 解决。

## 清单和缓存的边界

| 数据 | 维护者与用途 |
| --- | --- |
| 装配清单 | 构建时核对 ZIP 文件归属、相对路径、大小和摘要。不能改写运行时模块路径，不承担 Steam Build 检测或恢复 |
| 随包资源清单 | 位于 `enhanced/packs/`，限定当前版本的 `base/` 和 `maps/` 成品集合。覆盖升级后不启用已撤下的旧文件。清单损坏时报告并停用无法确认的增强 |
| 用户成品 | 每包的 [materials.kv 与 DDS](pbr-materials.md#独立增强包格式)由外部工具输出到 `enhanced/packs/local/`，按[有效来源](pbr-materials.md#选择与回退)匹配。引擎 ZIP 不写入此目录，目录缺失或为空时照常启动 |
| `left4dead2/addonlist.txt` | 沿用已有启用状态与顺序。按用户操作正常保存，扫描、索引或网络异常不能清空列表 |
| `enhanced/cache/` | 仅保存索引和依赖摘要。删除后从当前来源重建，不恢复已禁用项、不删除成品 |

## 脚本与 Mod 写入兼容

已有数据直接读写，不导入、不镜像、不按 Workshop ID 增加目录。安装和升级不能覆盖用户数据。游戏正常保存与只读挂载分别验证。

- [服务端 VScript](../src/game/server/vscript_server.cpp) 的 `StringToFile` 和 `FileToString` 使用 `DEFAULT_WRITE_PATH` 下的 `ems/`。本地主机传入 `MyMod/settings.txt` 时，建目录、写入和读回应落在 `left4dead2/ems/MyMod/settings.txt`。核对未显式传入同一 ID 的建目录调用，保留原路径限制。远程服脚本由服务器保存。[导演表](../src/game/server/terror/director_challenge.cpp)沿用原生命周期，不能代替 EMS 测试。
- [配置](../src/engine/host.cpp)与[存档](../src/engine/host_saverestore.cpp)沿用 `cfg/`、`save/`，核对已有数据、异步写入、重命名及重启读回。目录不可写时报告失败，避免误写到当前工作目录。直接操作物理目录的原生扩展和外部工具单独验证，x86 DLL 不能直接加载。
- [Workshop 同步与挂载](official-compatibility.md#只读接入顺序)分开处理。挂载、索引和增强工具不得改写源包。只有正常订阅流程按授权更新相应订阅文件。开发参数 `-readonlyaddons` 仅用于隔离读取对照，不决定模块路径或正式同步策略。

## ZIP 装配与验收

完成隔离装配后，在仓库根运行以下命令。只读[装配检查](../scripts/check-runtime-layout.cjs)按清单逐项核对当前程序的长度、SHA-256、AMD64 和 PE32+ 头、DLL 类型、目标目录及大小写重复，检查关键入口与模块是否齐全。Debug 用最后一条命令的 debug 参数。脚本不枚举或复制用户数据，也不生成 ZIP。

~~~powershell
xmake build -j 2 runtime_tests
xmake run runtime_tests
node --test tests/runtime/check-runtime-layout.test.cjs
node scripts/check-runtime-layout.cjs release
~~~

从空暂存目录按[目标树](architecture.md#压缩包里有什么)装配，检查必需依赖、PE 架构、重复或越界路径和大小写冲突。回读 ZIP 与构建清单逐项对照。只允许根入口、两处 bin64 和随包增强文件。禁止打包旧 bin、外部制作工具、第三方材质、用户成品、配置、存档、脚本数据、插件列表、源包、缓存与日志。

在隔离样板先放入已有用户文件、旧模块和原版资源，记录摘要。首次解压只替换原入口并增加项目文件。运行后再覆盖升级，分别比较安装前后和游戏运行前后的变化。分别验证无本地增强包时独立启动、旧随包成品撤下、用户成品保留和清缓存后数据完整。另测不完整解压、缺依赖、中文及空格路径和非默认工作目录。普通解压不会自动删除旧文件。

## 4.1 实施与通过条件

| 顺序 | 通过条件 |
| --- | --- |
| A 路径与装配 | 用 GoogleTest 核对相对路径、异常输入和模块归属。同步迁移开发装配、启动和测试脚本，保持隔离根 |
| B 启动 | 核对早期、间接、延迟及显式加载的实际来源。旧目录存在同名 DLL 时，缺失必需 x64 模块仍明确失败 |
| C 数据与订阅 | 复用已有配置、存档和 EMS，验证换图、重启和升级后读回。分别验证只读包、真实订阅变更和无变化重启。挂载验收不用 `-localbaseline` |
| D 集成 | 4.1 生成隔离 ZIP 样板，4.5 汇总双地图与 Mod 对照，5.9 使用完整交付包复查首次安装和覆盖升级。开发与自动化测试不写入 Steam 安装 |
