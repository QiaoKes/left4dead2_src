# 官方版本兼容性专项

本页保留专项方法和历史证据。验收顺序见[路线](roadmap.md#开发顺序)，实际状态见[进度页](progress.md#当前状态)。

首轮使用 Steam App 550 的 Build `26770911`、PatchVersion `2.2.4.3`。版本取自安装清单和 `steam.inf`。客户端日志中的引擎 Build 是另一个编号。验收进度见[开发记录](progress.md)。

## 导演与游戏行为对照

本基线保留服务器 [director.cpp](../src/game/server/terror/director.cpp) 中的原有节奏逻辑。后续若调整调用时序，先为确定性规则补转换边界、随机调用和通知次数的测试。真实强度输入、地图脚本、生成位置与网络时序由集成测试覆盖。

1. **正常游玩。** 在同补丁 Steam 原版和项目隔离副本选同一官方路线，保持导演及机器人正常运行。固定模式、难度、队伍、地图、Mod 顺序和输入。记录初始状态与可取得的随机种子，按 Tick 对齐移动、开火、弹药、命中、伤害、击退、尸潮、特感生成、物资与脚本事件。
2. **引擎改造前后。** 用相同初态、种子和输入复放，核对命令号、服务端消费、预测修正、随机数调用顺序及导演决策，定位首个差异。原版不可观测的内部状态单列为未验证。无法控制随机性的实玩需重复采集可见事件，不能据单局结果宣称完全一致。
3. **固定负载。** 另跑[训练图压力测试](performance.md#训练图室外空地)。停用导演、固定生成或冻结机器人时，结果仅用于指定负载的性能对照。移动、射击、Tick 或敌人负载异常即剔除样本，保留失败日志。

可复现的行为偏移阻断改造合入。原版基线、项目串行基线和候选版分别存证，保留构建、配置、输入、事件时间线和差异说明。

### 2026-12-17 旅途开场动作对照

隔离版 Steam x86 DX9 和项目 x64 DX11，官方 c2m1_highway、合作普通难度、无附加包。使用相同的[输入脚本](../tests/runtime/behavior.txt)和[事件观察脚本](../tests/runtime/behavior.nut)，保留导演和机器人。开启 sv_cheats 供脚本观察，未发放装备、强制生成或传送。两端等开场结束，向前走 7 秒，手枪点射三次。采样结束后另观察 20 秒。

| 样本 | 水平位移 | 相对开火 Tick | 离开起始区 Tick | 弹药 | 末次普通感染者数 |
|---|---:|---|---:|---|---:|
| behaviorA03 | 834.05 | 60、91、121 | 137 | 15 → 12 | 7 |
| behaviorC03 | 834.05 | 60、91、121 | 137 | 15 → 12 | 6 |

两端退出 0。A01/C01 输入过早，A01 还缺少 GetMapName。A02/C02 的弹药读取方式不同，最终以 A03/C03 为准。没有固定随机种子，没有采到命中、伤害、特感生成或尸潮，无法证明导演决策等价。

仅在隔离副本把两个脚本分别放入 left4dead2/testscripts 和 left4dead2/scripts/vscripts。以 `-insecure -testscript behavior.txt -condebug +sv_lan 1` 采集。执行 `python scripts/behavior_audit.py build/perf/behaviorA03/console.log build/perf/behaviorC03/console.log` 检查动作。脚本用 200 单位作明显停滞筛选，具体轨迹与事件仍需对照。加 `--yard` 检查旧训练图两次横移，缺少开火事件时仅报告移动，不能据此通过战斗验收。

### 2026-12-17 高速公路延伸路线

当前脚本沿用上述开场，随后固定转向、跳跃、前进，分四轮各点射 12 发并换弹，最后观察 18 秒。保留导演与机器人，不生成目标。运行 `python scripts/behavior_audit.py --combat build/perf/behaviorA05/console.log build/perf/behaviorC05/console.log`。核对 18 个采样点、移动、四轮弹药、开枪和 Tick 间隔。动作通过只证明输入生效，玩家命中另看 hostDamageDealtObserved。

| 样本 | 动作检查 | 特感生成事件（类别 ID） | 玩家受伤事件值 | 普通感染者采样峰值 |
|---|---|---|---|---:|
| A05 原版 | 48 发通过 | 6、2、3 | 无 | 31 |
| C05 x64 | 48 发通过 | 6、5、2 | 10 | 10 |
| C06 x64 | 48 发通过 | 2、1 | 2、2、2 | 30 |
| A06 原版 | 剔除，部分 60 Tick 段实测 64～66 | 不参与比较 | 不参与比较 | — |

06 增加队友命中观察。C06 队友命中普通感染者 60 次，玩家血量 100 到 97，事件值不能直接相加替代净扣血。有效样本均未观察到玩家造成伤害或 create_panic_event。普通感染者数量增长不能证明尸潮触发。两端未对齐随机种子，不能由不同的生成序列判断行为偏移。A04/C04 为较短的探路脚本，不纳入对照。

## 界面源码对照

在仓库根目录执行 `node scripts/compare-ui-source.cjs > build/ui-reference.json`。[脚本](../scripts/compare-ui-source.cjs)在 build/ui-reference.git 单独读取 WOA 和 Mac-Port 开发分支，记录提交号。加 `--offline` 复用上次抓取结果。基于共同提交 c6e36f8 比较 GameUI、VGUI2 和 VGuiMatSurface 的 C/C++ 文件，包含本地未提交改动。用 `git -C build/ui-reference.git diff c6e36f8 woa -- src/gameui/l4d360ui/vgenericconfirmation.cpp` 查看具体变动，将 woa 换成 mac 可查看另一端。

报告中 review 标记参考分支有改动且内容与本地不同的文件。agreement 标记两端改动后的文件内容一致且与本地不同。移植平台、换行、目录调整也会引入差异。社区分支仅作候选方案，最终仍需核对官方资源和同场景行为。

### 资源布局审查

[确认框](../src/gameui/l4d360ui/vgenericconfirmation.cpp)移植自 [Mac-Port f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84)。Windows x64 使用现有 CL4DFrame::LoadLayout 加载 GenericConfirmation.res，沿用 VGUI 对话框背景和页脚。按钮和图标按操作是否可用同步显示。Windows 输入接口没有该分支的 IsSteamControllerActive，保留鼠标目标。退出确认期间隐藏主菜单以免背景菜单文字与按钮重叠。

扫描 src/gameui/l4d360ui 下 58 个 cpp 文件的显式位置和尺寸设置，结合可见性与资源加载逻辑复核以下页面。动态定位本身不能证明存在显示故障。

| 页面 | 当前行为 |
|---|---|
| 密码框 | 保留完整且无重叠的资源布局和输入字体。官方资源没有窗口尺寸且按钮重叠，按文字和按钮尺寸回退排版。 |
| 弹出菜单 | 使用背景尺寸与原始按钮坐标，取消 PC 的 70% 缩放。 |
| 视频设置 | 折叠时按隐藏选项的纵向跨度平移底部按钮，展开恢复原坐标。缺少高级按钮时不移动。 |
| 快速加入 | 保留列表原点与条目高度，滚动按原点加偏移，底部越界时向上调整。 |
| 游戏模式 | 优先使用资源高度，缺省时按字体计算。 |
| 主菜单与局内菜单 | 保留模式相关可见性和离开时隐藏上层菜单的逻辑。 |
| 附件 | -readonlyaddons 按指定目录下实际挂载的包显示，禁止切换和写回。缺少元数据时用文件名。普通模式沿用原清单。 |

## 菜单与视频快检

用 Node 22 在仓库根目录运行[只读脚本](../scripts/audit-gameui.cjs)。传入两个含 left4dead2 子目录的根路径，末尾按实际启动命令填写视频开关。脚本不启动游戏。

```powershell
node scripts/audit-gameui.cjs $SteamRoot $TestRoot -novid > build/gameui-audit.json
node scripts/audit-gameui.cjs $SteamRoot $TestRoot --trace $X64Trace > build/gameui-trace.json
```

按 update、DLC3 至 DLC1、本体、hl2 顺序比较 pak01 中的 L4D360UI 布局和 PC 播放清单，另列测试目录同名散装文件。对清单视频和五段背景计算 SHA-256。模块名与命令字符串只作线索，动态菜单可按控件名分派。console.log 可含多次启动的记录。脚本不模拟 Mod、语言包或实际挂载，不验证播放和点击。

实机对照用两个隔离目录，保持分辨率、语言、输入设备和插件选择一致。移除跳过开关，用 `-background 1` 固定背景。分段记录启动、主菜单、暂停和离开确认。对照文件打开记录、播放器接口、首帧与后续帧、控件最终矩形及点击结果。随机候选资源无需在一次运行中全部打开。

提供完整的 `--trace` 记录时，`traceCheck.matchingMisses` 列出始终未命中但在基准目录能找到的同名路径。结果含个人配置，不能据此直接覆盖文件。检查菜单时可在隔离版 `-localbaseline -testscript` 场景中调用 `Test_MainMenuControls`，再分别执行 `Test_Confirmation open` 和 `Test_Confirmation cancel`，重新打开后执行 `Test_Confirmation ok`。各步之间等待一秒，查看控件边界和测试回调日志。测试按钮不触发实际断开。

## 双端资源访问对照

在两个隔离目录执行相同场景，固定背景、语言、地图、操作和 Mod。两端加 `-condebug -conclearlog -background 1 +fs_warning_level 3`，将记录开关放在 `+map` 前面。每轮先保留旧日志，正常退出后分别取 `left4dead2/console.log`。控制台记录开销较大，仅用于短场景。

x64 可另加 `-traceresources x64-opens.tsv`。相对路径基于进程工作目录，目标文件须尚不存在。该开关默认关闭。[文件系统](../src/filesystem/basefilesystem.cpp)在最终搜索返回时记录请求路径、路径 ID、线程类型、命中结果和实际来源，不重复查找。正常关闭后文件末尾有 `# end`。

```powershell
node scripts/compare-resource-opens.cjs $X86Log $X64Log $X64Trace > build/resource-diff.json
node scripts/compare-resource-opens.cjs --trace $X64Trace > build/resource-x64.json
node --test tests/resources/compare-resource-opens.test.cjs
```

[对照脚本](../scripts/compare-resource-opens.cjs)允许省略最后一个 TSV 参数。两端 `---FS` 日志仅比较成功打开的物理文件，含写操作。它看不到 VPK 内部名称、开关生效前或绕过文件系统的访问。兼容开发版 `Open( ... )` 主线程请求，发行版隐藏 `fs_report_sync_opens`。任一端无有效记录时退出码为 2，暂停差异判断，也可用 `--trace` 单独检查 x64。按逻辑路径汇总的 `x86Only` 与 `x64Only` 仅表示本轮单侧观测，需回看具体场景。

另看 `x64Reads` 和 `rows[].reads`，它们包含开关生效前的启动阶段及工作线程经 `OpenForRead` 的记录。`onlyMisses` 表示所有读取尝试均未打开，`mixed` 表示同一路径既有成功也有失败，常见于可选配置和回退搜索。查看 `winners` 核实实际命中的散装文件或 VPK。直接由解码器打开的视频可能不走该接口。文件打开后仍需单独检查解码、绘制、播放与交互。

## 原版 Workshop 与自建社区服

本地增强版使用现有 L4D2 安装和订阅。保留[客户端认证](../src/engine/cl_steamauth.cpp)、[服务端认证](../src/engine/sv_steamauth.cpp)和原有连接检查。仅连接自己管理、明确为非 VAC 的指定服务器。社区服名称不能证明安全状态。官方服、其他公共服务器、自动匹配和独立应用发行不纳入验收。若未来改变分发范围，另行核实[代码和资源权限](https://partner.steamgames.com/doc/sdk/uploading/distributing_source_engine)。

### 只读接入顺序

本节描述[共存安装](architecture.md#目录与写入边界)后的同步与挂载目标。开发版现有能力和限制见[只读挂载开发对照](#只读挂载开发对照)。

1. Steam 管理 L4D2 订阅。x64 客户端沿用 Steamworks 查询、下载和更新，处理退订，不依赖另一个客户端。复用 `left4dead2/addonlist.txt` 和会话排序，用户更改启用状态时按原规则保存。清单缺失或过期时提示确认，不默认启用全部订阅。
2. [插件管理](../src/engine/filesystem_engine.cpp)将订阅同步、用户选择和挂载分开。只在正常订阅同步时更新对应文件。挂载和索引只读已完成的包，不移动、清理或改写源包，不加载包内原生模块。自动化测试只用隔离样例。
3. 启动时快速核对本地变化，手动刷新或收到订阅变化时重新核对。更新中或不完整的包暂缓处理，明确提示。生效资源发生变化时刷新相关依赖，核对实际加载的资源。

### 只读挂载开发对照

隔离开发版可用 `-readonlyaddons "E:\样例目录\left4dead2"` 指向本机盘符下的绝对目录。该目录应包含 `addonlist.txt` 和 `addons/`。保持 `-game` 指向隔离游戏目录，移除 `-localbaseline`，否则不会挂载。以独立样例启用 `"workshop\123.vpk" "1"`、禁用 `"other.vpk" "0"`，核对 `Addons: read-only list`、`show_addon_load_order` 和实际资源。断开连接后用 `update_addon_paths; mission_reload` 复查调整顺序、同名更新和禁用最后一包，比较源目录前后的文件清单与摘要。

- [引擎](../src/engine/filesystem_engine.cpp)只接入清单中启用的独立 VPK，沿用战役、模式和服务器限制。源目录不注册为文件搜索或写入目录。该模式跳过移动、清理、写回、云配置同步和订阅下载，菜单不再为初始空下载队列重复刷新。手动刷新仍重新挂载。
- [目录检查](../src/engine/readonly_addons.h)只接受根目录或 workshop 子目录下的 v1 单文件包，目录树上限 64 MiB，检查条目和内嵌数据范围。写入中的文件、缺失文件和不支持的包会记录跳过。没有全量校验内容 CRC。`accepted` 是通过预检并提交挂载的数量，最终顺序以实际挂载和会话筛选为准。
- 开发参数依赖指定目录内已有的启用清单。菜单不负责修改外部清单。尚未核对在线订阅版本、跨启动索引、不同路径相同内容、散装插件及所有旧文件名编码。隔离样例与真实订阅分开记录。

使用 PowerShell 7 和支持 `node:zlib.crc32` 的 Node.js，运行 `./scripts/check-visual.ps1 -Scene installed_world -ConflictFixture -PrecacheTrace -NoSoundPrecache`。脚本生成两个普通 VPK、一个截断包和一个缺包条目，核对实际胜出包、被覆盖包、源文件摘要以及[预缓存诊断](mod-stability.md#预缓存诊断)。此项仅覆盖隔离样例。

#### 刷新、撤包与恢复

只读模式打开清单时仅允许其他读取者共享文件，确认无写入冲突后再读入 `addonlist.txt`。外部程序仍在写、文件暂时缺失或内容尚未写完时保留当前挂载及元数据，日志输出 `refresh deferred, retained=N`。下一次手动刷新重新读取。完整的空清单、全部开关为 0 或显式 `unload_all_addons` 仍会卸载。单个 VPK 缺失或损坏仍按包跳过，清单有效时不能据此保留已经禁用的项目。

[清单预检](../src/engine/readonly_addons.h)只用于开发参数 `-readonlyaddons`。按原版写出的平面 `AddonList` 读取，接受 0 和 1、引号、行注释与空白。快照上限 4 MiB。拒绝嵌套、条件、包含指令、超长或缺失的键值，避免原生解析错误后使用残缺列表。随后由 KeyValues 解析，核对实际项目数量。未改动常规插件管理和联机限制。

用[全新安装样板](runtime-paths.md#zip-装配与验收)，由脚本生成只换 VTF 和同时换 VMT、VTF 的普通样例，执行[菜单刷新回归](../scripts/check-addon-refresh.ps1)。先运行 `./scripts/package-runtime.ps1 -Run refresh01 -PrepareGame`，再运行 `./scripts/check-addon-refresh.ps1 -Run refresh01 -Extended`。仅测试脚本修改私有样板的清单，结束后比对清单内容、目录文件数和两个 VPK 的摘要。迁移前的 `m5refresh1` 已核对初始顺序、截断和缺失时保留两项、换序、全部禁用、恢复及显式卸载。

扩展样板 `m5ext1` 十段日志中的挂载顺序和元数据数量均符合预期。清单截断、缺失、写入占用、包含指令、超过 4 MiB 均保留原来两项。换序后手动包排在 Workshop 样例之前，禁用和卸载后均为零项，重新启用后顺序恢复。两个源 VPK 摘要未变。该回归只验证菜单挂载顺序和元数据，换图后实际资源绑定需另验。

#### 同进程切换与街道往返

脚本自动生成两个普通样例。用新编号依次执行 `./scripts/package-runtime.ps1 -Run c1swap2 -PrepareGame`、`./scripts/check-c1-addon-cycle.ps1 -Run c1swap2`。[切换脚本](../scripts/check-c1-addon-cycle.ps1)只在断开后改私有清单，再刷新挂载。街道经酒店返回时保持手动包优先。[日志检查](../scripts/c1-addon-evidence.cjs)逐段核对地图、挂载顺序、庭院同镜位截图、显式重载后 VTF 的实际胜出包。源包摘要由驱动独立核对。

迁移前的 `c1swap1` 和 Patch 额外贴图样例见 `git show a2468fb:docs/official-compatibility.md`。基础版需重新核对换序、跨图、禁用和恢复时实际生效的 VMT、VTF，并单独验证 Patch 引用的贴图被替换后是否刷新。

**编码边界。** 迁移前的样例只覆盖 ASCII 路径。[样例打包器](../tests/runtime/new-fixture-vpk.ps1)只接受 ASCII 材质路径。只读插件清单预检可去掉 UTF-8 BOM，并为带 BOM 的 UTF-16LE 走宽字符检查。原生 KeyValues 解析 UTF-16LE 时还要转成 UTF-8，令牌上限按字节计算。外部包仍经 Win32 窄字符路径打开，未验证不同系统代码页、非 ASCII 插件名或超长多字节键。中文安装目录的[入口及重启测试](runtime-paths.md#zip-装配与验收)不覆盖这些情况。

### Workshop 文件复用与重复拷贝

4.1 的目标是订阅一次，增强版直接读取已安装的有效文件。无需把订阅 VPK 手动复制到 addons 根目录，也不把整个包镜像到增强版。首次建立索引只持久化元数据。挂载复用已完成的文件，不另建下载队列。

- [安装暂存流程](../src/engine/filesystem_engine.cpp)的 CopyStagedAddons 处理 SourceMods/addons/550 下的安装包，会先移除同名目标再移动文件。它和普通订阅包是不同路径。增强版读取原版资源时不得调用这套移动、清理及写回逻辑。
- [订阅文件请求](../src/engine/workshop.cpp)以 addons/workshop 为目标。[本地命中检查](../src/engine/ugc_utils.cpp)在更新时间非零时要求本地时间严格晚于远端。相同时间可能再次发起请求，不能据此断定每次都发生网络传输。只读接入时不为原版已安装内容另开下载队列。
- 同时发现手动安装包和订阅包时，按来源、大小及必要时的内容指纹识别完全重复项。不同名同内容也提示，保留启用状态和用户优先级。相同路径引用同一物理文件时复用索引。独立副本、修改版或版本不同的包不自动删除、合并或重排。退订不删除手动副本。
- 验收从首次打开到无变化重启，增强版复制的原始 VPK 字节数、挂载和索引对源包的写入次数、为未变化包发起的额外下载次数均为零。重复刷新不得再次全量卸载挂载。单包变更只重建对应索引和受影响的依赖，另测源文件正在更新、移除、改名及手动副本并存。新进程仍需打开文件、建立挂载和加载当前场景。

### Workshop 启动与重复加载

装配清单、插件启用清单和可重建索引[分别维护](runtime-paths.md#清单和缓存的边界)。订阅 ID 用于 Steamworks 同步和来源诊断。按实际挂载顺序核对生效文件。删除索引只触发重建，不改变启用状态或手工设置。

Windows x64 客户端按本地启用清单先挂载，PostInit 统一刷新资源。Steamworks 分页枚举订阅，详情最多并发 8 项，按提交顺序处理。只有完整订阅快照才能判定退订。下载按 4 MiB 分块异步写入，网络失败退避重试。完整暂存包在下次启动时核对订阅、内容句柄、大小和 VPK 结构，未写完的包重新下载。遇到 ZIP 仅缓存对应版本的拒绝结果。-readonlyaddons 仍为独立的只读对照模式。

自动同步先比较有序路径、文件标识、时间戳和散装目录变更。已有包更新在卸载前逐对检查新旧文件树，同批合并刷新范围，32 MiB 以内逐条比较预载和正文，大包按目录保守刷新。重新挂载后核对顺序，按需重载受影响的纹理和音频。战役或脚本内容变化、来源不明确或超出比较上限时走完整刷新。附件页在后台扫描 VPK 冲突，按文件标识在进程内缓存。每个冲突包显示一个文件样例、候选挂载序号和通过 GAME 实际打开的来源。未挂载项显示短横线。

第三方战役只对完整 coop 块后缺失 modes、mission 两个结束括号的文本做内存补尾。粒子清单按当前 GAME 路径检查可用性，保留有效条目，按清单来源汇总缺失数和首个路径。均不改写原包。

用[验收脚本](../scripts/test-workshop-ui.ps1)在 build/perf 下已部署最新模块的隔离副本运行。Official 使用 -localbaseline，Hud 和 Direct 使用 -testworkshop 保留 Steam 查询，关闭配置云同步和外部安装器搬运。Hud 需要独立菜单皮肤及已启用的有效订阅包，实际操作战役弹出菜单、附件和视频按钮。Direct 在视频和密码框叠加时退出。脚本检查实际分辨率、主菜单按钮边界、重叠、文字尺寸和必要命令。日志与截图以本次随机标识区分。

**实施顺序**

1. 先分段记录订阅等待、目录核对、挂载、战役解析、资源刷新次数与耗时。使用真实挂载路径，排除跳过插件的隔离命令。先消除同次运行中确认无变化的重复刷新，再做跨启动的索引复用。
2. 本地索引按安装、用户和格式版本隔离。用条目 ID、路径、大小、修改时间和可用的版本标识快速筛选。替换、版本不明或时间戳不可信时补验目录和相关依赖内容指纹，不能只看文件名或包数。避免每次启动全量读取所有贴图。缓存损坏或版本不符则重建，写临时文件后原子替换。
3. 新增、修改、退订、禁用或重排时，只重新解析受影响的包及依赖，重算覆盖结果。更新未完成时不挂载半包。仅在允许刷新时应用变化，对局中变更排队，保留服务器的内容限制。无法证明局部刷新安全时走原有全量刷新。缓存不得恢复已禁用或被会话规则排除的包。
4. 验收首次启动、无变化重启、反复进入同一战役、返回菜单、单包同名更新、仅换 VTF、调整顺序、退订、离线、切换模式及索引损坏。对照全量路径的最终资源和战役列表。无变化重启应复用索引，同一会话重复通知不得额外全量刷新。记录到菜单可操作与 Mod 可用的时间，阶段 5 再评估深层 I/O 优化。

### 验收矩阵

| 项目 | 当前证据 | 通过条件 |
| --- | --- | --- |
| 隔离回归 | 显式 VPK 覆盖和恢复已有记录。[Workshop](../src/engine/workshop.cpp) 与常规插件扫描存在跳过路径 | 单独保留无插件基线。带 `-localbaseline` 的截图不计作真实订阅或联网证据 |
| 只读挂载 | [同进程切换与街道往返](#同进程切换与街道往返)覆盖离线换序、跨图、禁用和恢复，基础版待复验 | 复验单包同名更新、无显式材质重载时的刷新和额外 VTF 在同一进程跨图恢复 |
| 原版订阅 | 本机目录有 VPK，启用顺序与真实更新未验 | 对照原版最终路径与启用顺序。更新、关闭、退订后重新进入，验证脚本、VMT、仅换 VTF 和模型恢复。记录首次下载、更新和退订的文件变化，确认无额外复制、无手装包误删 |
| 自建服直连 | 真实 Steam 会话未验 | 两名真实用户连接指定非 VAC 自建服，核实身份、进入游戏、联机换图和重连。先无 Mod，再验证纯外观包和需双端一致的地图、脚本。内容不匹配应明确提示并尊重服务端限制 |
| 连接范围 | 现有隔离命令限本机，尚无目标服务器限制的验收证据 | 在连接前核对自建目标及安全状态。用本地测试数据验证未知、非指定、安全服和重定向被拒绝，邀请与重连共用判断。无需试连公共服务器 |

已有订阅的同步属于 4.1 验收。游戏内新增订阅按钮和好友邀请属于可选功能。读取本地订阅包不能证明增强版拥有对应在线 API 能力。若真实认证失败，记录错误并保留离线功能，不替换认证或改变安全判断。

## 来源和取舍

对照共同基线 `c6e36f8`、[WOA 1f95502](https://github.com/stephen-cusi/left4dead2_src/commit/1f95502c9fff172142a6ab2b7be8c6f8131df305)、[Mac-Port f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84) 和本仓库 `bfac1f5`。仅复用适合 Windows x64 的实现，沿用 Xmake、IVP 及 Steamworks，当前默认 DX11，手动选择 DX9 作对照。无需手动检出两个参考仓库。IVP 和 VPhysics 仍由[准备脚本](../src/ivp/prepare-physics.ps1)从固定的 WOA 提交取得。随相关改动验证，[最终交付](roadmap.md#开发顺序)汇总兼容性结果。以下离线步骤只覆盖本地脚本和场景，真实订阅和自建非 VAC 服需单独验证。

| 来源 | 已接入 | 尚需验证或暂缓 |
| --- | --- | --- |
| WOA | 沿用 1.2 的 x64 基础库、模型、IVP 等修复。补入 GetMapName，音频搜索包含 update | 复核实际播放和 Mod 声音覆盖。暂不引入 ARM64、DXVK 打包或 Steam 占位实现 |
| Mac-Port 脚本 | 补充全局函数、NetProps、EntityOutputs、ResponseCriteria、玩家、动画、实体、Director、导航网格、区域和梯子。Squirrel 接收原生 64 位整数 | 逐项核对签名和副作用。NetProps 仅跟随已知布局的代理，未知代理不能按网络压缩位数直接写入 |
| Mac-Port 生命周期及扩展 | 导航对象释放脚本句柄。AI 自定义错误文本用进程内索引，保留原有 32 位存档字段。按文件系统枚举顺序分别读取 mapspawn_addon.nut | 单独核对存档恢复、真实 VPK 组合和 Workshop。暂缓游戏规则、SaveConvar、网络、Metal 与物理桥接改动 |
| 本地运行问题 | 补建 ServerBrowser。绳索材质在客户端关闭阶段释放 | 继续验证多次进出地图、原版 UI、画面和声音 |

## 注册名核对

在 Mac-Port 相对共同基线变动的 `src/game/**/*.cpp` 中，按文件提取直接调用的 `DEFINE_SCRIPTFUNC`、`ScriptRegisterFunction` 及其命名变体，以脚本可见名去重。相对本仓库 `bfac1f5`，下列 12 个文件多出 270 项，工作区均找到同名注册。条件编译、同文件不同类的同名方法、参数及执行结果需另行核对。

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

以下为迁移前的诊断记录。当时执行 `node scripts/c1-stability.cjs build/perf/install-c1swap1 build/perf/install-c1preview03/enhanced-c1_7169f50022 build/perf/install-c1preview03/stock-c1_231344c565`。[换图诊断](../scripts/c1-stability.cjs)读取归档中的 ZIP 摘要，逐次检查退出码、DX11 关停统计、地图和截图标记，按进入地图到换图前的范围统计显存。检查点取标记之前最近一次可用的 DX11 采样，缺测保留为空。

三次退出码均为 0。切换样板的五个街道检查点为 226、224、236、244、223 MiB，首末同序相差 −3 MiB。另一个 ZIP 样板先后启动增强和原版材质两次，各有 14 张图。增强预览的四图检查点为 325、308、266、278 MiB，原版为 243、252、229、231 MiB。短采样不能确认长期泄漏情况，还需重复高密度模型和贴花场景，并对照进程内存及资源计数。

三份标准输出各出现一次 `running out of space: block size 16`。在样板 `bin64/vphysics.dll` 及本机 IVP 依赖 `havana/havok/hk_base/memory/memory.cpp` 中定位到该字符串。`hk_Memory::allocate_real` 在小块池剩余空间不足时先打印，再申请 8192 字节的额外池。默认构造时可用长度为零，首次分配也会进入这里，单条日志无法证明分配失败。

增强版与原版材质分别跳过 5097 和 5248 次 `Sprite_DX9` 绘制，首条均在街道的 `sprites/glow_test02_rendermode_5`。[原着色器](../src/materialsystem/stdshaders/sprite_dx9.cpp)将 Sprite 映射为 Sprite_DX9，该样板的 DX11 提交路径（历史文件 `a2468fb:src/materialsystem/shaderapidx11/ui_submit.inl`）只将 Sprite 和 Spritecard 归入粒子分支。后续 c1preview04 接入 TransAdd，仍跳过 592 次。c1preview06 补上 Glow 与 WorldGlow，增强组实测街道和商场两类光晕均提交，四图未报告跳绘。仅验证本次经过的材质，实际亮度与遮挡仍需对照。

## 独立目录双地图复测

此处仅验证开发构建。最终安装还须按[共存验收](architecture.md#共存安装与验收)检查模块来源和写入位置。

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
