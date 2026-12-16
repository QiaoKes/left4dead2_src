# DX11 性能记录与测量工具

**2026-12-16 本轮优化已收尾，保留现有改动。** 本页记录历史证据与复现方法。未达标或未验证项不自动转为开发任务。当前工作见[下一步](progress.md#下一步)，综合性能验收见[技术路线](roadmap.md)。

## 参考机与目标

参考机为 i5-12400、RX 9070 GRE、32 GB、2560×1440 144 Hz。目标环境为 Release x64、原生分辨率、无 Mod、最高画质，抗锯齿另验。普通游戏保留 `fps_max 300` 和默认输入、模拟时序。以下测量仅在隔离基准临时解限。

## 百只尸潮阶段验收

本地固定机位目标为平均 300 FPS、1% Low 120 FPS，尚未通过。以下均为本机同时运行客户端和服务端的 **ClientProbe 诊断**。证据目录为 `build/perf/20261216-编号-horde`。每格按平均 FPS / 1% Low 列出。

| 编号 | 场景 | 触发前 8 秒 | 尸潮 12 秒 |
|---|---|---:|---:|
| 112510-244 | 固定机位，早期样本 | 510.60 / 179.35 | 154.66 / 47.93 |
| 124950-941 | 三模块集成前 | 528.54 / 196.24 | 167.21 / 54.14 |
| 125229-560 | 三模块集成后 | 547.94 / 202.57 | 179.70 / 57.80 |
| 133820-169 | 固定机位，153～174 只存活 | 523.65 / 183.38 | 185.66 / 63.96 |
| 141514-786 | 移动战斗，133～171 只存活 | 482.21 / 170.92 | 151.10 / 41.64 |

固定机位 112510 与 133820 相比，尸潮平均与低帧分别上升约 20% 和 33%。不同轮次的感染者数量和轨迹有差异，不能据此认定稳定收益。133820 和 141514 的 0.1% Low 为 37.00 和 37.20 FPS，分别仅取 2233 个间隔中的 3 个、1830 个间隔中的 2 个。

### 客户端性能回退检查

125229 到 133820 的触发前 1% Low 从 202.57 降到 183.38，原因未确认。评估单项改动需要同输入、同负载、关闭详细诊断的客户端对照，分别检查轻负载、移动与战斗。未验证所有场景均无回退，也未测输入到显示的延迟。

### 独立服多特验收

未实测。约定场景为指定自建非 VAC 独立服、8 名幸存者持续移动战斗、150 只普通感染者、每秒补充至 16 特，同时出现 Tank、燃烧、爆炸、血液和动态阴影。目标为平均 300 FPS、1% Low 120 FPS、0.1% Low 90 FPS。

141514 只有 4 名幸存者。[本地脚本](../tests/runtime/perf_specials.nut)每秒尝试补至 8 特，实际观测到 2 特和 1 Tank。最慢 1% 主机帧平均间隔 24.29 ms，其中服务端 15.77 ms、渲染 5.52 ms。主机帧与 Present 间隔分开统计，不能直接扣除服务端用时推算联机帧率。

### 三模块集成验收

保留[空间查询](../src/engine/spatialquery.h)固定块索引、[骨骼帧解码](../src/bonesetup/bone_frame_decode.h)编译期步长表与 SSE2、[静态索引校验缓存](../src/materialsystem/shaderapidx11/native_mesh.cpp)。动态或变更后的索引仍重新校验。

123504-719 与 125411-729 的主线程空间枚举栈命中从 871/7856 降至 475/8069，材质回放索引校验从 402/4188 降至 59/3843，主线程 SetupBones 从 1780/7856 变为 1949/8069。栈命中占比受其他工作影响，无法直接换算成节省的毫秒数。整体动画收益未确认。

## 可复现的采样流程

在仓库根目录用 PowerShell 7 和已[装配](build.md)的隔离 Release 客户端运行。将 PresentMon CLI 放入 `build/tools/PresentMon.exe` 或设置 `PRESENTMON_EXE`。采集脚本输出 `build/perf/` 下的 Evidence 目录，以下 `$p`、`$baseline`、`$candidate` 分别代表本次、基线、候选目录。已有证据可直接离线分析。

### 前台基准与后台诊断

```powershell
# 正式本地固定机位。采样从触发尸潮开始。
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -Crowd -Uncapped
# 两次有效采样对照
./scripts/measure-perf.ps1 -Baseline $baseline -Candidate $candidate
```

- [采集脚本](../scripts/measure-perf.ps1)在街道屋顶[请求生成 144 只普通感染者](../tests/runtime/perf_crowd.nut)，随后触发恐慌事件。每两秒检查存活数和前方区域数量。`HundredAlive` 仅表示每次采样至少存活 100 只，不能代表实际可见数。
- `summary.json` 中的 `Meets300And120` 检查有效性、解限、分辨率与两项帧率。另行核对构建、画质、材质队列实际模式、资源、输入时序和负载。`-Scene roof`、`room` 及不带 `-Crowd` 的酒店尸潮分别报告。`-localbaseline` 跳过常规插件扫描，不能证明 Workshop 性能。
- 仅前台、无失焦、无额外诊断的同条件采样用于验收。`-PrepareOnly` 只准备路线。`build/perf/stop-capture.flag` 存在时停止启动。后台诊断需用 `--perf_background=y` 重新装配并加 `-AllowBackgroundDiagnostic`，窗口保持可见，结果 `Valid=false`。结束后将选项改回 `n` 并重新装配。

### 统一统计口径

按进程、主交换链和阶段筛选 PresentMon 完整帧间隔 `msBetweenPresents`。平均 FPS 为 1000 除以平均间隔毫秒数。1% Low 和 0.1% Low 分别取最慢 1% 和 0.1% 的间隔求平均再换算，样本数向上取整。P99 单列。缺帧、失焦和负载差异需记录，不能删除长帧。离线预警工具只接受已核对条件的同类采样。

```powershell
python -B scripts/analyze-presentmon.py "$candidate/main-chain.csv" --baseline "$baseline/main-chain.csv" --thresholds tests/performance/thresholds.json --json build/perf/comparison.json
```

## 百只尸潮诊断

```powershell
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped
# 移动战斗与本地多特模拟
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped -CrowdRoute combat -LocalSpecials
python -B scripts/client-probe.py $p
python -B scripts/queue-audit.py $p
```

`-ClientProbe` 额外记录触发前 8 秒，触发后允许 8～20 秒，标记 `Valid=false`。[分析器](../scripts/client-probe.py)按 `PERF_PHASE` 和 QPC 分段，输出 `client-analysis.html` 与 JSON。追加 `--baseline $baseline` 可比较同路线、同命令的诊断样本。

- `hostSlow1` 按连续主机帧结束时间筛选。`serialHostEstimate` 仅模拟服务端与渲染完全重叠，不含调度和输入延迟成本。
- `PERF_DX11_DETAIL` 和 `PERF_MAT_QUEUE` 的 120 帧汇总已包含单独列出的慢帧。队列、Present 与 GPU 时间可能重叠。`msUntilRenderComplete` 从 Present 开始计时。
- `-VProf` 可单独采集。`-ExtraArgs '-dx11gputime -dx11stats'` 记录整帧 GPU 和提交数据，不能推断未标记的独立阴影耗时。离屏检查见 [Render Lab](render-lab.md)。

## 骨骼请求与移动尸潮

普通版默认关闭骨骼计时。专项构建用 `xmake f -y --game=y --tests=y --bone_probe=y` 和 `xmake build -j 12 launcher_install`，结束后设回 `--bone_probe=n` 并重新装配。`-CrowdRoute` 可选 `fixed`、`moving` 或 `combat`。

```powershell
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped -ExtraArgs '-perfbones' -CrowdRoute moving
# $p 为输出的 Evidence 目录
python -B scripts/client-probe.py $p
python -B scripts/bone-probe.py $p
```

固定、移动、战斗样本分别为 131746-131、131608-875、131413-170。SetupBones 平均每帧 1.44、1.88、1.59 ms，其中混合 1.29、1.66、1.39 ms。同一帧、实体和模型的重复重算占 0.06%～0.26%。移动和战斗仅有 5/12 段明显位移，不能代表全程移动。

### 旧模型姿态对照

```powershell
python -B scripts/mod-pose.py build/windows/x64/release/game/left4dead2/pak01_dir.vpk build/perf/stock.pose --match 'models/infected/*.mdl' --match 'models/survivors/*.mdl'
xmake build -j 8 foundation_tests
$env:L4D2_POSE_CASES=(Resolve-Path build/perf/stock.pose).Path
xmake run foundation_tests --gtest_filter=ModPose.*
```

197 个原版模型和两个本地旧 Mod 中的 13 个角色模型通过离线矩阵对照。测试覆盖合成姿态、层次和附件掩码，未验证真实挂载、实际动画、IK 或伤口效果。

## 函数级采样

### 复现

```powershell
xmake f -y --game=y --tests=y --perf_symbols=y
xmake build -j 14 launcher_install
$bin = 'build/windows/x64/release'
./scripts/check-perf-symbols.ps1 -Directory $bin -Modules engine,client,server,materialsystem,shaderapidx11,studiorender,stdshader_dx9,tier0,vphysics
./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped -ExtraArgs '-perfstacks'
# $p 取本次 Evidence 目录
python -B scripts/client-probe.py $p
python -B scripts/stacks.py $p $bin
```

[栈分析器](../scripts/stacks.py)核对 DLL 哈希，以匹配的 PDB 和 DbgHelp 生成 `stacks.html` 火焰图与 `functions.csv`。采样可能漏掉短任务和新线程，未采集内核调度。恢复普通构建时将 `--perf_symbols` 设为 `n` 并重新装配。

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

恢复后移走隔离目录中本次生成的 `client_tracy.dll`。区间按完整主机帧归一化，父子和并发区间不可相加。`PERF_REPLAY` 与 `PERF_MAT_JOB` 按 `dispatch_qpc` 对齐，独占墙钟含线程停顿和探针开销。

### 本地模拟审计

同时启用 `--client_trace=y --simulation_trace=y` 可采集服务端，结束后两者设回 `n` 并重新装配。`tracy-zones.py` 按同一线程内完整 `Sim.Tick` 汇总，慢 Tick 与慢帧分开报告。接触顺序和最终位置的离线对照使用 `xmake run foundation_tests --gtest_filter=CrowdContacts.*`，不覆盖完整 AI 和调度。
