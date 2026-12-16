# Mod 容量和崩溃专项

> 基础分支保留工程机制。涉及增强画质、旧样例及旧测量数据的段落仅作历史参考，当前执行范围见[迁移清单](foundation.md)。

对应[4.1～4.2](roadmap.md#第四阶段--兼容性与稳定性)，与基础渲染复刻同步推进。目标是让更多高质量资源同时启用，减少载图、同屏、贴花和换图时的崩溃。保留原版网络协议、存档和现有 Mod 优先级。

## 旧版社区内容兼容

4.1 按实际内容分类，以原版的启用状态、最终资源和游戏行为为参照。旧客户端的位数不能决定整个包能否使用。

| 内容 | x64 增强版验收方式 |
| --- | --- |
| 模型、动画、贴图、声音、HUD、粒子 | 原文件直接读取，检查配套文件、原有覆盖顺序、渲染与卸载恢复。无需批量转成 64 位 |
| BSP、导航和 VScript 源脚本 | 核对地图版本、内嵌资源、实体、脚本接口与章节切换。涉及持久化时[核对 EMS 读写与执行宿主](runtime-paths.md#脚本与-mod-写入兼容)，脚本依赖原生扩展时单列 |
| 自定义 DX9 Shader 或旧 VCS | 逐项验证 DX11 等价路径。没有对应实现时明确列出缺失效果 |
| 进程内 x86 原生 DLL | 不载入 x64 进程。需要匹配架构、接口和依赖的 x64 构建。纯服务端插件按[服务器宿主](../src/engine/sv_plugin.cpp)判断，另测协议及客户端依赖 |
| 混合包或扩展名不符 | 检查文件头、目录及依赖，提示需独立安装或不支持的组件。不自动执行包内程序，不承诺拆出资源后功能完整 |

## 附件与本仓库的差异

2026-12-13 参考用户提供的《求生之路 2》MOD 上限与崩溃排查。附件描述了其他构建的录屏与第三方工具，没有提供本客户端的同场景转储。录屏中一次是分配网络实体失败，另一次是 DX9 调用栈上的栈溢出。两次要分别复现。下表依据本仓库代码，尚未在重 Mod 实机上测出容量上限。

| 资源与现象 | 本仓库实际情况 | 建议处理 |
| --- | --- | --- |
| VPK 数量、覆盖和脚本冲突 | [文件系统](../src/filesystem/basefilesystem.h)用动态容器 `m_VPKFiles`，[挂载](../src/filesystem/basefilesystem.cpp)支持前插或尾插。[会话管理](../src/engine/filesystem_engine.cpp)会按情况重排。未发现能将包数直接换算成崩溃阈值的依据 | 记录有效来源、相同路径、配套文件和优先级。区分订阅数、挂载数、实际加载内容。只有纹理的包也可产生显存压力 |
| 动态索引与顶点 | [共享常量](../src/public/materialsystem/imesh.h)为 32,768 个索引条目，普通动态顶点预算 1.5 MiB，换图小缓冲 384 KiB。[DX9](../src/materialsystem/shaderapidx9/meshdx8.cpp)有对应提示。DX11 立即路径使用固定查询值，详细范围见[动态网格容量](#动态网格容量) | 按渲染路径、步长、顶点数和索引条目分批。单批索引数、16 位索引值域、模型总面数和显存分别统计 |
| 密集模型与贴花 | [StudioRender](../src/studiorender/r_studiodecal.cpp)在新增前按 LOD、材质清理超过 2,048 个历史索引的贴花，随后才生成当前贴花。[投影临时区](#模型贴花的投影与回收)已移出线程栈。[构建计数](../src/studiorender/studiorender.h)中有 16 位字段 | 已量化单次新增量，待复核极限提交和分批。历史清理无法单独证明新的一次投影可容纳。不能只在末端增大 GPU 缓冲 |
| `0xC00000FD` | 表示栈溢出。附件的 DX9 `DrawInstances` 调用栈不能定位本分支的确切原因。DX11 实例路径（历史文件 `3b18b7c:src/materialsystem/shaderapidx11/scene_submit.inl`）按相邻状态合并刚体，有单批限制 | 获取同构建转储和线程栈，分别追查临时数组、递归与实例批次。大临时区按生命周期分配和复用。不要把加大线程栈当作唯一修复 |
| 骨骼、形变与模型格式 | [桌面常量](../src/public/studio.h)为 128 骨骼、7 位骨骼编号、每网格 10,000 个 flex 顶点。DX11 的 C++ 上限（历史文件 `3b18b7c:src/materialsystem/shaderapidx11/dx11_model.h`）和 HLSL 矩阵数组（历史文件 `3b18b7c:src/materialsystem/shaderapidx11/model.hlsl`）也是 128。超出当前调色板范围的实例会被跳过 | 先检查资产导出、LOD、重映射和失败提示。附件中的外部编译器 127 和实验版 256 不能代表本项目已支持。若要扩展，另验动画、附件、布娃娃、伤口、批绘制和工具链 |
| 缓存、地址空间与音频 | [启动内存预算](../src/engine/sys_dll.cpp)中客户端 `mem_max_heapsize` 初值 256 MiB。[分配逻辑](../src/engine/zone.cpp)会扣除 Hunk 使用量。[DataCache](../src/datacache/datacache.cpp)还有独立变量与限制。x64 已缓解进程地址空间压力 | 记录实际预算、命中、逐出、内存提交、纹理驻留、音频和换图释放。不能将 256 MiB 当作进程内存上限，也不直接套用附件的 2 GiB 配置 |
| 预缓存与缺资源 | [建表代码](../src/engine/sv_main.cpp)分别使用 [模型 2,048](../src/common/qlimits.h) 和 [声音 20,000](../src/public/soundflags.h) 的定义。这是本分支建表参数 | 区分表满、路径错误、配套文件缺失和预缓存过晚，按表名记录实际占用。表项、活跃实例、音频缓存字节各自统计 |
| `ED_Alloc: no free edicts` | [实体编号](../src/public/const.h)为 11 位，共 2,048 槽，包含已占用的系统实体。[服务端分配](../src/engine/pr_edict.cpp)与[网络读写](../src/common/netmessages.cpp)共享约定 | 定位地图或插件的常驻量、峰值和未释放实体。主线不直接改成 4,096。扩容涉及双端、录像、句柄和协议，需独立版本及互通方案 |
| `Reliable snapshot overflow` | [缓冲定义](../src/engine/baseclient.h)同时提供 40,000 和 80,000 字节。[发送路径](../src/engine/baseclient.cpp)的 `net_megasnapshot` 初值为 1，默认已选较大缓冲。[增量长度](../src/common/protocol.h)为 20 位 | 分别记录全量和增量、写入阶段及实际字节。不能照搬附件的翻倍修改，不能把临时缓冲容量当作传输上限。协议字段保持不变 |

`0xC00000FD` 的含义可查[微软调试文档](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/debugging-a-stack-overflow)。本仓库已修复的一次换图异常是粒子插值的 x64 地址截断，异常码为 `0xC0000005`，见[验收记录](dx11-acceptance.md#同机复核与缺陷修复)。不能将它算作上述重 Mod 问题已修好。

## 首轮优先级

先用少量可复现组合，再用完整有效清单回归。分别记录已安装、已启用和实际加载的数量。

| 顺序与风险 | 做什么 | 如何判断有效及撤销 |
| --- | --- | --- |
| P0 低，外部诊断 | 与 3.1 共用离线清单，报告同路径实际来源、模型与 VVD/VTX 配套、纹理及声音缺失。区分有意换肤与不完整覆盖 | 对照单包、双包和仅换 VTF。只出报告，不移动、禁用、删除或重排用户包。可独立停用工具 |
| P0 低，游戏内定位 | 在加载失败、表接近容量和换图时记录首个错误、来源与峰值。分开客户端和服务端，重复日志去重 | 复现一次就能识别故障类别和地图。用诊断开关撤销，避免逐帧扫描。这一步改善定位，未增加容量 |
| P0 局部修复，逐例评估 | 优先修复有复现的换图引用泄漏、字节与条目混算、x64 截断和过期资源引用。每次只改一处 | 先留失败样例，修复后重跑同一组加载、换图、卸载。检查资源恢复与引用释放，逐项独立提交以便撤销 |
| P1 中，渲染边界 | 先核对动态缓冲查询与实际布局，再按证据将大贴花临时数组改为有界、按作用域释放的存储。确有超批再拆网格 | 边界前、等于、超限分别跑 GTest，实机看连续贴花和破面。容量查询、存储和分批分开改，分别回退 |
| 暂缓，高风险 | 全局翻倍缓存或线程栈、改变骨骼与模型格式、扩大实体编号或快照协议 | 自建双端继续用现有协议。先找出占用来源，只有真实负载证明需要时另立兼容方案 |

### 离线核对指定资源

[inspect-vpk.cjs](../scripts/inspect-vpk.cjs)复用[VPK 索引](../scripts/vpk-index.cjs)读取 VPK，按命令行从高到低的包顺序核对指定资源。输入顺序要与实测会话一致。工具不解析启用清单、散装目录或 BSP，报告中的 `winner` 只对所列 VPK 有效。模型额外检查同名 VVD 和 DX90 VTX，按各文件的独立覆盖顺序比较头部校验值。该项适用于 MDL 49、VVD 4、VTX 7，仅限需要这些配套的模型，不验证整个网格。

```powershell
node scripts/inspect-vpk.cjs models/props_c17/chair_office01a.mdl build/windows/x64/release/game/left4dead2/pak01_dir.vpk
node scripts/inspect-vpk.cjs materials/concrete/concrete_floor_02.vtf build/windows/x64/release/game/left4dead2/pak01_dir.vpk
node --test tests/runtime/inspect-vpk.test.cjs
```

输出记录归档、实际分片、CRC 和 SHA-256。相同内容只标注，不自动禁用。高优先级包读取异常时保留下层候选，胜出来源标为未知。错误、所列包中未找到资源、模型校验值不匹配或无法核对时返回非零。对照游戏日志的 `VPK_SOURCE` 和首错路径后再判断。

### 预缓存诊断

隔离启动加 `-precachetrace`，或运行 `./scripts/check-visual.ps1 -Scene installed_world -PrecacheTrace`。在控制台日志检索 `PrecacheTrace`。按地图、客户端主槽与服务端、模型与声音表分别记录。达到 90% 时提示一次，服务端首次添加失败记为 `add_failed`，客户端首次加载返回空记为 `load_null`。设备未激活也可能返回空，不能据此断定声音文件缺失。

首错发生时，[诊断代码](../src/engine/precache_diagnostics.cpp)对有效文件名只读调用一次 `OpenEx`，记录逻辑名 `lookup_path`、打开状态 `lookup_status` 和当次返回的完整位置 `lookup_resolved`。按逻辑路径之前的来源后缀区分 vpk、loose、bsp 和 pack，无法确认时标 unknown。单纯阈值、内联模型、语句和语音流不触发查询。打开成功仅说明诊断时能打开当前生效文件，无法证明原加载器已成功读取或解析。打开失败也可能是权限、路径或挂载问题。

隔离复现可用 `./scripts/check-visual.ps1 -Scene installed_world -PrecacheTrace -NoSoundPrecache`。脚本通过 -nosound -preload 让客户端音频预缓存返回空，要求声音表仅记录一次 load_null。此用例只证明音频设备未激活时的诊断行为，不证明资源损坏。

[计数器](../src/engine/precache_diagnostics.h)仅观察添加和客户端回调等事件，清图时输出观察到的表项峰值并清零。包含保留的空项，回调可能一次看到整张表，提示行的资源名不一定对应跨过阈值的那次插入。原有引擎告警、上限、网络格式和缓存行为不变。

### 动态网格容量

原生 DX11 的[动态网格](../src/materialsystem/shaderapidx11/native_dynamic_mesh.cpp)按步长计算单批容量。常规顶点预算 8 MiB，换图小缓冲 384 KiB，顶点和索引各最多 65,535。排队绘制的临时栈满后按需分配独立块，执行或丢弃队列后释放。仍使用 16 位索引。普通动态和软件光照三角形组按[三角形顺序分批](../src/studiorender/triangle_batches.h)，重映射局部索引。源组最多可寻址 65,536 个顶点。眼球、四边形和曲面细分专用路径仍可能跳过。测试构建用 scripts/check-c1-highmesh.ps1 -Run <编号> -ForceBatch 降低限制以检查生产分派。

[内存策略](../src/public/mod_memory_budget.h)在启动和地图释放时依据物理与提交余量调整默认客户端缓存，自动目标最高 512 MiB，锁定条目可能超过目标。显式配置优先。DX11 每秒查询本地预算，达到 90% 时请求驱动 Trim，降至 80% 后重新允许触发。不会主动移除活动纹理或降低画质。

[资源异常日志](../src/public/resource_failure.h)用 RESOURCE_FAILURE 记录文件、来源、原因与回退方式，最近 512 条去重。VTF 优先使用打开时来源，VMT 和 VVD 失败后重新解析，异步期间切换挂载可能导致记录与原始来源不同。

按[网格容量风险](foundation.md#网格容量风险)核对各布局的步长、锁定范围、换图和贴花追加。模型贴花按材质检查 2,048 顶点或索引的回收阈值，按模型最旧记录跨细节层级回收，并在三个绘制入口核对实际可用容量。尚未实机验证单个超密模型和贴花持续超限。

## C1 密集模型与地面贴花

使用 PowerShell 7，先按[隔离 ZIP 样板](runtime-paths.md#zip-装配与验收)准备游戏，再运行[实机驱动](../scripts/check-c1-density.ps1)。已有未改动的样板可复用，每轮单独建目录。

```powershell
./scripts/package-runtime.ps1 -Run c3dense1 -PrepareGame
./scripts/check-c1-density.ps1 -Run c3dense1
node --test tests/runtime/c1-density-evidence.test.cjs
```

首个客户端从街道切到酒店，再返回街道。正常退出后第二个客户端重新进入街道。[场景脚本](../tests/runtime/c1_density.txt)使用基础版 DX11 和固定机位，每次依次拍空场、模型、模型加贴花、清除贴花和移除模型五张图。[临时 VScript](../tests/runtime/c1_density.nut)只放进隔离目录。关闭 Director 并固定队友，场景只验证渲染和资源回收。

- [日志检查](../scripts/c1-density-evidence.cjs)要求两进程使用相同 ZIP 和脚本，地图、镜位、截图与退出记录完整。按实体名和实际模型路径查询购物车数量，必须为 0→24→24→24→0。原版购物车 VVD 的 CRC32 为 `608bf3f6`，最高细节层每实例 2,858 个顶点，24 个实例合计 68,592 个源顶点。遮挡、剔除和分批会影响实际提交，不能将该值当作单次绘制的顶点数。
- 逐个激活六处 `info_projecteddecal`，在街道庭院核对每次增加一处、清除后归零，以及实际位置、表面、裁剪顶点、缓存、Alpha、批处理和非零顶点格式。这里只测 BSP 贴花与多实例同屏，单个超密模型及 StudioRender 蒙皮贴花仍按下方矩阵单独验证。
- [图像复核](../scripts/measure-c1-density.ps1)可用 `-Directory` 传入本轮 `build/perf/install-c3dense1/density_<编号>` 重算。1280×720 图像每隔 4 像素采样，避开 HUD 和右侧队友轮廓。任一颜色通道变化至少 16、移除后各通道与基准相差不超过 8，计为可恢复点。模型区至少 300 点、贴花区至少 100 点，且均需多于残留点。每处贴花另有互不重叠的 18×8 采样窗口，至少恢复 16 点。报告同时列出本段可用的 DX11 显存和逐批次平均每帧绘制数。

迁移前的样板 `c3dense1` 首轮 `e99319c140` 只完成第一个进程，结束标记检查的 PowerShell 参数绑定错误已修。该轮和 `14f6d603c2` 的 32 单位间距都只留下两处目标贴花。后者开场还有四个场景贴花，按动态总数会误判。现先清理背景，再以 72 单位间距逐枚激活并核对坐标。复测 `40d3a81c01` 两进程均退出 0，15 张截图通过，三次街道检查均有六处独立贴花落在面 2821，每处裁剪为四顶点。首次、返回、重启的模型区恢复点为 342、440、394，贴花区为 3,952、3,989、3,962，单处最少恢复 118 点。显存样本分别为 225、240、223 MiB。换图后增加 15 MiB，短场景不足以区分缓存驻留和长期泄漏。

### 模型贴花的投影与回收

迁移前的固定姿势与动作样本见 `git show a2468fb:docs/mod-stability.md`。基础版尚未复验投影、重复追加、姿势变化和清除后的画面。

[投影边界](../src/studiorender/decal_projection.h)保留跨 LOD 少于 255 个槽、网格局部索引 16 位的约束。网格表与投影顶点由函数作用域内的 CUtlMemory 持有，投影失败时不进入历史清理。追加前检查材质顶点链表的 16 位索引，失败时移除当前未完成层的新顶点和索引，并记录模型与 LOD。既有历史清理顺序不变。[渲染测试](../tests/render/render_tests.cpp)验证计数和范围边界，尚未用真实超限模型触发回收分支，也未对超过单次提交容量的几何做分批。

## 优先修复的客户端路径

1. **验证容量与实际提交。** 继续对照密集粒子、绳索、连续贴花及换图的提交范围。未来若重新启用[队列渲染](../src/materialsystem/cmatqueuedrendercontext.cpp)，须先让 ComputeVertexDescription 和 MST_CopyDynamicVB 使用一致的布局，特别是分离的控制流。仅填入通用 Source 顶点步长再整块复制可能造成错位或越界。当前没有证据将附件崩溃归因于 DX11 的容量查询。
2. **先保护生成，再做分批。** 用高密度模型的单次和连续贴花分别复现。先检查构建计数、容量和临时内存，必要时将按输入规模增长的大数组移出栈。按完整三角形和局部索引重映射分批，保留材质、蒙皮、贴花顺序和淡出。遇到超范围或无效输入时记录资源路径和原因，避免无声丢图、破面或整批消失。
3. **核对原版资源与旧 Mod 的覆盖顺序。** 分别检查同名 VMT、只替换 VTF、模型与 VVD/VTX 不匹配、声音脚本冲突、密集粒子和多轮换图。记录每张生效贴图的来源，区分正常换肤和缺失依赖，检查卸载后的材质恢复、引用释放和显存变化。
4. **分开处理硬边界。** 资源预算与可控临时内存先做。模型格式和骨骼扩容先评估工具链，网络实体、快照长度位宽和预缓存协议变化不进入原版互通主线。32 位原生 DLL 需相应 x64 实现。

## 最小验证矩阵

| 场景 | 记录与通过条件 |
| --- | --- |
| 无 Mod → 单个高密度模型 → 相同模型连续贴花 | 记录单次新增与累计索引、顶点、字节、步长及分批。边界前后无崩溃、越界、破面或无故丢贴花。只在离线场景测试 |
| 同一包数、不同内容，再固定内容增加包数 | 分离包数、搜索路径、内容复杂度、纹理驻留、脚本冲突。记录包版本、挂载顺序和最终文件来源 |
| 高清纹理、模型及音频组合，往返换图后移除 | 记录首个错误、地图、进程、CPU 内存与显存高水位和释放趋势。能够恢复原材质、声音和脚本 |
| 自管测试地图出现实体或快照告警 | 分开保存服务端实体分类、表项使用量、全量快照字节与客户端错误。先验证原协议，不在公共服务器做压力测试 |

日常只跑命中的一行。边界计算加入现有 GTest，集成使用现有 `-testscript`。有转储时保留匹配符号。大包实测需给出测试清单、有效负载、完成的地图与剩余限制。不能根据一次未崩溃承诺支持任意数量的 Mod。

## 自动化离线审计

4.1 和 4.2 共用 `scripts/audit-addon-state.cjs` 的只读清单审计。它解析 `addonlist.txt`，记录启用状态、包大小和 SHA-256，检查启用包是否缺失，并能与前一轮快照比较源包是否被改写。该工具不访问 Steam、不启动游戏，也不把离线结果当作真实订阅或联机证据。

```powershell
node scripts/audit-addon-state.cjs --root build/perf/install-mod01/'Game Root/left4dead2' --out build/test-results/mod01-before.json
# 完成一次隔离换图或重启后，用同一目录复核源包是否变化
./scripts/check-mod-stability.ps1 -Root build/perf/install-mod01/'Game Root/left4dead2' -Baseline build/test-results/mod01-before.json
```

`check-mod-stability.ps1` 可选读取客户端日志，只把崩溃、分配失败、实体或快照溢出和源包写入列为诊断证据。`gameRunVerified` 保持为 `false`，除非另有独立的实机脚本和退出码记录。缺包、重复来源或源包变化返回非零，便于接入候选构建流水线。

## 多轮换图与重启证据

候选构建的多轮压力记录放在独立归档目录，每轮包含 `Game Root/left4dead2/console.log`、`exit.txt` 或 `cycle-exit.txt`，以及可选的 PresentMon、内存或显存 CSV。使用 `scripts/check-mod-cycle.ps1` 一次读取多轮，检查地图标记、退出码、首个致命/分配错误、AddonList 和源包摘要，并汇总 CSV 的数值范围。该脚本只读取已经结束的归档，不自动启动游戏，避免多个客户端争用 DLL 或安装目录。

```powershell
./scripts/check-mod-cycle.ps1 -RunDirectory build/perf/install-mod-cycle01,build/perf/install-mod-cycle02 `
  -RequiredMarker 'Map: c1m1_hotel','Map: c1m2_streets' `
  -Output build/test-results/mod-cycle.json
```

4.1 的离线状态顺序固定为启用 → 更新 → 停用 → 退订 → 恢复。每个状态都保留 `addonlist.txt`、挂载顺序、包摘要和恢复后的原材质证据。真实 Workshop 下载、退订和 Steam 登录仍需单独实机记录，离线状态切换不能替代在线验收。
