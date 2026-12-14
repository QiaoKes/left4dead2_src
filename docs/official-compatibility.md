# 官方版本兼容性专项

> 基础分支保留工程机制。涉及增强画质、旧样例及旧测量数据的段落仅作历史参考，当前执行范围见[迁移清单](foundation.md)。

首轮使用 Steam App 550 的 Build `26770911`、PatchVersion `2.2.4.3`。版本取自安装清单和 `steam.inf`。客户端日志中的引擎 Build 是另一个编号。验收进度见[开发记录](progress.md)。

## 原版 Workshop 与自建社区服

本地增强版使用现有 L4D2 安装和订阅。保留[客户端认证](../src/engine/cl_steamauth.cpp)、[服务端认证](../src/engine/sv_steamauth.cpp)和原有连接检查。仅连接自己管理、明确为非 VAC 的指定服务器。社区服名称不能证明安全状态。官方服、其他公共服务器、自动匹配和独立应用发行不纳入验收。若未来改变分发范围，另行核实[代码和资源权限](https://partner.steamgames.com/doc/sdk/uploading/distributing_source_engine)。

### 只读接入顺序

本节描述[单入口替换](architecture.md#目录与写入边界)后的同步与挂载目标。开发版现有能力和限制见[只读挂载开发对照](#只读挂载开发对照)。

1. Steam 管理 L4D2 订阅。x64 客户端沿用 Steamworks 查询、下载和更新，处理退订，不依赖另一个客户端。复用 `left4dead2/addonlist.txt` 和会话排序，用户更改启用状态时按原规则保存。清单缺失或过期时提示确认，不默认启用全部订阅。
2. [插件管理](../src/engine/filesystem_engine.cpp)将订阅同步、用户选择和挂载分开。只在正常订阅同步时更新对应文件。挂载、索引和材质增强只读已完成的包，不移动、清理或改写源包，不加载包内原生模块。自动化测试只用隔离样例。
3. 启动时快速核对本地变化，手动刷新或收到订阅变化时重新核对。更新中或不完整的包暂缓处理，明确提示。生效资源发生变化时停用对应过期增强，保留用户的新资源。需要时在游戏外重新核对并制作受影响的条目，游戏内不做转换。

### 只读挂载开发对照

隔离开发版可用 `-readonlyaddons "E:\样例目录\left4dead2"` 指向本机盘符下的绝对目录。该目录应包含 `addonlist.txt` 和 `addons/`。保持 `-game` 指向隔离游戏目录，移除 `-localbaseline`，否则不会挂载。以独立样例启用 `"workshop\123.vpk" "1"`、禁用 `"other.vpk" "0"`，核对 `Addons: read-only list`、`show_addon_load_order` 和实际资源。断开连接后用 `update_addon_paths; mission_reload` 复查调整顺序、同名更新和禁用最后一包，比较源目录前后的文件清单与摘要。

- [引擎](../src/engine/filesystem_engine.cpp)只接入清单中启用的独立 VPK，沿用战役、模式和服务器限制。源目录不注册为文件搜索或写入目录。该模式跳过移动、清理、写回、云配置同步和订阅下载，菜单不再为初始空下载队列重复刷新。手动刷新仍重新挂载。
- [目录检查](../src/engine/readonly_addons.h)只接受根目录或 workshop 子目录下的 v1 单文件包，目录树上限 64 MiB，检查条目和内嵌数据范围。写入中的文件、缺失文件和不支持的包会记录跳过。没有全量校验内容 CRC。`accepted` 是通过预检并提交挂载的数量，最终顺序以实际挂载和会话筛选为准。
- 开发参数依赖指定目录内已有的启用清单。菜单不负责修改外部清单。尚未核对在线订阅版本、跨启动索引、不同路径相同内容、散装插件及所有旧文件名编码。隔离样例与真实订阅分开记录。

运行 `./scripts/check-visual.ps1 -Scene pbr_world -ConflictFixture -PrecacheTrace -NoSoundPrecache` 时，[隔离脚本](../scripts/check-visual.ps1)用已有的 `pbr-world-vtf` 与 `pbr-world-1k-base` 样本构造只替换贴图的 Workshop 目录包和低优先级手动包。另列出一个缺失包和一个有效载荷截断的包。脚本核对两包通过、两包跳过、源目录摘要不变，以及庭院 VTF 的实际胜出和被覆盖包。可在日志检索 `VPK_SOURCE` 和 `Addons: skipped VPK`，按 `missing`、`busy`、`unsupported_version`、`invalid_tree_or_payload` 等原因排查。该样例只验证本地目录，不涉及真实订阅。音频停用的判断边界见[预缓存诊断](mod-stability.md#预缓存诊断)。

#### 刷新、撤包与恢复

只读模式打开清单时仅允许其他读取者共享文件，确认无写入冲突后再读入 `addonlist.txt`。外部程序仍在写、文件暂时缺失或内容尚未写完时保留当前挂载及元数据，日志输出 `refresh deferred, retained=N`。下一次手动刷新重新读取。完整的空清单、全部开关为 0 或显式 `unload_all_addons` 仍会卸载。单个 VPK 缺失或损坏仍按包跳过，清单有效时不能据此保留已经禁用的项目。

[清单预检](../src/engine/readonly_addons.h)只用于开发参数 `-readonlyaddons`。按原版写出的平面 `AddonList` 读取，接受 0 和 1、引号、行注释与空白。快照上限 4 MiB。拒绝嵌套、条件、包含指令、超长或缺失的键值，避免原生解析错误后使用残缺列表。随后由 KeyValues 解析，核对实际项目数量。未改动常规插件管理和联机限制。

用[全新安装样板](runtime-paths.md#zip-装配与验收)和已有 `pbr-world-vtf`、`pbr-world-1k-base` 两个隔离包执行[菜单刷新回归](../scripts/check-addon-refresh.ps1)。先运行 `./scripts/package-runtime.ps1 -Run refresh01 -PrepareGame`，再运行 `./scripts/check-addon-refresh.ps1 -Run refresh01 -Extended`。仅测试脚本修改私有样板的清单，结束后比对清单内容、目录文件数和两个 VPK 的摘要。`m5refresh1` 已核对初始顺序、截断和缺失时保留两项、换序、全部禁用、恢复及显式卸载。

扩展样板 `m5ext1` 十段日志中的挂载顺序和元数据数量均符合预期。清单截断、缺失、写入占用、包含指令、超过 4 MiB 均保留原来两项。换序后手动包排在 Workshop 样例之前，禁用和卸载后均为零项，重新启用后顺序恢复。两个源 VPK 摘要未变。该回归只验证菜单挂载顺序和元数据，换图后实际资源绑定需另验。

#### 同进程切换与街道往返

准备上述两个样例和 `build/perf/courtyard-packs/channels-v1/bc4-half/local/materials.kv`。用新编号依次执行 `./scripts/package-runtime.ps1 -Run c1swap2 -PrepareGame`、`./scripts/check-c1-addon-cycle.ps1 -Run c1swap2`。[切换脚本](../scripts/check-c1-addon-cycle.ps1)只在断开后改私有清单，再刷新挂载。街道经酒店返回时保持手动包优先。[日志检查](../scripts/c1-addon-evidence.cjs)逐段核对地图、挂载顺序、庭院同镜位截图、显式重载后的 VMT、VTF、实际胜出包、摘要和增强决策。

样板 `c1swap1` 在同一进程加载六次地图，五次街道检查各记录两次相同的 VTF 胜出结果。初始与恢复时 Workshop 样例的 VTF 配合手动包的 VMT，摘要为 `22f2a58a`。换序后及跨图返回时两者都来自手动包，摘要为 `a6094c9b`。上述四段均拒绝旧增强。禁用两包后原版摘要 `ba497290` 命中本地增强。退出码为 0。该样板未覆盖真实订阅、存档读回或不执行材质重载时的自动更新。

#### Patch 引用的额外 VTF 被单独替换

先按[独立 DDS 对照](courtyard-surface.md#独立-dds-对照)准备 `sample-v1`。在 PowerShell 7 下运行样例生成器（`../tests/runtime/courtyard-overrides.cjs`）。每次新建样例换一个名称，已有 `extra-v1` 时跳过首行。两次使用同一份增强清单，仅切换只读挂载根。

~~~powershell
node tests/runtime/courtyard-overrides.cjs sample-v1 extra-v1
$p = 'build/perf/overrides-extra-v1'
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -ReferenceRoot "$p/extra" -PbrPackRoot "$p/extra" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -ReferenceRoot "$p/replaced" -PbrPackRoot "$p/extra" -DdsExpected fallback
~~~

两次街道庭院运行的 `hashes.csv` 所列六个 DLL 摘要一致。两份 `addons/test.vpk` 内的 `concrete_floor_02.vmt` 都是 Patch（CRC32 `b9956c4a`），包含同一份 `test_parent.vmt`（`1e6629e1`）。父材质仍使用 `left4dead2/pak01_dir.vpk` 的主贴图 `concrete_floor_02.vtf`（`46e86153`）。只有父材质的 `$albedo` 引用的 `test_albedo.vtf` 内容改变。下表目录均在 `build/perf/` 下。

| 证据目录 | 额外 VTF 的 CRC32 | 有效依赖摘要 | 目标材质结果 |
| --- | --- | --- | --- |
| `pbr_world-vis_c83c29ffd7` | `164f4c4b` | `crc32:2f8c6122` | 三次命中 local，DX11 绘制记录含 BC5、独立粗糙度和 IBL |
| `pbr_world-vis_be00a51e62` | `b1f343ff` | `crc32:46c6442a` | 三次 `source_mismatch`，未出现该表面的增强绑定或 PBR 绘制记录 |

两次均挂载一包、跳过零包，各输出五图及 `PBR_WORLD_END`，退出码均为 0。每份场景脚本只执行一次 `mat_reloadmaterial concrete/concrete_floor_02`。三次依赖判定中，前两次在地面截图前，最后一次在手电图与重载图之间。复查回退时应逐条核对 `PBR_SOURCE`、`PBR_DIGEST` 和 `PBR_PACK`，单凭未绘制增强无法确定失配原因。这两次是独立进程，尚未验证同一进程中替换该 VTF 后跨图恢复，也未覆盖真实 Workshop 更新。

**编码边界。** 两份样例的场景脚本、`addonlist.txt` 和增强清单均为无 BOM 的 ASCII 文本。[样例打包器](../tests/runtime/new-fixture-vpk.ps1)只接受 ASCII 材质路径。只读插件清单预检可去掉 UTF-8 BOM，并为带 BOM 的 UTF-16LE 走宽字符检查。原生 KeyValues 解析 UTF-16LE 时还要转成 UTF-8，令牌上限按字节计算。外部包仍经 Win32 窄字符路径打开，未验证不同系统代码页、非 ASCII 插件名或超长多字节键。中文安装目录的[入口及重启测试](runtime-paths.md#zip-装配与验收)不覆盖这些情况。

### Workshop 文件复用与重复拷贝

4.1 的目标是订阅一次，增强版直接读取已安装的有效文件。无需把订阅 VPK 手动复制到 addons 根目录，也不把整个包镜像到增强版。首次建立索引只持久化元数据，PBR 成品只保存增强所需的差异。挂载复用已完成的文件，不另建下载队列。

- [安装暂存流程](../src/engine/filesystem_engine.cpp)的 CopyStagedAddons 处理 SourceMods/addons/550 下的安装包，会先移除同名目标再移动文件。它和普通订阅包是不同路径。增强版读取原版资源时不得调用这套移动、清理及写回逻辑。
- [订阅文件请求](../src/engine/workshop.cpp)以 addons/workshop 为目标。[本地命中检查](../src/engine/ugc_utils.cpp)在更新时间非零时要求本地时间严格晚于远端。相同时间可能再次发起请求，不能据此断定每次都发生网络传输。只读接入时不为原版已安装内容另开下载队列。
- 同时发现手动安装包和订阅包时，按来源、大小及必要时的内容指纹识别完全重复项。不同名同内容也提示，保留启用状态和用户优先级。相同路径引用同一物理文件时复用索引。独立副本、修改版或版本不同的包不自动删除、合并或重排。退订不删除手动副本。
- 验收从首次打开到无变化重启，增强版复制的原始 VPK 字节数、挂载和索引对源包的写入次数、为未变化包发起的额外下载次数均为零。重复刷新不得再次全量卸载挂载。单包变更只重建对应索引和受影响的依赖，另测源文件正在更新、移除、改名及手动副本并存。新进程仍需打开文件、建立挂载和加载当前场景。

### Workshop 启动与重复加载

**4.1 与 3.1 共用资源身份和依赖定义。** 装配清单、增强资源清单、插件启用清单和可重建索引[分别维护](runtime-paths.md#清单和缓存的边界)。订阅 ID 用于 Steamworks 同步和来源诊断。3.1B 按[通用依赖规则](pbr-materials.md#选择与回退)校验受支持材质的生效资源。增强包使用独立资源路径，避免以同名文件强制覆盖玩家资源。删除索引只触发重建，不删除成品、启用状态或手工设置。

下表左列描述常规插件流程。开发版 `-readonlyaddons` 已绕开订阅下载和初始空队列刷新，手动刷新仍会重新挂载。

| 常规路径 | 增强版目标 |
| --- | --- |
| [订阅查询](../src/engine/workshop.cpp)发起枚举并创建文件请求。[菜单](../src/gameui/l4d360ui/l4dbasepanel.cpp)等待查询与队列收敛，再[刷新路径和战役](../src/gameui/l4d360ui/l4dbasepanel.cpp) | x64 客户端同步订阅，优先核对本地已完成且启用的内容，在线状态与预览图独立刷新。缺少必要地图或依赖时明确提示，不阻塞无关的本地内容。请求记录不能证明每次都重新下载 |
| [路径更新](../src/engine/filesystem_engine.cpp)清空元数据、卸载再挂载插件并重新收集战役和模式 | 首次建立索引，后续启动复用未变化包的目录摘要、战役和模式元数据。新进程仍需建立挂载和按需读取实际资源。进程内重复通知合并，只有战役或模式来源变化才重建对应列表 |
| [会话管理](../src/engine/filesystem_engine.cpp)有活动插件时仍会[刷新音频、HUD、粒子、材质和模型](../src/engine/filesystem_engine.cpp) | 先比较最终有序挂载、内容版本、散装文件、增强绑定与会话规则。仅在可证明等价时跳过资源重载。独立保留模式相关的界面、语言和脚本刷新。首次初始化、强制刷新及无法判定时保留完整路径 |

**实施顺序**

1. 先分段记录订阅等待、目录核对、挂载、战役解析、资源刷新次数与耗时。使用真实挂载路径，排除跳过插件的隔离命令。先消除同次运行中确认无变化的重复刷新，再做跨启动的索引复用。
2. 本地索引按安装、用户和格式版本隔离。用条目 ID、路径、大小、修改时间和可用的版本标识快速筛选。替换、版本不明或时间戳不可信时补验目录和相关依赖内容指纹，不能只看文件名或包数。避免每次启动全量读取所有贴图。缓存损坏或版本不符则重建，写临时文件后原子替换。
3. 新增、修改、退订、禁用或重排时，只重新解析受影响的包及依赖，重算覆盖结果。更新未完成时不挂载半包。仅在允许刷新时应用变化，对局中变更排队，保留服务器的内容限制。无法证明局部刷新安全时走原有全量刷新。缓存不得恢复已禁用或被会话规则排除的包。
4. 验收首次启动、无变化重启、反复进入同一战役、返回菜单、单包同名更新、仅换 VTF、调整顺序、退订、离线、切换模式及索引损坏。对照全量路径的最终资源和战役列表。无变化重启应复用索引，同一会话重复通知不得额外全量刷新。记录到菜单可操作与 Mod 可用的时间，阶段 5 再评估深层 I/O 优化。

### 验收矩阵

| 项目 | 当前证据 | 通过条件 |
| --- | --- | --- |
| 隔离回归 | 显式 VPK 覆盖和恢复已有记录。[Workshop](../src/engine/workshop.cpp) 与常规插件扫描存在跳过路径 | 单独保留无插件基线。带 `-localbaseline` 的截图不计作真实订阅或联网证据 |
| 只读挂载 | [同进程切换与街道往返](#同进程切换与街道往返)已验证离线换序、跨图、禁用、恢复和增强失配回退 | 复验单包同名更新、无显式材质重载时的刷新和额外 VTF 在同一进程跨图恢复 |
| 原版订阅 | 本机目录有 VPK，启用顺序与真实更新未验 | 对照原版最终路径与启用顺序。更新、关闭、退订后重新进入，验证脚本、VMT、仅换 VTF 和模型恢复。记录首次下载、更新和退订的文件变化，确认无额外复制、无手装包误删 |
| 自建服直连 | 真实 Steam 会话未验 | 两名真实用户连接指定非 VAC 自建服，核实身份、进入游戏、联机换图和重连。先无 Mod，再验证纯外观包和需双端一致的地图、脚本。内容不匹配应明确提示并尊重服务端限制 |
| 连接范围 | 现有隔离命令限本机，尚无目标服务器限制的验收证据 | 在连接前核对自建目标及安全状态。用本地测试数据验证未知、非指定、安全服和重定向被拒绝，邀请与重连共用判断。无需试连公共服务器 |

已有订阅的同步属于 4.1 验收。游戏内新增订阅按钮和好友邀请属于可选功能。读取本地订阅包不能证明增强版拥有对应在线 API 能力。若真实认证失败，记录错误并保留离线功能，不替换认证或改变安全判断。

## 来源和取舍

对照共同基线 `c6e36f8`、[WOA 1f95502](https://github.com/stephen-cusi/left4dead2_src/commit/1f95502c9fff172142a6ab2b7be8c6f8131df305)、[Mac-Port f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84) 和本仓库 `78e3977`。仅复用适合 Windows x64 的实现，沿用 Xmake、IVP 及 Steamworks，当前默认 DX11，手动选择 DX9 作对照。无需手动检出两个参考仓库。IVP 和 VPhysics 仍由[准备脚本](../src/ivp/prepare-physics.ps1)从固定的 WOA 提交取得。1.4 随相关改动验证，[第四阶段](roadmap.md#第四阶段--兼容性与稳定性)汇总兼容性结果。以下离线步骤只覆盖本地脚本和场景，真实订阅和自建非 VAC 服需单独验证。

| 来源 | 已接入 | 尚需验证或暂缓 |
| --- | --- | --- |
| WOA | 沿用 1.2 的 x64 基础库、模型、IVP 等修复。补入 GetMapName，音频搜索包含 update | 复核实际播放和 Mod 声音覆盖。暂不引入 ARM64、DXVK 打包或 Steam 占位实现 |
| Mac-Port 脚本 | 补充全局函数、NetProps、EntityOutputs、ResponseCriteria、玩家、动画、实体、Director、导航网格、区域和梯子。Squirrel 接收原生 64 位整数 | 逐项核对签名和副作用。NetProps 仅跟随已知布局的代理，未知代理不能按网络压缩位数直接写入 |
| Mac-Port 生命周期及扩展 | 导航对象释放脚本句柄。AI 自定义错误文本用进程内索引，保留原有 32 位存档字段。按文件系统枚举顺序分别读取 mapspawn_addon.nut | 单独核对存档恢复、真实 VPK 组合和 Workshop。暂缓游戏规则、SaveConvar、网络、Metal 与物理桥接改动 |
| 本地运行问题 | 补建 ServerBrowser。绳索材质在客户端关闭阶段释放 | 继续验证多次进出地图、原版 UI、画面和声音 |

## 注册名核对

在 Mac-Port 相对共同基线变动的 `src/game/**/*.cpp` 中，按文件提取直接调用的 `DEFINE_SCRIPTFUNC`、`ScriptRegisterFunction` 及其命名变体，以脚本可见名去重。相对本仓库 `78e3977`，下列 12 个文件多出 270 项，工作区均找到同名注册。条件编译、同文件不同类的同名方法、参数及执行结果需另行核对。

| 文件（省略 .cpp） | 新增注册名 |
| --- | ---: |
| vscript_server | 64 |
| nav_mesh、nav_ladder、terrornav | 19 + 15 + 68 |
| director、terrorplayer、terrorweapon | 33 + 19 + 10 |
| baseanimating、basecombatcharacter、baseentity、baseflex、triggers | 24 + 1 + 11 + 3 + 3 |

其中 vscript_server 的直接全局注册从共同基线的 57 项增到 89 项。GetMapName 同时见于两个分支，其余新增 31 项来自 Mac-Port。

## 离线回归

`GameFiles.MapSpawnAddonsReadEachMountedCopyInOrder` 构造两个 VPK，分别加入同名脚本、字母排序更早的脚本和同前缀脚本。验证枚举只返回两份目标脚本，每条路径读到对应包的内容，普通相对路径读取仍遵守挂载优先级。`VScript.PreservesNativeUInt64WhenPushingToSquirrel` 从 C++ 传入第 40 位为 1 的整数，在脚本端右移后检查高位。两项随现有 GTest 运行，不需要启动 Steam。

## C1 合作地图输入与连续换图

执行 `node scripts/check-c1-sources.cjs "build/perf/install-c1quick01/Game Root"`。只读检查（`../scripts/check-c1-sources.cjs`）针对该版原始目录，比较四张 BSP 的实体与合作补丁 `update/maps/*_l_0.lmp`，检查更新目录的 NAV 头和五个官方 VPK 索引中的指定条目。它不模拟其他模式、多层补丁、散装覆盖或脚本运行。

- 酒店、街道、商场和中庭的 BSP / LMP 修订号依次为 12/1234、21/1234、21/21、2/2。[地图加载器](../src/engine/modelloader.cpp)按编号和 lump ID 选择补丁。四图 NAV 均为 16/14，尚未验证导航连通性。日志提到的 `mapspawn`、`anv_mapfixes` 和 `c1_3_trafficmessage_frequency` 有对应的编译脚本 `.nuc`，CRC32 依次为 `69bb128a`、`9a877e8a`、`6055d9a8`。
- 街道的两份实体都将 `tanker_awning` 指向 `destruction_awning.mdl`。该模型来自 `left4dead2/pak01_010.vpk`，CRC32 为 `ca549ac0`。模型声明跟随 `joint27`，实际 16 根骨骼中没有该名称。保留原有[碰撞跟随逻辑](../src/game/server/physics_bone_follower.cpp)，未替换碰撞体。
- 商场两份实体中，`@template_mannequin1` 的第三项均引用不存在的 `constraints_mannequin1`。男女两组 setup 模板都存在，各有 77 个生成器触发 ForceSpawn，且模板生成后会在一秒后删除自身。[生成器](../src/game/server/env_entity_maker.cpp)运行时按名称查询。后续查询失败有可能与删除时序有关，仍需运行时跟踪。

执行 `node scripts/c1-stability.cjs build/perf/install-c1swap1 build/perf/install-c1preview03/enhanced-c1_7169f50022 build/perf/install-c1preview03/stock-c1_231344c565`。[换图诊断](../scripts/c1-stability.cjs)读取归档中的 ZIP 摘要，逐次检查退出码、DX11 关停统计、地图和截图标记，按进入地图到换图前的范围统计显存。检查点取标记之前最近一次可用的 DX11 采样，缺测保留为空。

三次退出码均为 0。切换样板的五个街道检查点为 226、224、236、244、223 MiB，首末同序相差 −3 MiB。另一个 ZIP 样板先后启动增强和原版材质两次，各有 14 张图。增强预览的四图检查点为 325、308、266、278 MiB，原版为 243、252、229、231 MiB。短采样不能确认长期泄漏情况，还需重复高密度模型和贴花场景，并对照进程内存及资源计数。

三份标准输出各出现一次 `running out of space: block size 16`。在样板 `bin64/vphysics.dll` 及本机 IVP 依赖 `havana/havok/hk_base/memory/memory.cpp` 中定位到该字符串。`hk_Memory::allocate_real` 在小块池剩余空间不足时先打印，再申请 8192 字节的额外池。默认构造时可用长度为零，首次分配也会进入这里，单条日志无法证明分配失败。

增强版与原版材质分别跳过 5097 和 5248 次 `Sprite_DX9` 绘制，首条均在街道的 `sprites/glow_test02_rendermode_5`。[原着色器](../src/materialsystem/stdshaders/sprite_dx9.cpp)将 Sprite 映射为 Sprite_DX9，该样板的 [DX11 提交路径](../src/materialsystem/shaderapidx11/ui_submit.inl)只将 Sprite 和 Spritecard 归入粒子分支。后续 c1preview04 接入 TransAdd，仍跳过 592 次。c1preview06 补上 Glow 与 WorldGlow，增强组实测街道和商场两类光晕均提交，四图未报告跳绘。仅验证本次经过的材质，实际亮度与遮挡仍需对照。

## 独立目录双地图复测

此处仅验证开发构建。最终安装还须按[单入口验收](architecture.md#单入口安装与验收)检查模块来源和写入位置。

完成[构建](build.md)及 `xmake test -v` 后再启动游戏，避免装配过程覆盖运行中的模块。使用已登录的 Steam 客户端，准备干净的独立运行目录。以下命令在仓库根目录执行，首次准备时将安装路径替换为本机实际位置。

```powershell
.\scripts\prepare-runtime.ps1 -Install 'D:\software\steam\steamapps\common\Left 4 Dead 2'
$stage = (Resolve-Path build/windows/x64/release/game).Path
$mod = "$stage/left4dead2"
New-Item -ItemType Directory -Force "$mod/testscripts","$mod/scripts/vscripts" | Out-Null
Copy-Item tests/runtime/compatibility.txt "$mod/testscripts/"
Copy-Item tests/runtime/compatibility.nut "$mod/scripts/vscripts/"
if (Test-Path "$mod/console.log") {
    Move-Item "$mod/console.log" "build/previous-$(Get-Date -Format yyyyMMddHHmmss).log"
}
$p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -PassThru -ArgumentList '-game left4dead2 -shaderapi shaderapidx9.dll -testscript compatibility.txt -localbaseline -insecure -windowed -w 1280 -h 720 -novid -nojoy -condebug -conclearlog -nobreakpad +sv_lan 1'
$p.WaitForExit(145000)
$p.Refresh()
$p | Select-Object HasExited,ExitCode
Select-String -Path "$mod/console.log" -Pattern 'COMPAT_|AN ERROR|CALLSTACK|Failed to load sound'
```

上述命令显式指定 DX9，供迁移期复现原基线。2.4 验证默认 DX11 时移除 `-shaderapi shaderapidx9.dll`，核对实际加载的后端。检查本轮日志依次出现 `COMPAT_PASS c1m1_hotel` 和 `COMPAT_PASS c1m2_streets`、两张新截图以及退出码 0。脚本检查全局注册、地图名、玩家模型和生命值、响应条件、实体输出及导航查询。超时、脚本异常或缺少任一检查点均需排查。固定等待时间可能受机器负载影响。

同名脚本复测时，仅在独立目录的 `update` 和 `left4dead2` 下分别新建 `scripts/vscripts/mapspawn_addon.nut`，写入不同的 `printl` 标记。每张地图应按上述顺序各打印一次。已有文件时停止并换干净目录，结束后只移除自行新建的探针。此项覆盖散装文件，显式 VPK 覆盖另见[构建与测试](build.md#固定视角画面对照)。两者均不能证明常规插件扫描和 Workshop 订阅可用。
