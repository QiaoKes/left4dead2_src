# DX11 光照性能目标与采样方案

> 基础分支保留工程机制。涉及增强画质、旧样例及旧测量数据的段落仅作历史参考，当前执行范围见[迁移清单](foundation.md)。

**综合验收留给[第五阶段](roadmap.md#第五阶段--最终性能优化与本地验收)执行。** 提前处理原生 DX11 提交开销，按热点运行短测。普通游戏保留 300 FPS 上限。

专项目标为无 Mod、2560×1440、最高画质（暂不启用抗锯齿），平均至少 600 FPS、1% Low 至少 300 FPS。用 `./scripts/measure-perf.ps1 -Scene roof -Warmup 25 -Seconds 12 -Uncapped` 定位问题。仅本地基准同时带 `-perfmonitor -localbaseline -insecure -testscript -perfuncapped` 时临时解除上限。脚本核对采样期每条引擎记录的 fps_max，拒绝跨限帧模式比较。仅有效的解限样本可以通过 Meets600And300。单场景短测不能代表战役和尸潮。

## 参考机与目标

参考机为 i5-12400（6 核 12 线程）、RX 9070 GRE、32 GB 内存，当前显示模式为 2560×1440、144 Hz。按原生分辨率、Release x64、无插帧、无超分、无动态分辨率规划。基准只挂载指定测试资源，重 Mod 和真实联机另列结果。

5.8 使用 3.7 冻结的基础画面和原版资源。固定镜头、分辨率、阴影、纹理和感染者负载，记录实际绘制路径。普通路线、本地尸潮和重 Mod 分开报告。旧四档目标只适用于 `dd02170`，不作为基础版的通过条件。

## 百只尸潮诊断

`./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped` 只在隔离本机测试使用。街道屋顶固定机位，触发时[一次请求生成 144 只普通感染者](../tests/runtime/perf_crowd.nut)，再走原有恐慌事件。使用原版生成接口，不调整数量上限或协议，记录本次 server.dll 哈希。相同机位不保证实体行动一致。前 4 秒用于核对高密度负载，后续会离开视野。

- 每两秒记录存活和前方区域数量。HundredAlive 只表示每次采样均至少 100 只。PERF_INFECTED 每 120 客户端帧采样主视图普通感染者不透明提交，按实体编号去重，不检查最终遮挡或存活。
- PERF_MAT_QUEUE 记录主线程等待上一任务和切换、派发下一任务的墙钟。slow=1 是两者合计至少 1 ms 的单次记录，已包含于 slow=0 的 120 帧汇总。队列、Present 和 GPU 可重叠。不要用平均间隔减去本机服务段推算联机帧率。
- 游戏关闭后可用 `python -B scripts/scheduler-probe.py build/perf/wake.csv --seconds 23` 独立记录 2 ms 睡眠的额外延时，已有文件改用 `--analyze` 读取。取超过中位数至少 1.5 ms 的峰，60 ms 内合并。相邻峰间隔在 ±40 ms 内至少出现三次且超过半数才报告候选周期。只能判断游戏外是否也有类似现象，不能定位具体驱动或进程。

用 `python -B scripts/client-probe.py 采集目录 --baseline 参考目录` 离线对照。两边须为完整 ClientProbe，命令行、地图、时长、脚本、机位相符。输出到采集目录的 client-analysis.html 和 client-analysis.json。旧日志没有的列留空。msUntilRenderComplete 是从 Present 到完成渲染的时间，不能当作输入到屏幕延迟。

[动态缓冲](../src/materialsystem/shaderapidx11/native_mesh.cpp)为顶点、颜色、形变、索引分配独立追加页。常量 b0 仅在支持偏移和动态常量 NO_OVERWRITE 时使用 256 字节对齐的独立 VS、PS 页池，每级最多 128 × 64 KiB，按需创建。首写和换页仍使用 DISCARD，不推测 GPU 已读完的范围。其余设备保持整块绑定。

## Tracy 与材质队列

只用于 Windows x64 隔离诊断。将 [Tracy 0.12.2](https://github.com/wolfpld/tracy/releases/tag/v0.12.2) 源码（提交 c556831ddc6fe26d2fce01c14c97205a9dad46d5）解压到 `build/tools/tracy-0.12.2`，官方 Windows 工具解压到 `build/tools/tracy`。源码 ZIP 的 SHA-256 为 `226120487c293ef6911111fb2a78d60cb0dd6c3abddff5c14da053864c6b96c8`，工具包为 `2c08cc57752007824c1b83e274d2a075d6f1ab4e1184c6ffb265c695aae1618f`。默认关闭，诊断版共享一个仅监听本机的 client_tracy.dll，启动器在加载器锁外管理采集线程。保留 Source 的 GPU 计时和 PresentMon。Tracy 区间记录 CPU 墙钟，不采系统调度栈。

在已配置内容路径的 PowerShell 7 执行。采集器应先于客户端启动，使用未占用的输出路径。

```powershell
xmake f -y --game=y --tests=y --client_trace=y
xmake build -j 10 launcher_install
$capture = Start-Process build/tools/tracy/tracy-capture.exe -WindowStyle Hidden -PassThru -ArgumentList '-a 127.0.0.1 -o build/crowd.tracy'
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped
$capture.WaitForExit(12000)
# $p 为上一步 Evidence 目录
build/tools/tracy/tracy-csvexport.exe -m build/crowd.tracy > "$p/markers.csv"
build/tools/tracy/tracy-csvexport.exe -u build/crowd.tracy > "$p/zones.csv"
python -B scripts/tracy-zones.py $p
python -B scripts/queue-audit.py $p
python -B scripts/client-probe.py $p
xmake f -y --game=y --tests=y --client_trace=n
xmake build -j 10 launcher_install
```

恢复后移走隔离目录 bin 中本次生成的 client_tracy.dll。保留三份 JSON 和原始 trace。按完整区间比较 before、first4s、horde。tracy-zones 按完整 Host.Frame 数归一化，父子区间和并发线程不能相加。queue-audit 对齐同一 QPC 时间轴上的 PERF_MAT_JOB 和 PresentMon，等待拆成派发、接收、回放中 Present、其他回放、回放结束后五段。逐任务日志只覆盖正常交接及 Lock 接管。PERF_DRAW 以 Present 为界，batch_ms 包含 prepare、bind 和 submit，passes 按实例和材质 pass 计数。诊断日志带额外开销，不能代替普通版验收。

### 本地模拟审计

在上述命令中同时启用 `--client_trace=y --simulation_trace=y`，让本地 server.dll 和引擎共用 Tracy 时间线。恢复时两个选项均设为 n。普通游戏不依赖采集库。启动和采集只使用隔离本地基准。

tracy-zones.py 以 Sim.Tick 为边界，仅归入同一线程上完整嵌套的 Sim 区间。inclusiveMsPerTick 对全体 Tick 平均，slowTickInclusiveMs 对耗时最高的 1% Tick 平均，向上取整。父子耗时重叠，Sim.Avoid 包含接触响应，Sim.Nav 只覆盖导航网格更新。模拟慢 Tick 与 Present 慢帧的样本集合不同，不可直接等同。

### 回放分项

开启 client_trace 并运行 ClientProbe 后，`PERF_REPLAY` 按 dispatch_qpc 与 `PERF_MAT_JOB` 一一对应。分析脚本逐任务检查各项 QPC 之和是否等于 end_qpc 减 replay_qpc。缺项、重复、未配对或总和不等的采集不能用于分项对照。`exclusiveMsPerJob` 是每个完整任务的平均独占墙钟时间。它包含线程停顿和探针开销，不能当作 CPU 实际运行时间。

| 字段 | 归属 |
|---|---|
| queue | 进入队列、遍历、收尾及命令外工作 |
| external | 外部传入的函数对象 |
| dynamic / instances | 名称含绘制、网格、解锁或实例的入队函数 |
| targets / copy | 目标、清屏、视口或复制相关的入队函数 |
| state | 其余内部命令，包含未单独分类的工作 |
| studio / draw / present | 模型绘制、DX11 绘制批次、Present 的显式区间 |

同一工作线程始终归入最内层区间。名称分类依据入队函数，无法据此确定底层驱动在等待哪种资源。Tracy 中重叠的父区间用于观察调用关系，不能再加到独占总数中。

材质命令使用每页 64 个指针的帧内存储。单个 pass 只复用连续实例未变的管线绑定，矩阵、动态常量、伤口和骨骼数据按实例处理。动画姿态矩阵至少 4096 个且至少 16 个实例、叶列表至少 1024 项时，主线程可借用至多两个空闲工作线程。实体回调、动画事件、可见列表压缩和帧标记仍按原顺序执行。

## 客户端单次诊断

使用当前 Release x64 隔离构建。保留原版服务端、常规帧率上限与网络协议。此测试只在本地启动原版酒店脚本，不能代表真实联机。采样时保持游戏在前台。PowerShell 7 从仓库根运行，分析脚本仅需 Python 标准库。

```powershell
./scripts/measure-perf.ps1 -Scene horde -Warmup 25 -Seconds 15 -Uncapped -ClientProbe
python -B scripts/client-probe.py build/perf/20261216-092529-595-horde
```

第二行将末尾目录换成第一行打印的 Evidence 路径。只执行第二行就能重复分析旧样本。输出 client-analysis.html 时间线和 client-analysis.json 数据。诊断启用额外计时，标记 Valid=false，不与正式跑分混用。Seconds 为触发后时长，允许 8～20 秒，另外固定记录触发前 8 秒。相同机位，不修改服务端 AI 或实体数量限制。复用原有 PerfLoad，每次确认触发前也有多少感染者。使用 `-PrepareOnly` 可离线检查路线。

- 引擎在测试脚本的两个阶段和结束时记录 PERF_PHASE。host-detail.csv 由主机线程在采样结束后一次写出，最多 32,768 帧。记录现有 Host 各段时长及 [SCR_UpdateScreen](../src/engine/gl_screen.cpp) 内的 QPC 和线程周期。begin 含 BeginFrame 到 VGUI 模拟，setup 含 FRAME_RENDER_START 到视图绘制前，view 包含 V_RenderView，swap 为 CL_TakeSnapshotAndSwap，finish 含 FRAME_RENDER_END 到材质 EndFrame。周期数用于判断线程是否持续执行，不能直接换算成 CPU 时间。服务端墙钟沿用现有引擎段计时。
- [DX11 计时](../src/materialsystem/shaderapidx11/native_device.cpp)在 Present 后记录 PERF_DX11_DETAIL。slow=1 是 ≥8 ms 单区间，slow=0 汇总 120 次并包含慢帧，不能重复求和。只对完整位于同一阶段的块算均值。map_ms 是[上传函数](../src/materialsystem/shaderapidx11/native_mesh.cpp)内 WRITE_DISCARD 和 WRITE_NO_OVERWRITE 的累计调用墙钟，不含 memcpy 或 Unmap。后续输出的 vb、ib、cb 为其顶点、索引、常量缓冲子项，不能重复相加。cache 为静态切片创建，buffer 为动态缓冲创建，tex、upload 为纹理分配和上传，vs、ps、layout 为程序和输入布局创建，present 为提交调用。
- PresentMon 以 Present 入口计时，DX11 以调用返回后计时。按 QPC 时间重叠匹配，不能按帧号相等关联。GPU 查询当前只能可靠解释整帧，阴影和后处理没有独立阶段标记。报告保留最大重叠 ≥50% 的相邻慢区间。所有分段可能重叠。正式优化前按需使用系统调度追踪确认等待来源。
- 日常先复用既有日志。遇到新热点再单次采集，调整上传后用相同场景、关闭诊断复核。普通游戏保持 `fps_max 300`。

## 前台基准与后台诊断

`build/perf/stop-capture.flag` 存在时，采集脚本会在启动游戏前停止。`perf_symbols` 默认检查 engine、client、server 和 materialsystem 四个模块。

### 前台检查

在仓库根目录执行 `pwsh -NoProfile -File scripts/measure-perf.ps1 -Scene roof`。`room` 和 `horde` 分别覆盖街道室内和酒店尸潮。默认从隔离的 Release 客户端采集，PresentMon 放在 `build/tools/PresentMon.exe`，也可通过 `-PresentMon` 指定路径。结果在 `build/perf/` 下按时间分目录保存。

窗口失焦时，`CEngine::Frame` 默认每次最多等待 50 ms。是否等待取决于游戏激活状态，鼠标位置不能单独判断。采集器交叉检查 Windows 前台进程、引擎激活状态、最小化和实际等待。`-perfmonitor` 每秒及状态变化时记录 `PERF_FOCUS` 和 `PERF_FRAME`。帧号与 tick 是附近的时间标记，不能直接当作 Present 的帧号。

需要在切到编辑器后继续跑测试时，使用以下命令。编译选项只影响 `engine` 的 `sys_engine.cpp`，默认关闭。

```powershell
xmake f -m release --game=y --tests=y --sdk_checks=y --perf_background=y
xmake build --shallow engine
xmake build --shallow game_runtime
pwsh -NoProfile -File scripts/measure-perf.ps1 -Scene roof -AllowBackgroundDiagnostic
```

手动启动须同时带 `-localbaseline -insecure -perfbackground`。不写入 `engine_no_focus_sleep`，保留 `fps_max 300`。窗口需保持可见，最小化时 DX11 跳过 Present。后台诊断始终标记 `Valid=false`，只用于排查和回归。正式对照去掉 `-AllowBackgroundDiagnostic` 并保持游戏在前台。恢复普通构建时将 `--perf_background` 设为 `n`，重新构建并装配。

采集参数 `-ExtraArgs '-dx11gputime -dx11stats'` 启用 GPU 计时、绘制提交和显存日志。`gpu.csv` 中 `InWindow` 标出完整落在采样段内的 120 帧块。`submissions.csv` 是整个进程每 300 次提交的计数，包含加载和菜单。`-VProf` 单独运行 CPU 诊断。`-ExtraArgs '-perfcpu'` 复用 Source 分段，`cpu.csv` 包含 120 帧块，`cpu-slow.csv` 记录至少 8 ms 的帧。`join_ms` 是异步服务端任务汇合的墙钟时间，可能包含执行，不能直接视为调度等待。比较相同路线和时长的有效采样可用 `pwsh -File scripts/measure-perf.ps1 -Baseline <基准目录> -Candidate <候选目录>`。

## 测量工具

| 需要回答的问题 | 首选方法 | 使用时机 |
| --- | --- | --- |
| 哪些帧慢、相同负载下两次采样差多少 | [PresentMon CLI](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md) 按进程采样，导出逐帧 CSV | 2.5 起作为外部基准，不要求接入 SDK |
| 慢在模拟、动画还是绘制提交 | [Source VProf](../src/engine/vprof_engine.cpp) 先看已有分组，再用 [WPR](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wpr-command-line-options) 录制和 [WPA](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/cpu-analysis) 解析 CPU 调用栈与调度 | 复现回退、尸潮或周期性卡顿时短录 |
| 各绘制阶段花多久 | [DX11 时间戳查询](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ne-d3d11-d3d11_query) 配合固定镜头开关差分 | 仅报告已有计时标记覆盖的阶段 |
| 是否画错、重复绘制或绑定错误 | [RenderDoc](https://github.com/baldurk/renderdoc) 检查自编译 DX11 客户端的单帧、资源、状态与着色器 | 仅在隔离场景抓帧，抓帧轮次不用于帧率验收 |
| 哪个并行任务让主线程等了很久 | [Tracy 和逐任务对齐](#tracy-与材质队列)定位回放，WPA 核对线程就绪和运行 | 仅隔离诊断构建 |

画质开发不要求开启 PresentMon。进入性能阶段后，基准轮只开 PresentMon。详细采样和最终成绩分轮获取，先测同场景开关采样后的波动。离线 Render Lab 与正式采集分开，无需性能服务或常驻覆盖层。沿用 Xmake、现有 GTest 和 Source `-testscript`。

## 可复现的采样流程

### 选取场景

| 场景 | 复用方式 | 重点指标 |
| --- | --- | --- |
| 普通路线 | 酒店屋顶与街道室内分别跑固定路径，保留转身、开关手电和室内外变化。固定镜头用于单项差分 | 两路线分开报告，取较差结果判断达标。记录平均、Low、GPU 分段和显存 |
| 本地尸潮 | 固定战役位置、难度、队伍、触发方式、持续时间和观察视角。记录存活感染者数量分布、实体数和模拟 tick。负载差异明显时分组重测 | 1% Low、服务端 tick 长尾、主线程等待、蒙皮与阴影 |
| 特效密集 | 同一段火焰、烟雾和动态光事件，另用沼泽查水面与反射 | 透明绘制、过度绘制、场景拷贝和 GPU 峰值 |
| 大量 Mod | 固定包版本、数量和挂载顺序，用无包、常用组合及大量包分别对照 | 冷启动、预热、换图、首见卡顿、内存和显存峰值 |
| 联机 | 区分单机、本地主机、连接指定自建非 VAC 服。第四阶段验证真实联机，第五阶段仅复核已通过的环境 | 分开报告本地帧时间、服务端 tick 和网络波动。远程服务端耗时没有数据就留空 |

2.5 已建立普通路线和本地尸潮样例。第五阶段补充冻结资产和代表性负载。[现有脚本](../tests/runtime/rendercompare.txt)包含启动、等待、截图和换图，适合[画面对照](build.md#固定视角画面对照)。复用镜头和检查点，另设稳定采样段。回放可以测渲染，验证 Director、导航和物理时需要真实本地模拟。`-localbaseline` 跳过常规插件扫描，不能用来证明 Workshop 性能。

### 固定运行条件

1. 使用隔离运行目录和明确的 Release 构建。记录提交、工作区改动、资源 Build、CPU、GPU、驱动、窗口大小、刷新率、垂直同步、驱动限帧、画质和 Mod 清单。保持游戏窗口前台。
2. 光照吞吐对照使用 `-windowed -noborder -w 2560 -h 1440 -mat_vsync 0`。保持 [PC 默认限帧](../src/engine/sys_engine.cpp)，进图后只查询 `fps_max`。本地[开图](../src/engine/sv_main.cpp)会恢复默认值。核对实际交换链尺寸、日志 `vsync 0` 和 Present 模式。用玩家正常同步配置另测 144 Hz 显示体验，两组结果分开。
3. 性能运行使用默认材质队列设置，记录配置值及实际线程模式。[可选 DX9 双后端对照](build.md#固定视角画面对照)强制 `mat_queue_mode 0`，且该变量可存档。使用独立配置或确认测试目录未沿用该值。不能仅凭 `-1` 判断实际启用了多线程。
4. 仅测稳定游玩时先预热约 30 秒，确认地图就绪后再取连续 60 秒。性能优化期先测受影响场景一次，出现差异或做里程碑对照时按 A/B、B/A、A/B 交替跑三对。比较各轮中位数并附范围。变化落在重复运行波动内时不下结论。保留真实游玩卡顿，启动、换图、失焦和抓图分开记录。

### PresentMon 采集示例

以下为 2.5 接入示例。准备好官方 x64 控制台程序并将其路径放入当前会话的 `PRESENTMON_EXE`。游戏已在隔离目录运行并完成预热时，从仓库根目录执行。脚本核对进程路径，延迟 5 秒以便窗口回到前台。自动化时由场景脚本标记有效窗口，避免依赖人工切换时机。

```powershell
$pm = $env:PRESENTMON_EXE
if (!$pm -or !(Test-Path -LiteralPath $pm -PathType Leaf)) { throw 'Missing PresentMon CLI' }
$exe = (Resolve-Path 'build/windows/x64/release/game/left4dead2.exe').Path
$game = @(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue | Where-Object Path -eq $exe)
if ($game.Count -ne 1) { throw 'Expected one isolated Release client' }
$out = New-Item -ItemType Directory -Force -Path 'build/perf'
$csv = Join-Path $out.FullName "frames-$(Get-Date -Format yyyyMMdd-HHmmss-fff).csv"
& $pm --process_id $game[0].Id --delay 5 --timed 60 --terminate_after_timed --v1_metrics --output_file $csv
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $csv)) { throw 'Capture failed' }
Import-Csv -LiteralPath $csv | Group-Object ProcessID,SwapChainAddress | Select-Object Count,Name
```

固定工具版本和 [1.x 列格式](https://github.com/GameTechDev/PresentMon/blob/v1.9.2/README.md#csv-columns)。按 PID 和主交换链筛选，核对窗口与场景时间，保留应用提交但未显示的帧，单列显示结果。首个无前序时间的样本不参与统计。遇到缺列、丢事件、窗口切换或样本中断先核实原因，不能拼接不同交换链或删除长帧改善结果。

### 统一统计口径

设有效 `msBetweenPresents` 为 `t`，单位毫秒，样本数为 `N`。先算每轮，再比较各轮结果。

| 指标 | 项目口径 |
| --- | --- |
| 平均 FPS | `1000 × N / sum(t)` |
| 1% Low | `1000 / mean(最慢 ceil(N × 0.01) 个 t)` |
| 0.1% Low | 同法取最慢 0.1%，同时报告样本数。样本过少时仅作诊断 |
| P50 / P95 / P99 / P99.9 | 帧间隔升序排列，按 `ceil(N × 分位数)` 取第几个样本。P99 的倒数与本项目 1% Low 分开记录 |
| 卡顿 | 每分钟超过 16.67 ms、33.33 ms 的次数，附最长帧及当时事件。冷启动和换图另报秒数 |

[原生设备层](../src/materialsystem/shaderapidx11/native_device.cpp)接通后，`-dx11stats` 每 300 次 Present 汇总一次，只用于快速排查。各组分位数无法还原整段 Low，累计上传量和实例数也不能直接当成单帧数据。

## 从慢帧定位原因

1. **先核对画面和负载。** 固定机位和预热时间，比较同一场景的世界、模型、阴影和透明绘制。逐项排除漏绘和设置差异，再用相同设置采集尸潮。
2. **再检查 CPU。** [VProf 命令](../src/engine/vprof_engine.cpp)按帧延迟执行，依次在不同帧运行 `vprof_on`、`vprof_reset`，复现后执行 `vprof_generate_report` 和 `vprof_off`。[默认级别](../src/public/tier0/vprof.h)保留预算分组，详细节点可能被编译掉。需要函数级证据时，使用带匹配 PDB 的优化构建。WPR 的 `CPU` 配置短录问题时段，WPA 用 `CPU Usage (Sampled)` 找热点，用 `CPU Usage (Precise)` 区分运行、等待和已就绪未调度。只停止本次发起的录制。
3. **核对关键路径。** 从[主循环](../src/engine/host.cpp)、[服务端模拟](../src/game/server/gameinterface.cpp)、[Director](../src/game/server/terror/director.cpp)、[NextBot](../src/game/server/nextbot/nextbotmanager.cpp)及[材质队列](../src/materialsystem/cmaterialsystem.cpp)定位。不要把渲染帧和模拟 tick 一一对应。CPU 和 GPU 可重叠，不能直接相加或用整机 CPU 占用排除单线程瓶颈。
4. **分段测 GPU。** `-dx11gputime` 在即时上下文中按帧使用一组 `TIMESTAMP_DISJOINT` 包围成对 `TIMESTAMP`。结果跨帧读取，未就绪时跳过，不忙等或强制刷新。记录查询溢出、无效计时和覆盖率，换图及设备关闭时释放。整帧与子区间分开汇总，对重叠区间单独标注，避免重复计算。
5. **只优化有证据的部分。** 两轮都触及帧率上限时看各段毫秒数和等待。若只在首次看到新资源时卡顿，用 WPR 的文件和磁盘配置另录首次加载。若 GPU 分段随分辨率明显变化，优先检查相应效果。修复后先复跑同一场景，最后关闭详细诊断复核。

## 自动化交付边界

[measure-perf.ps1](../scripts/measure-perf.ps1) 复用 `-testscript` 选择场景、记录进程与采样窗口、调用 PresentMon、汇总 CSV 和比较结果。保留游戏检查点和退出码，区分采集失败、画面差异和性能回退。

原始 CSV、ETL、抓帧、符号和配置保存在 `build/perf/` 或本机符号目录。提交到 `docs/` 的摘要只写构建、场景、设置、样本量、各场景结果、瓶颈证据和下一项改动。新增计算逻辑复用已有测试体系，普通构建和游戏运行不依赖这些分析工具。

## RenderDoc 单帧检查

基础版仅保留 [Render Lab](render-lab.md) 的可选捕获。旧游戏内 SDK 配置及抓帧命令仅见 `git show dd02170:docs/performance.md`。

## 快速性能回归工具

日常执行 [Render Lab](render-lab.md)，不反复启动游戏。离屏计时和游戏采样分开判定，见[黄金图与性能](render-lab.md)。需要排查时复用上面的 `measure-perf.ps1`，先检查两轮有效性、硬件、驱动、场景、负载、画质、分辨率、工具版本和前台状态。只传已裁剪的同条件主交换链数据，裸 CSV 无法证明这些条件相同。

```powershell
python scripts/analyze-presentmon.py build/perf/candidate/main-chain.csv --baseline build/perf/baseline/main-chain.csv --thresholds tests/performance/thresholds.json --json build/perf/comparison.json
```

单轮输出平均 FPS、1% Low 和各指标 P50、P95、P99。带 QPCTime 时各列只统计两端均在采样窗内的完整间隔。默认比较提交间隔和 GPU 活跃时间 P95，阈值分别为 +5% 和 +8%。显式选择 CPU 帧时间时需有相应列，阈值 +5%。这些是初始预警值，正式签收仍需复测波动。缺少指标不能用显示间隔或其他计时替代。

在独立诊断轮，对已启动的隔离客户端可另开终端执行：

```powershell
$exe = (Resolve-Path build/windows/x64/release/game/left4dead2.exe).Path
$client = @(Get-Process left4dead2 | Where-Object Path -eq $exe)
if ($client.Count -ne 1) { throw 'Expected one isolated client' }
./scripts/sample-render-load.ps1 -ProcessId $client[0].Id -Samples 10 -OutputFile build/perf/load.csv
```

约每秒记录进程 CPU 时间增量占逻辑处理器总时间的比例、该 PID 最忙 3D 引擎的占用、工作集和私有内存。GPU 计数器不可用时留空。占用率无法代替单帧耗时或显存。分段仍用 `-perfcpu` 和 `-dx11gputime`，失败样本按需用 RenderDoc，Tracy 保留为可选诊断方案。
