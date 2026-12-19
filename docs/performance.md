# 性能分析与回归

## 实玩采集重构验收

按下列条件验收。保留正常认证和安全检查，历史实验涉及关闭认证的流程停用。

1. 盘点 Xmake、启动器、Tier0、Tracy、VProf、调用栈、GPU 查询、PresentMon 和专项脚本。验证替代方案后再清理重复实现，保留自动基准、历史日志回放和独立 Render Lab。
2. 统一默认关闭、轻量实玩、深度诊断的入口。自检实际启用项与符号。隔离实玩无需测试脚本，可单独停止采集，保留 fps_max 300。解限与行为实验单独隔离，发布版排除诊断依赖。
3. 用会话、QPC、线程、帧号、Tick 和队列标记关联渲染与 Present。记录地图、视角、焦点、菜单、加载、战斗、感染者数量、实际队列模式和手电筒状态。
4. 复用 [Tracy](https://github.com/wolfpld/tracy) 分析模拟、AI、物理、骨骼、场景列表、材质提交和等待。深度模式验证优化版 PDB 匹配与函数源码定位，必要时用 ETW 查调度。区分自身、嵌套耗时与采样占比。
5. 参考 [Wicked Engine](https://github.com/turanszkij/WickedEngine/blob/master/WickedEngine/wiProfiler.cpp) 和 [MiniEngine](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/MiniEngine/Core/EngineProfiling.cpp)，复用 DX11 异步查询，分开统计世界、模型、阴影、手电筒、透明与粒子、MSAA 解析、后处理和 UI，关联绘制量。
6. 参考 [Perfetto](https://github.com/google/perfetto/blob/main/docs/concepts/buffers.md) 有界缓存。对尖峰和持续低帧保存前 5 秒、后 3 秒，合并重叠窗口，限制磁盘占用，统计丢事件与无效查询。
7. 停止或退出后自动生成可回放报告。按负载比较慢帧与正常帧，展示时间线、FPS、1% Low、P99、热点和未解释时间。缺失证据标未知，避免把 GPU 空闲直接归因到具体 CPU 函数。
8. 构建默认与诊断版，跑受影响 GoogleTest、Python 回放、完整性和行为回归。相同负载交替对照，轻量模式平均 FPS 损失目标 ≤2%，核对 1% Low 和慢帧。连续实玩至少 30 分钟，覆盖切图、战斗、同视角开关灯。抽查慢帧能追到阶段、线程与深度采样函数，归档报告和未通过项，更新使用文档。

## 自由实玩

普通启动不采集。用 [play_capture.py](../scripts/play_capture.py) 在本仓库隔离 Release 目录启动游戏，默认 2560×1440、无 Mod、保留认证和 300 FPS 上限。需要已运行的 Steam、已准备的游戏内容及 build/tools/PresentMon.exe。工具校验模块清单，默认仅监听这次启动的进程。不要重复启动。

```powershell
python -B scripts/play_capture.py --seconds 300
# 在另一个终端传入本次打印的 Evidence 目录，可提前结束采集并保持游戏运行
python -B scripts/play_capture.py --stop $Capture
# 已保存的会话可以随时重新生成报告
python -B scripts/play_review.py $Capture
```

轻量模式默认 1800 秒。实玩轻量和深度模式从首个前台游戏帧开始计时，总时长上限另加 300 秒用于选图和加载，超时后仍保留游戏。可用 `--map c1m2_streets` 直接进本地地图。仅对照帧率可用 `--mode off`，只记录 PresentMon。附加 `--verify` 运行[街道开关灯脚本](../tests/runtime/play_trace.txt)，该脚本会退出游戏。自由实玩不传这个选项。测固定场景开销用 `measure-perf.ps1 -Scene room -Uncapped` 交替加减 `-PlayOverhead`，诊断样本不进入正式基准。

深度模式需要[Tracy 工具和源码](#tracy-与材质队列)，默认 60 秒，上限 300 秒。启用本机 Tracy 区间与优化构建 PDB，按 GUID 和 Age 校验符号。只覆盖已标记的函数，火焰图显示嵌套区间，并非全进程栈采样。若仍有大段无法解释的时间，再用 Windows Performance Recorder 和 WPA 采样 CPU 与调度。实玩不会挂起游戏线程采样。诊断版不能打包，切回默认配置后重建再发布。

```powershell
xmake f -y --client_trace=y --simulation_trace=y --perf_symbols=y
xmake build -j 6 game_runtime
python -B scripts/play_capture.py --mode deep --seconds 90
# 游戏退出后恢复
xmake f -y --client_trace=n --simulation_trace=n --perf_symbols=n
xmake build -j 6 game_runtime
```

打开 review.html，先查有效实玩帧数、缺失和丢事件，再看最慢帧的线程、时间线和同负载差异。原始事件在 events.log，提交数据在 frames.csv，逐帧表为 play-frames.csv。深度会话另存 capture.tracy、markers.csv、zones.csv、symbols.csv。run.json 记录构建哈希、进程状态和窗口截断。脚本退出前等待文件归档。异常时保留证据，不能把缺项当零。

采集时按主机帧工作时间触发，离线优先用匹配的 Present 间隔。单帧 ≥16.67 ms 或连续 5 帧 ≥8.33 ms 时合并前 5 秒、后 3 秒的窗口。window-*.log 是原始片段，完整日志用于回放，两种时钟的触发次数可以不同。缓冲默认 32 MiB，窗口合计 128 MiB，游戏事件日志上限 2 GiB。GPU 时间戳跨度可能包含提交间隙，不能替代 GPU Busy。投射光分段可能含其他光源，阴影深度单列。玩家开关状态以游戏事件为准，分组均值不构成因果对照。

## 参考机与目标

PresentMon 无法输出显示事件时，可给 `measure-perf.ps1` 的采集或 CSV 汇总命令加 `-PresentOnly`，仅诊断 DXGI 提交间隔。显示模式与丢帧数未知，这类结果不进入正式回归。

参考机 i5-12400、RX 9070 GRE、32 GB，2560×1440、原版最高画质、8× MSAA。[性能验收](roadmap.md#性能验收)只计有效的持续移动和战斗段。

## 原版与项目三组对照

同机对照 Steam 原版、项目手动 DX9 和默认 DX11。比较优化时固定改动前后构建、地图、画质、视角、输入和挂载。训练图室外空地、官方路线和重 Mod 分开。记录帧时间分布、平均 FPS、1% Low、P99 和最长连续慢帧，标出加载和召唤尖峰。先验证[游戏负载](official-compatibility.md#导演与游戏行为对照)。

`measure-perf.ps1` 需要隔离 game、前台焦点及 PresentMon（默认 `build/tools/PresentMon.exe`）。默认 `fps_max 300`，只有隔离基准允许 `-Uncapped`。`-Scene room` 为街道定点，`roof` 为旅馆屋顶，`horde -Crowd` 为固定尸潮。`-PrepareOnly` 只生成测试脚本。`-Baseline $A -Candidate $B` 比较两份有效常规运行。移动射击的 `-ClientProbe` 带诊断开销，不能据此判定达标。

## 日常快速验证

PC 默认开启并行预处理（`cl_threaded_bone_setup 1`）。控制台输入 `cl_threaded_bone_setup 0` 可回退到按需计算。复现旧基线须显式选择 0。实体模拟结束后，只对上一帧有纯顶点请求且缓存匹配的独立普通感染者预处理。涉及父子依赖、附件请求、IK、布娃娃或程序骨等情况沿用按需路径。筛选通过数和任务失败数不能证明最终姿态、附件和像素一致。

寻路审计在隔离场景追加 `-Trace -ExtraArgs '-perfnavgeometry -perfchasecheck'`，对每个可提前结束的位置继续完整搜索。核对 PERF_CUT 与 PERF_CUT_CHECK 数量相等且全部 equal=1。此项只比较同一搜索的候选路径和最终路径，不能独立验证高度差缓存或后续随机序列。

通过受影响的单测和渲染对照后，每批改动先跑一次相关实机场景。发生回退时先检查原始帧段、负载和输入。里程碑验收再跑下列完整基准。

历史骨骼姿态实验需要旧启动条件，当前停用。实玩计时不会开启姿态、导航和模拟实验。

骨骼对照仅限独立普通感染者。父子与额外依赖、骨骼合并、附件请求、IK、布娃娃和忙锁等保留按需路径。eligible 和 failed 记录筛选与执行结果。

若 PresentMon 缺失，仅可在 BEGIN 到 END 内用 trace-frames.csv 连续帧的 QPC 差统计 DX11 提交间隔，注明探针和负载差异，不参与正式基线。

## 正式基准与回归

2026-12-18 冻结[九轮结果与 SHA-256](../tests/performance/baseline-dx11.json)，原始目录为 build/perf/ 下对应 id。参考机 DX11、2560×1440、8× MSAA、16× AF，关闭诊断。每轮 8 秒，持续移动输入和开火，含被围住后位移受阻的时间。该短段用于优化回归，完整路线仍需验收。

| 场景 | 平均 FPS | 1% Low | P95 ms | P99 ms |
| --- | ---: | ---: | ---: | ---: |
| 官方街道 | 167.21 | 44.37 | 12.76 | 19.16 |
| 训练图单包 | 178.41 | 64.90 | 9.72 | 11.81 |
| 训练图 73 包 | 180.88 | 69.20 | 9.63 | 11.58 |

只读训练图使用 -readonlyaddons 替代会跳过挂载的 -localbaseline。两种隔离模式均需 -perfmonitor、-perfuncapped、+sv_lan 1 和 -testscript 才触发基准解限。

在隔离目录用 PowerShell 7 运行，关闭编译、Tracy 和其他游戏。每种场景独立重复三次，保留每轮原始数据，按指标取中位数。训练图包目录包含 addonlist.txt 和 addons/，重 Mod 使用同一训练图及固定挂载清单。

```powershell
$run = @{ Scene='horde'; Crowd=$true; CrowdRoute='combat'; Warmup=8; Seconds=8; Uncapped=$true }
./scripts/measure-perf.ps1 @run
./scripts/measure-perf.ps1 @run -TrainingPack build/yardpacks/single
./scripts/measure-perf.ps1 @run -TrainingPack build/yardpacks/real
./scripts/measure-perf.ps1 -Baseline $A -Candidate $B -OutputDir build/perf/comparison
```

- 保留导演和队友，创建 150 只普通感染者，触发尸潮并等待 1 秒后计时。每秒记录玩家位置与开火，每 2 秒检查存活数。150 指成功生成数，存活数随战斗变化。用 route.csv、load.csv 核对移动和负载。
- 只有 summary.json 的 BaselineEligible 为真才纳入正式战斗基线。Valid 也允许其他分辨率和固定视角的同条件对照。Meets300And120 单列达标结果。检查 hashes.csv、content.txt、run.json 可追溯构建、地图与挂载、设备和画质。
- 比较两份运行目录时复算主交换链，核对环境、脚本、路线和负载。退出码 0 表示通过，1 表示无效或不可比，2 表示平均 FPS、1% Low、P95 或 P99 任一退化超过[阈值](../tests/performance/thresholds.json)（当前 5%）。查看 comparison.json 和 comparison.csv。单次超限须核对重复测量和负载，保留所有结果。

## 统一逐帧诊断

在隔离目录使用 PowerShell 7 和 Python 3，确保 engine、client、materialsystem、shaderapidx11 来自同次构建。默认不启动详细诊断。采集示例：

```powershell
./scripts/measure-perf.ps1 -Scene room -Trace -Warmup 4 -Seconds 4 -Width 1280 -Height 720
./scripts/measure-perf.ps1 -Scene horde -ClientProbe -Crowd -CrowdRoute combat -Warmup 8 -Seconds 12
python -m unittest discover -s tests/performance
```

`-ClientProbe` 自动启用 `-Trace` 并保留尸潮分段、屏幕阶段和行为验证。引擎的 [统一开关](../src/public/tier0/perf_trace.h) 在脚本深度诊断中要求 `-perftrace -perfmonitor -localbaseline -testscript`。移除旧 CPU、GPU 汇总入口和单独的绘制顺序采样。可选 [Tracy 与材质队列](#tracy-与材质队列) 使用同一开关。诊断异步写入独立事件文件，所有 Trace 运行标为 Valid=false，正式测帧关闭诊断。

[分析器](../scripts/perf_trace.py) 在游戏退出后读取 events.log 并按采样窗口生成文件。可用 `python scripts/perf_trace.py <日志> <输出目录> --begin <起始QPC> --end <结束QPC> --radius 5` 重放。窗口左闭右开，原始 PresentMon 的 frames.csv 单独保留。

| 文件 | 读法 |
|---|---|
| trace.json、cpu.csv | 完整 CPU 帧、主机 Tick、各阶段墙钟和关联覆盖率。CPU 样本要求起止均在窗口内，渲染按 Present 结束时间选取，数量可不同 |
| trace-frames.csv | 每行一次 Present。主机帧号随材质队列标记传递，异步 GPU 结果按原提交号回填。缺少关联时留空，异常 GPU 样本保留状态并排除出均值 |
| slowframes.json | 默认取间隔 ≥ 1000/120 ms 的帧及前后各 5 帧，窗口首帧不判慢，重叠上下文去重。可用 `-SlowMs` 指定阈值 |

GPU 各区间互斥，外层阴影和水面阶段优先。models 为不透明实体，decals 为世界贴花，water 只含专用水面绘制和复制，部分粒子归透明阶段。时间戳区间可能包含提交空隙。draw 的 program、fixed、sampler、view 是 Pass 绑定决策，constant 为寄存器、裁剪平面和状态常量上传与复用，sync 为帧同步调用墙钟。查询允许 Flush 的次数不能直接当作硬件停顿次数。

资源创建、上传和实际释放按两次 Present 之间累计，最大新增项使用引擎名称或缓冲类型。载荷估算不含驱动对齐、交换链、系统暂存和部分临时表面。DXGI 本地段进程用量与预算沿用一秒采样，未知为 -1。来源 Mod 需结合挂载审计。

## 事件流与快速回归

默认入口 [check-analysis.ps1](../scripts/check-analysis.ps1) 构建并运行五组 GoogleTest、性能分析 Python 测试和资源及行为 Node 测试。将 `$Capture` 设为采集脚本打印的 Evidence 目录，回放时不启动游戏。

```powershell
./scripts/check-analysis.ps1 -RenderLab
python scripts/perf_review.py $Capture --replay
```

- [Tier0 事件流](../src/tier0/perf_events.cpp) 在启动器内启停。两个 1 MiB 缓冲区交换写入，单行含线程号和 QPC，上限 4096 字节。文件名含 PID，采集后归档为 events.log。解析检查版本、PID、尾记录和丢失计数。console.log 仍提供地图、焦点和脚本输入证据。原有详细骨骼和采样栈按需单独保存。
- [事件读取与关联](../scripts/perf_session.py) 将 CPU 与渲染通过排队标记连接，模拟、动画和 VM 按实际发出时间所在的 CPU 窗口汇总。线程等待与任务按区间交集累计，包含重叠，不能相加推算墙钟。可查 thread-spans.csv、sim.csv、client.csv 和 vm.csv。Fast mutex 及部分等待的采集阈值为 50 微秒。
- resources.csv 按资源 ID 关联，延迟刷出的上传仍归原 ID。source 是纹理名与此前已成功打开的 VTF 路径的匹配结果，空值表示未知。recreated.csv 仅提示同来源重复创建，map-transitions.csv 记录切图开始仍存活的资源。缓存跨图存活不能单独证明泄漏。故障时 fault.log 保存最近 512 次网格提交的候选信息，CPU 提交顺序不代表 GPU 实际故障位置。
- GPU 增加反射视图、静态物件、泛光和后处理合成等区间。API 统计比较相邻调用的绑定参数，角色分类使用 Shader 和材质名称。事件表与游戏端感染者实体统计分别解读。
- [覆盖检查](../scripts/perf_review.py) 生成 review.html 和 coverage.json。慢帧按阈值离线合并上下文，最大的几个计时项供定位，需对照验证因果。诊断运行与正式帧率对照严格分开。Tracy 客户端关闭自身调用栈以避免退出挂起，独立调用栈仍用 -perfstacks。
- 删除了专门启动商场并用脚本触发报警的负对照，改用 [离线行为证据测试](../tests/runtime/c1-campaign-evidence.test.cjs)。MSAA 专项只核对各档位、画面、重启和换图，取消每档额外 6 秒的重复性能测试。

## Tracy 与材质队列

只用于 Windows x64 隔离诊断。将 Tracy 0.12.2 源码（提交 c556831ddc6fe26d2fce01c14c97205a9dad46d5）解压到 `build/tools/tracy-0.12.2`，官方 Windows 工具解压到 `build/tools/tracy`。源码 ZIP 的 SHA-256 为 `226120487c293ef6911111fb2a78d60cb0dd6c3abddff5c14da053864c6b96c8`，工具包为 `2c08cc57752007824c1b83e274d2a075d6f1ab4e1184c6ffb265c695aae1618f`。默认关闭，诊断版共享一个仅监听本机的 client_tracy.dll，启动器在加载器锁外管理采集线程。保留 Source 的 GPU 计时和 PresentMon。Tracy 区间记录 CPU 墙钟，不采系统调度栈。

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
xmake f -y --game=y --tests=y --client_trace=n --simulation_trace=n
xmake build -j 10 launcher_install
```

恢复后移走隔离目录中本次生成的 `client_tracy.dll`。区间按完整主机帧归一化，父子和并发区间不可相加。`PERF_REPLAY` 与 `PERF_MAT_JOB` 按 `dispatch_qpc` 对齐，独占墙钟含线程停顿和探针开销。

同时启用 `--simulation_trace=y` 可采集服务端。结束后同时关闭 `client_trace` 和 `simulation_trace`，重建隔离副本。
