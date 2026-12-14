# DX11 光照性能目标与采样方案

> 基础分支保留工程机制。涉及增强画质、旧样例及旧测量数据的段落仅作历史参考，当前执行范围见[迁移清单](foundation.md)。

**正式基准与优化留给[第五阶段](roadmap.md#第五阶段--最终性能优化与本地验收)执行。** 2.5 已接入基本诊断。当前以可玩场景和画面覆盖为主，日常不跑基准。只有崩溃、内存无界增长或严重停顿才做针对性短检查。最终保留 PC 原有的 300 FPS 上限。

## 参考机与目标

参考机为 i5-12400（6 核 12 线程）、RX 9070 GRE、32 GB 内存，当前显示模式为 2560×1440、144 Hz。按原生分辨率、Release x64、无插帧、无超分、无动态分辨率规划。基准只挂载指定测试资源，重 Mod 和真实联机另列结果。

**5.8 先测原版资源、无包、默认增强的实际体验。** 下表保留开发组合的优化目标，指定 PBR 包用于额外的材质负载测试。两组分开报告，不能用无包结果代替 PBR 压力结果。FPS 按应用提交帧计算，重点观察本地主机模拟尸潮时的慢帧。历史样本见[第二阶段验收记录](dx11-acceptance.md)。

| DX11 开发对照 | 固定开启的效果 | 普通路线平均 FPS | 平均帧间隔预算 | 普通 1% Low | 本地尸潮 1% Low |
| --- | --- | ---: | ---: | ---: | ---: |
| 0 旧光照 | 原版材质、烘焙光照、原有动态光和阴影 | 290～300 | ≤ 3.45 ms | 240 | 180 |
| 1 PBR | 上述场景使用指定 PBR 材质包和 IBL | 280 | ≤ 3.57 ms | 210 | 165 |
| **2 屏幕空间 GI** | **PBR、IBL、GTAO、半分辨率 SSGI** | **240** | **≤ 4.17 ms** | **180** | **144** |
| 3 增强反射 | 在实时 GI 档上提高 SSGI 采样质量并加 SSR | 180 | ≤ 5.56 ms | 144 | 120 |

- **先确认效果真的开启。** 同一场景保持镜头、阴影、纹理、动态光源和感染者负载一致。记录材质包版本、PBR 实际绘制数量或覆盖率、GI 内部分辨率、采样数、历史有效性和反射路径。2.6 的单道具样例只能验证功能。缺少代表性覆盖、材质回退或关掉某项效果时，不计作对应档位通过。
- **从慢帧倒推工作量。** 实时 GI 档普通路线最慢 1% 的帧平均要控制在 5.56 ms 内，尸潮为 6.94 ms。若旧材质下尸潮已经超出这个时间，优先调查基础路径和模拟。不要用降低感染者数量或放慢游戏 tick 达标。
- **区分吞吐和实际显示。** 300 FPS 对应 3.33 ms。两种配置都靠近限帧时，报告 CPU 关键线程工作与等待、GPU 各段耗时及慢帧差值。不能据此推算无限帧率。144 Hz 的显示节奏另测，记录显示帧间隔和长间隔次数。
- **只按实测分配预算。** 从 280 到 240 FPS 的平均帧间隔只多约 0.60 ms。若 PBR 已经受 GPU 限制，GTAO 和 SSGI 需要共享这部分增量。若受限于 CPU 或限帧，要先测 GPU 余量。两档间隔差不能直接当作 GI 耗时。

## 前台基准与后台诊断

### 四档复现

以下四档命令只适用于增强快照。基础版使用 `./scripts/measure-perf.ps1 -Scene roof` 等原版场景，不传画质预设。基础版 `perf_symbols` 仅覆盖 engine、client、server、materialsystem。

显式 `-dx11quality 0` 固定旧光照。无参数时优先用有效保存值，否则当前使用内置档 0。`1` 开 PBR 与 IBL，`2` 加 GTAO、6 样本 SSGI 和 SMAA High，`3` 使用 12 样本 SSGI、SSR 和 SMAA Ultra。按[画质设置](visual-upgrade.md#玩家画质设置)记录实际开关。比较光照成本时固定 `-dx11smaa 0`，测默认体验时保留预设 AA。`-dx11pbr`、`-dx11ibl`、`-dx11gtao`、`-dx11ssgi`、`-dx11ssr` 各接 `0` 或 `1`，重启生效。SSR 依赖 IBL，IBL 依赖 PBR。诊断时可用 `-dx11scene 11` 至 `14` 显示环境可见度、间接光放大 16 倍、反射置信度和反射颜色。

以下命令用于复现历史样例。3.7 与 4.5 均冻结后，固定构建与负载，分开记录无包默认画面、指定 PBR 包和重 Mod。注明生效资源、分辨率、开关与实际绘制路径。

```powershell
./tests/runtime/new-pbr-fixtures.ps1 -Variants coverage,gray
$pack = (Resolve-Path build/perf/fixtures/pbr-coverage).Path + '\pak01'
$opts = '-dx11stats -dx11gputime -perfcpu'
./scripts/measure-perf.ps1 -Scene roof -Quality 3 -PbrVpk $pack -ExtraArgs $opts -OutputDir build/perf/example/roof-3
./scripts/report-quality.ps1 -Directory build/perf/example -OutputDir build/perf/example-report
```

同组各档挂载相同的 VPK，0 档复用原材质字段。覆盖包只涉及 14 个道具材质，实际进入镜头的数量取决于路线。`diagnostics.json` 的 `Effects` 为全进程提交记录，不能推算像素占比或 SSR 命中率。`quality.csv` 按场景、分辨率、构建、资源包和计时条件分组，列出各轮中位数与范围。`quality.json` 保留原始目录，`rejected.csv` 说明无效原因。采样窗第一个 300 帧提交块可能包含预热，汇总将其排除。CPU 渲染段包含等待，不能和 GPU 耗时相加。

正式采样启动时只请求一次前台，预热结束时失焦则不启动 PresentMon，采样中失焦提前停止。创建 `build/perf/stop-capture.flag` 可阻止队列继续启动新样本，移除该文件后恢复。仅在需要分析优化版调用栈时加 `--perf_symbols=y`，再用 `scripts/check-perf-symbols.ps1` 校验。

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
| 哪些帧慢、不同光照档差多少 | [PresentMon CLI](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md) 按进程采样，导出逐帧 CSV | 2.5 起作为外部基准，不要求接入 SDK |
| 慢在模拟、动画还是绘制提交 | [Source VProf](../src/engine/vprof_engine.cpp) 先看已有分组，再用 [WPR](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/wpr-command-line-options) 录制和 [WPA](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/cpu-analysis) 解析 CPU 调用栈与调度 | 复现回退、尸潮或周期性卡顿时短录 |
| 阴影、GI、反射各花多久 | [DX11 时间戳查询](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ne-d3d11-d3d11_query) 配合固定镜头开关差分 | 2.5 建立计时，2.6～2.7 逐项接入 |
| 是否画错、重复绘制或绑定错误 | [RenderDoc](https://github.com/baldurk/renderdoc) 检查自编译 DX11 客户端的单帧、资源、状态与着色器 | 仅在隔离场景抓帧，抓帧轮次不用于帧率验收 |
| 哪个并行任务让主线程等了很久 | 先看 WPA。跨线程依赖仍无法解释时，再评估 [Tracy](https://github.com/wolfpld/tracy) 的任务、锁和 DX11 时间线 | 5.3 按需试点，保持可关闭，不随游戏强制分发 |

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

现有 [`-dx11stats`](../src/materialsystem/shaderapidx11/dx11_backend.cpp) 每 300 次 Present 汇总一次，只用于快速排查。各组分位数无法还原整段 Low，累计上传量和实例数也不能直接当成单帧数据。

## 从慢帧定位原因

1. **先分离光照开销。** 固定镜头依次比较旧材质、PBR + IBL、再加 GTAO、再加 SSGI、提高 GI 采样、最后加 SSR。每轮只变一项。保持时域预热一致，对照室内亮度、运动拖影和遮挡变化。用同一档再跑尸潮，检查 CPU 是否先超时。
2. **再检查 CPU。** [VProf 命令](../src/engine/vprof_engine.cpp)按帧延迟执行，依次在不同帧运行 `vprof_on`、`vprof_reset`，复现后执行 `vprof_generate_report` 和 `vprof_off`。[默认级别](../src/public/tier0/vprof.h)保留预算分组，详细节点可能被编译掉。需要函数级证据时，使用带匹配 PDB 的优化构建。WPR 的 `CPU` 配置短录问题时段，WPA 用 `CPU Usage (Sampled)` 找热点，用 `CPU Usage (Precise)` 区分运行、等待和已就绪未调度。只停止本次发起的录制。
3. **核对关键路径。** 从[主循环](../src/engine/host.cpp)、[服务端模拟](../src/game/server/gameinterface.cpp)、[Director](../src/game/server/terror/director.cpp)、[NextBot](../src/game/server/nextbot/nextbotmanager.cpp)及[材质队列](../src/materialsystem/cmaterialsystem.cpp)定位。不要把渲染帧和模拟 tick 一一对应。CPU 和 GPU 可重叠，不能直接相加或用整机 CPU 占用排除单线程瓶颈。
4. **分段测 GPU。** `-dx11gputime` 在即时上下文中按帧使用一组 `TIMESTAMP_DISJOINT` 包围成对 `TIMESTAMP`。结果跨帧读取，未就绪时跳过，不忙等或强制刷新。记录查询溢出、无效计时和覆盖率，换图及设备关闭时释放。整帧与子区间分开汇总，PBR 与旧路径共用前向绘制时采用开关差分，避免重复计算。
5. **只优化有证据的部分。** 两档都触顶时看各段毫秒数和等待。若只在首次看到新资源时卡顿，用 WPR 的文件和磁盘配置另录首次加载。若 GPU 分段随分辨率明显变化，优先检查相应效果。修复后先复跑同一场景，最后关闭详细诊断复核。

## 自动化交付边界

2.5 已通过 [measure-perf.ps1](../scripts/measure-perf.ps1) 和 report-quality.ps1（`../scripts/report-quality.ps1`） 复用 `-testscript`，负责选场景、记录进程与时间窗口、调用 PresentMon、汇总 CSV 和比较结果。保留游戏检查点和退出码。引擎新增标记使用帧号、模拟 tick、场景名与高精度时间，便于跨工具匹配。采集失败、效果未生效和性能未达目标分别记录。

原始 CSV、ETL、抓帧、符号和配置保存在 `build/perf/` 或本机符号目录。提交到 `docs/` 的摘要只写构建、场景、设置、样本量、各档结果、瓶颈证据和下一项改动。新增计算逻辑复用已有测试体系，普通构建和游戏运行不依赖这些分析工具。

## RenderDoc 单帧检查

以下游戏内捕获操作仅适用于 `dd02170`。基础版移除了无调用方的 `renderdoc_sdk` 选项，Render Lab 可选捕获仍独立保留。

在隔离的本地客户端使用官方 Windows x64 便携包。普通构建的 `renderdoc_sdk` 为空，不包含抓帧接口。诊断构建只查询启动器已加载的模块，不复制 DLL 到游戏目录。使用 `-localbaseline -insecure -dx11capture N`，在第 N 次主视图合成之后请求捕获下一帧。选择 2 或 3 档，或主动开启一项屏幕空间效果。场景尺寸变化会重置合成计数，只发起一次抓帧请求。

以下命令在仓库根目录运行，要求已按[构建与测试](build.md)装配隔离客户端，已生成覆盖包。抓帧和回放均不能计入性能对照。使用未占用的测试脚本名，保留已有文件。

```powershell
$sdk = (Resolve-Path build/tools/renderdoc/RenderDoc_1.47_64).Path
$stage = (Resolve-Path build/windows/x64/release/game).Path
$pack = (Resolve-Path build/perf/fixtures/pbr-coverage).Path + '\pak01'
$out = (New-Item -ItemType Directory "build/perf/rdoc-$(Get-Date -Format yyyyMMdd-HHmmss)").FullName
xmake f -m release --game=y --tests=y --sdk_checks=y --perf_background=y "--renderdoc_sdk=$sdk"
xmake build --shallow shaderapidx11
Copy-Item build/windows/x64/release/shaderapidx11.dll "$stage/bin" -Force
$name = "rdoc_$([guid]::NewGuid().ToString('N')).txt"
$file = "$stage/left4dead2/testscripts/$name"
Copy-Item tests/runtime/smoke_fire.txt $file
try {
    & "$sdk/renderdoccmd.exe" capture -w -d $stage -c "$out/frame" "$stage/left4dead2.exe" -game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript $name -condebug -perfbackground -dx11stats -dx11quality 3 -dx11capture 1200 -vpk $pack +sv_lan 1
    $capture = (Get-ChildItem $out -Filter '*.rdc' -File | Select-Object -First 1).FullName
    if (!$capture) { throw 'No capture was saved' }
    & "$sdk/renderdoccmd.exe" thumb -o "$out/thumb.png" $capture
    & "$sdk/renderdoccmd.exe" replay -l 1 $capture
} finally {
    Remove-Item -LiteralPath $file
    xmake f --renderdoc_sdk=
    xmake build --shallow shaderapidx11
    if (!$LASTEXITCODE) { Copy-Item build/windows/x64/release/shaderapidx11.dll "$stage/bin" -Force }
}
```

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
