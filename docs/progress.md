# 开发进度

## 当前状态

**2026-12-16 · [本地模拟审计](performance.md#本地模拟审计)。** 普通 Release x64 已完成前台解限诊断，尸潮前 510.60/179.35 FPS，154～174 只存活时 154.66/47.93，离 600/300 仍有差距。慢 Tick 重点在感染者更新、移动和接触事件。保留玩法、模拟频率和协议。时间线与前期 DX11 结果见开发记录。

**2026-12-16 · 原生 DX11 2.4 和 2.5 继续验收。** [离线执行器](shader-scan.md#离线执行高频材质选择代码)已分类 20,074 条记录，1,776 个建模键和 3,137 对接口全部通过。灯塔破损墙体缺失的绘制已恢复。原版参数未更改，23 条来源问题仍由严格检查报告。[连续帧回放](render-lab.md#连续帧输入回放)已验证真实菜单和指定感染者提交，移动投影阴影使用合成输入。已恢复普通 Release x64，街道及灯塔高画质快速验收通过。此前 57 图结果属于旧包。暂缓抗锯齿、Workshop 和 PBR。

## 下一步

1. 分离感染者邻居遍历、接触事件和行为响应耗时，核对同一输入的接触顺序和模拟结果。固定高密度负载比较慢 Tick、低帧和渲染完成延迟，保留叶裁剪并行与系统调度待验项。
2. 对其余来源问题按实际引用复核，保留原始越界诊断，新增兼容键需以原版请求和 VCS 为依据。
3. 扩展真实水面反射、折射、粒子与手电阴影的前序附件和跨帧回放。修复差异后只复测影响路径，冻结前再做同版全战役验收。

## 开发记录

### 2026-12-16 · 本地模拟与尸潮慢帧

- `xmake f -y --game=y --tests=y --client_trace=y --simulation_trace=y`，`xmake build -j 12 launcher_install`，按性能专题运行百只尸潮，采集 build/sim01.tracy、build/sim02.tracy。使用 tracy-csvexport 导出区间后执行 `python -B scripts/tracy-zones.py 采集目录`。下列目录均位于 build/perf/20261216-时间-horde。
- 111018-111 首轮 360 个模拟 Tick，平均 8.10 ms，其中感染者更新 6.22，移动 3.10。前置原有碰撞排除条件、提前排除超过接触距离的邻居后，111626-446 的 361 个 Tick 平均 7.87 ms，感染者更新 5.82，移动 2.76。最慢 4 个 Tick 平均 15.61 ms，邻居避让含接触事件 6.21。两次尸潮为 133.81/39.47 和 137.17/45.91 FPS。两轮负载和探针不同，不能精确归因。
- 追加普通感染者追击时的同类接触快速检查。关闭两个 trace 选项重建普通 Release。112300-572 的预热标记被渲染日志拆开，采样作废。改为单词标记后运行 `./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped`，112510-244 零失焦、零丢事件。client-probe.py 和 queue-audit.py 分段，前 4 秒 699 项完整任务平均等待 0.11 ms，回放 4.43 ms。采集仍含诊断，不作正式跑分。
- `xmake test -v` 8 组通过，`python -B -m unittest discover -s tests/performance -p 'test_*.py'` 21 项通过。未验证逐 Tick 行为等价、全战役及联机。

### 2026-12-16 · 客户端回放分项与批次优化

- `xmake f -y --game=y --tests=y --client_trace=y`、`xmake build -j 12 launcher_install`。按[Tracy 与材质队列](performance.md#tracy-与材质队列)运行，目录为 build/perf/20261216-时间-horde。102032-912 的高密度前 4 秒有 292 项完整任务，逐项时间相加均通过。回放 12.71 ms，目标与清屏等 4.17，DX11 批次 4.12，其余内部命令 2.67，Present 0.59，模型独占 0.45，复制 0.31，外部 0.23，队列 0.10，动态 0.07。检测到姿态矩阵并行，未观察到叶裁剪并行。新增计时本身有开销，整段 70.25/30.52，前 4 秒低帧 26.25，渲染完成均值 10.29 ms，未通过延迟验收。
- 随后按槽缓存共享深度扩展面，支持时用 ClearView 局部清屏。102628-416 和 102829-966 在预热结束时失焦，未启动 PresentMon。使用 `--perf_background=y` 单独重编 engine，运行 `./scripts/measure-perf.ps1 -Scene horde -Warmup 8 -Seconds 12 -ClientProbe -Crowd -Uncapped -AllowBackgroundDiagnostic`。103024-742 退出码 0，事件无丢失，存活 147～174，全段 151.42/43.32。87 次焦点采样全部在后台，不用于前台对照。
- 后台对照 103625-011 仅在隔离目录换回 094520-002 留存的 shaderapidx11.dll，已核对哈希。旧模块和新模块的尸潮全段分别为 72.67/30.21 与 151.42/43.32 FPS，GPU 活跃均值分别为 3.84 和 1.56 ms。相机对齐、主视图不透明提交峰值均为 144，零事件丢失。实体分布有差异，后台引擎同配置重编后哈希不同，两次均为合成呈现，不能单独归因或外推前台帧率。
- 已恢复新模块，`xmake f -y --game=y --tests=y --client_trace=n --perf_background=n` 后重新装配普通版。`xmake build -j 12 render_tests`、`xmake run render_tests` 通过 146 项，3 项禁用。性能工具单测 20 项通过。`./scripts/check-renderlab.ps1 -Run opfinalwarp -Python (Get-Command python).Source` 生成清单，`python -B scripts/infected_replay.py --out build/opfinalinf` 完成，parity_validator 沿用 unlit、unlit_quad、state 三项对照，build/test-results/opfinalstate 无差异。未跑全战役或联机。

### 2026-12-16 · Tracy 与逐任务交集

- `xmake f -y --client_trace=y`，用 `xmake build -j 10` 分别构建 client_tracy、launcher、engine、client、materialsystem、shaderapidx11 和后续的 studiorender。仅在隔离目录装配。按[采集步骤](performance.md#tracy-与材质队列)运行，样本均为 build/perf/20261216-时间-horde。100055-348 退出超时弃用，改用启动器手动管理 Tracy 生命周期。100434-567 和 100844-787 正常退出，均无失焦及丢事件，分别保存 build/crowd2.tracy 和 build/crowd3.tracy。
- 首个有效样本高密度段 293 项完整任务，回放 13.01 ms，等待 5.35 ms，重叠非 Present 回放 4.96 ms。GPU 活跃均值 4.13 ms。第二次细分 284 项，关联 284/285 次 Present。285 个绘制区间平均 279 批、1061 次逐实例处理，批内 5.32 ms，准备 1.38、绑定 1.64、提交 0.65 ms。客户端骨骼 1.36 ms。尸潮全段两次 70.62/27.56、69.89/29.06 FPS，含探针，负载有变化，不用作优化对照。
- `python -B scripts/scheduler-probe.py build/perf/ctwake.csv --seconds 23` 未检出稳定周期。WPR 系统级采样仍受权限限制。未证实抢占、驱动阻塞或周期尖峰的根因。
- `xmake f -y --game=y --tests=y --client_trace=n` 后 `xmake build -j 12 launcher_install`，已移除隔离目录采集 DLL。`xmake build -j 12 render_tests`、`xmake run render_tests` 通过 142 项，3 项禁用。`python -B -m unittest discover -s tests/performance -p 'test_*.py'` 通过 19 项。未跑全战役或联机。

### 2026-12-16 · 百只街道尸潮与客户端提交

- 顶点、索引独立追加，常量分级轮换页池，保留不支持分段设备的绑定路径。DX11 允许时将所有权接收和回放合入同一任务，仍等待未完成的上帧。客户端复用动画速率、骨骼标志和每视角位置，延迟查询叠加动画模型。未删减骨骼、阴影或可见距离。隔离目录仅替换 client、materialsystem、shaderapidx11，server.dll 两处 SHA-256 与上一记录一致。
- `xmake build -j 10` 分别构建 client、materialsystem、render_tests、shaderapidx11。初版 render_tests.exe 142 项通过，3 项禁用。轮换后 `--gtest_filter=NativeMesh.*` 11 项，撤销限帧实验后 `--gtest_filter=NativeMesh.*:*Device*` 12 项通过。`./scripts/check-renderlab.ps1 -Run crowdwarp02 -Python (Get-Command python).Source` 和前次 crowdwarp01 通过。`python -B -m unittest discover -s tests/performance -p 'test_*.py'` 14 项通过。
- 只跑[同一街道场景](performance.md#百只尸潮诊断)，2560×1440，游戏内测试前 8 秒、事件后 12 秒。目录均为 build/perf/20261216-时间-horde。平均 FPS / 1% Low 依次为基线 093836-502 的 77.49 / 31.78，单页 094203-223 的 80.04 / 33.82，保留的页池 094520-002 的 79.67 / 37.95。强制 DXGI 排队一帧 094722-870 得 77.93 / 34.57，渲染完成均值 8.03 ms，撤回。隔离目录恢复实测页池 DLL，与重编版 .text 一致。
- `python -B scripts/client-probe.py build/perf/20261216-094520-002-horde --baseline build/perf/20261216-093836-502-horde`。页池版 2,853,919 次提交，失败和拒绝均为零，无失焦或丢事件。主视图采样 144/144/143/68/15/19/16/14。前 4 秒 87.45 / 36.25 → 86.35 / 41.31。整段 P99 27.27 → 25.07 ms，Map 均值 0.432 → 0.088 ms，慢区间 Map 超 4 ms 从 11 次到 0 次。主机渲染 7.26 → 7.37 ms，本机服务段 3.65 → 3.26 ms，Present 到渲染完成 5.94 → 6.94 ms。840 个队列样本中 63.3% 等待，平均每帧等待 2.92 ms、交接 0.015 ms。不能分离单项收益或推算联机表现。
- 无游戏和 PresentMon 时 `python -B scripts/scheduler-probe.py build/perf/scheduler-idle01.csv --seconds 23` 共 7,991 次，改用 `--analyze` 得 6 个间隔中 4 个接近 3.0483 秒。仍缺系统调用栈和同步追踪。未验证输入到显示延迟、逐像素一致性、真实联机和正式性能目标。

### 2026-12-16 · 客户端固定机位分段诊断

- 复用 `20261216-090020-715-roof` 和 `20261216-090207-833-horde`。旧尸潮连续 6 帧占最慢 1% 总时间 53.38%，主机渲染段 316.26 ms、服务段 17.90 ms。没有修改游戏逻辑，已撤销服务端临时计时，未带服务端改动运行。测试使用原版 server.dll，后续装配触发同源码重编，已把构建和隔离目录里的 server.dll 恢复为采样原件，SHA-256 均为 `D10D5AF9B3AC97776ECECC970618013ACEBC1D00EBEDAB6843028ABDA23F3E63`。
- `xmake build -j 12`，只启动一次 `./scripts/measure-perf.ps1 -Scene horde -Warmup 25 -Seconds 15 -ClientProbe -Uncapped`。以 `python -B scripts/client-probe.py build/perf/20261216-092529-595-horde` 生成 HTML 和 JSON。2560×1440，无垂直同步，无丢失事件、焦点丢失和绘制失败。额外计时下 Valid=false。8 秒触发前 30/30 只，平均 289.51 FPS、1% Low 134.87、P99 5.49 ms。15 秒触发后 30/32/31 只，249.52、72.74、8.80 ms。不能把两者直接相减当 AI 开销。
- 触发后 12.044 秒最长 Present 间隔 48.782 ms，GPU 活跃 1.986 ms。重叠 DX11 区间 32241 共 52.021 ms，833 次 Map 累计 41.619 ms、Present 3.538 ms。主机 32000 帧渲染 45.80 ms、服务段 1.91 ms，FRAME_RENDER_END 到材质 EndFrame 为 41.55 ms，线程仅约 84 万周期。各段重叠。六个 Map 总耗时超过 4 ms 的 DX11 慢区间共 4,930 次 Map，118.98/189.52 ms。约 3.05 秒周期的另一类尖峰跨多个阶段出现，需调度证据，不能归因于特定进程或服务端 AI。
- 采集后增加 vb、ib、cb 细分并限制诊断启动条件。`xmake build -j 12 engine`、`xmake build -j 12 render_tests`、`xmake build --shallow game_runtime` 通过，直接运行 render_tests.exe 通过 141 项，另有 3 项禁用。`python -B -m unittest discover -s tests/performance -p 'test_*.py'` 通过 9 项。未再启动游戏，细分字段待下次针对性采集验证，未做驱动调用栈、真实联机或正式性能验收。

### 2026-12-16 · 常量更新与索引校验

- VS/PS 寄存器按字节识别重复写入，管线状态复用最近匹配的表项，SSE2 每组验证 8 个 16 位索引，尾部和 32 位索引保留标量检查。
- `xmake build -j 12` 和 `xmake run render_tests` 通过，141 项运行，3 项禁用。`./scripts/check-renderlab.ps1 -Run op2warp -Python (Get-Command python).Source` 生成 WARP 清单。沿用下条记录的 parity_validator 命令，输出改到 build/test-results/op2state，无差异。`python -B scripts/infected_replay.py --out build/op2inf` 完成。
- `./scripts/measure-perf.ps1 -Scene roof -Warmup 25 -Seconds 12 -Uncapped` 有效，build/perf/20261216-090020-715-roof 的 P99 为 4.466 ms。对比上轮平均提高 12.7%，1% Low 下降 3.1%。大于 7 ms 的帧集中在约 3 秒间隔，原因待查。
- 换为 `-Scene horde` 并加 `-ExtraArgs '-perfcpu'`，build/perf/20261216-090207-833-horde 有效，三次采样均有 30 只感染者。30936～30940 连续五帧 CPU 渲染段 38.8～85.7 ms，最长 Present 间隔 92.98 ms 对应 GPU 活跃 1.76 ms。同期进程私有内存增长，未证明与卡顿存在因果关系。未做跨图长测。

### 2026-12-16 · DX11 静态网格和绘制提交

- 独立审查后按版本、地址、长度、绑定类型缓存静态切片。旧版本可能保留至淘汰或重置，缓存预算 256 MiB、最多 8192 项。动态流独立上传。合并纹理绑定，复用未变常量、SM5 命中和批次范围验证。
- `xmake build -j 12`、`xmake test -v` 通过 9 组（含渲染 140 项）。`python -B -m unittest discover -s tests/performance -p 'test_*.py'` 通过 6 项。`./scripts/check-renderlab.ps1 -Run roofoptwarp -Python (Get-Command python).Source` 生成 WARP 清单。`python -B scripts/parity_validator.py --out build/test-results/roofoptstate --replay tests/renderlab/fixtures/unlit.json tests/renderlab/fixtures/unlit_quad.json tests/renderlab/fixtures/state.json --program vertexlit_and_unlit_generic` 无错误和差异。
- `./scripts/measure-perf.ps1 -Scene roof -Warmup 25 -Seconds 12 -Uncapped` 前台有效，见 build/perf/20261216-022420-484-roof，P99 4.7942 ms。加 `-ExtraArgs '-perfcpu -dx11stats -dx11gputime '` 的 022139 样本平均 360.756、低帧 155.469，CPU 渲染 1.802 ms。021146 早期样本 106.742/59.856 含临时绘制探针，不能精确归因提速幅度。未复测尸潮和全战役。

### 2026-12-16 · 灯塔破损砖墙

- 采集构建运行 `./scripts/capture-render-pair.ps1 -Run brick01 -Scene lighthouse_brick -Shot brick -High -Material urban_a_brickwall_03a -Frames 1`。主动启用默认隐藏的 brick_broken2，原版模式 7 在 Release 索引进位。DX9 基础绘制请求 PS30[1797880,15]，原版 VCS 指向 1726200，DX11 缺键跳过墙体和碎块。新增 40 个别名，复用已有字节码，不改原版资源。
- 相同参数改为 `-Run brick02 -Dx11Only`，DX11 不再报缺键。按程序、几何数量和基础纹理核实 3/3 次绘制均匹配，含手电 [1800400,20]。前两次提交顺序相反，按序比较仍报差异，采样器、常量和裁剪状态也有差异，未证明逐像素相同。
- 关闭 render_capture 后 `xmake build -j 12`、`xmake run render_tests --gtest_filter=NativeSM5.Lighthouse*`、`./scripts/check-renderlab.ps1 -Run brickwarp` 和 shader_audit.py 复查原失败日志通过。未重复全战役。

### 2026-12-16 · 扩展材质执行器和真实连续帧回放

- `python -B scripts/shader_audit.py` 对照隔离 hl2 VCS。独立包共 15,227 个键、5,561 份 DXBC。补齐折射、粒子、光柱、调试和后处理等路径，修复水花阶段接口和无阴影光柱的资源读取。
- `python -B scripts/material_exec.py --vcs build/seq-vcs.json --output build/seq-mat.json` 和 `python -B scripts/check-shader-pairs.py --modeled build/seq-mat.json --out build/seq-pairs.json` 无登记或接口缺口。历史 170 键均已登记，相关 162 键全部复现。加 `--strict` 返回 1，见 build/seq-strict.json。15 条原版线框回退、3 条索引越界、2 条纹理缺失、3 条编辑器接口不匹配。地图清单直接引用其中的灯塔砖墙，其模式 7 超出 bump 的 0 到 6 范围。未更改原版资源。
- 按[连续帧回放](render-lab.md#连续帧输入回放)采集 pair-seq03 和 pair-iseq03。菜单 60 帧变化 19 次，硬件双端零容差失败，峰值 4/255。关闭混合或 sRGB 写入后选中帧差异消失。独立字体参考 build/font-final.json 逐帧通过，DX11 峰值 1/255，DX9 峰值 4/255。感染者 bpf_tanktop_jeans04 在 60 帧内变化 29 次，零容差有两个像素采样相差 1/255，按感染者已有通道容差 1 通过，见 build/test-results/iseqfinal/report.json。`python -B scripts/infected_replay.py --out build/seq-inf` 的 6 项合成样本及 60 帧移动投影对照通过。
- 关闭 render_capture，`xmake build -j 12`、`xmake test -v` 9 组、`./scripts/check-renderlab.ps1 -Run seqrelease`、`python -B -m unittest discover -s tests/renderlab` 71 项通过。`./scripts/check-campaign-visual.ps1 -Run seqhq -High -Quick -Maps c1m2_streets,c14m2_lighthouse` 通过，未重复全战役。

### 2026-12-16 · 材质选择执行、双端对照和全战役快速验收

- `python -B scripts/shader_audit.py` 使用隔离 hl2 VCS、nativehq02 的 14 份控制台日志和 map_5f93d75577cb-shaderapidx11 双日志。170 个历史键均已登记，无已知越界或 SKIP 冲突。最终独立包 15,159 键、5,507 份 DXBC、1,705,793 字节。
- `python -B scripts/material_exec.py --audit build/glass16-audit.json --vcs build/glass16-vcs.json --output build/glass16-exec.json` 覆盖 19,423 条记录，1,350 个建模键全部登记，复现相关历史键 126/126。68 个样本来自同一份越界材质，另有一张 VTF 未知，严格模式条件未满足。补齐三向投影、反射遮罩、自发光、细节和碎玻璃。用 `python -B scripts/check-shader-pairs.py --modeled build/glass16-exec.json --out build/glass16c-pairs.json` 追加上述历史日志，修正碎玻璃寄存器顺序后 2,719 对接口全部匹配。
- `xmake build -j 12`、`./scripts/check-renderlab.ps1 -Run final16warp`、`xmake test -v` 通过 9 组。最终包另跑 render_tests.exe 138 项、`python -B -m unittest discover -s tests/renderlab` 56 项通过。Node 布局与战役脚本 19 项通过。NativeShadowPixel 覆盖移动遮挡、深度偏移和三种阴影过滤。
- 按[回放说明](render-lab.md#输入级回放与校验)运行 parity_validator.py、input_replay.py、infected_replay.py。Unlit 和状态样本共 21 步，菜单合成探针 29 步，颜色零差异。感染者 6 组合成样本最大通道误差 1/255，基础、细节和裁剪逐像素一致。未直接读回 DX9 深度。
- `./scripts/run-campaign-review.ps1 -Run final16hq -Full -High` 通过 57/57，见 build/test-results/campaign-final16hq/report.html。逐键解包比对原有 15,155 键的标志和 DXBC 摘要全部不变。新增碎玻璃 4 键通过绑定与签名检查，`xmake build -j 10` 后 `./scripts/check-campaign-visual.ps1 -Run glass16 -High -Quick -Maps c1m1_hotel` 通过。未确认该图触发碎玻璃，未用最终包重复全量验收。

### 2026-12-16 · 原版资源扫描、独立包与离屏输入对照

- `python -B scripts/shader_scan.py`、`python -B scripts/combo_analyzer.py --audit build/campaign-audit.json` 扫描 57 张地图、61 个外部更新块、5,550 个 MDL、8,158 个基础和 11,920 个地图内 VMT。1 个材质语法异常、58 处未解析引用、16 个未关联材质族，54 个程序缺选择宏。历史 170 个键均已注册，1,092,682 个布局相符的 VCS 键保守筛选后仍有 1,070,202 个，不能视为必需数量。
- `python -B scripts/shader_migrate.py --batch build/registered-vcs.json --family bufferclearobeystencil --keys build/vcs-keys.json --out build/tool-migrate --jobs 3` 首轮编译 3 项，二次全部命中缓存。自动翻译仍限受支持的语法，未核验候选不进入生产表。
- `xmake build -j 12`、`xmake test -v` 通过 9 个目标 214 项 GoogleTest。Render Lab Python 48 项和 Node 运行时布局、战役检查 19 项通过。`./scripts/package-runtime.ps1 -Run sm5tools01` ZIP 回读 32 项，未执行安装覆盖。13,881 键共用 4,724 份 DXBC，180 块共 1,529,513 字节。DLL 为 538,112 字节。
- `./scripts/check-renderlab.ps1 -Run warp-sm5-01` 和 `python -B scripts/parity_validator.py --out build/test-results/sm5-parity01 --replay tests/renderlab/fixtures/unlit.json tests/renderlab/fixtures/unlit_quad.json --program vertexlit_and_unlit_generic` 通过。DX9 HAL 与 DX11 WARP 颜色逐像素一致，DX11 深度与模板符合期望。单像素变更和既有 menu04 的两端状态与截图差异均触发返回 2。
- `./scripts/check-campaign-visual.ps1 -Run sm5single01 -High -Quick -Maps c6m2_bedlam` 使用隔离新包，2,867 帧，150,914 次提交，失败和拒绝均为零，进图、移动转向和退出通过。未重复全战役或联机。

### 2026-12-15 · 高画质组合、投影阴影与复用失败日志

- `./scripts/run-campaign-review.ps1 -Run nativehq02 -Full -High` 使用修复前同一构建完成 14 个战役 57 张图的采样，均报告深度阴影开启。c1、c2 的 9 张图通过，另 12 个战役因提交失败被拒，计 160,239 次失败、零批次拒绝。记录按战役验收，不能认定每张图都发生过错误。保留原始证据。根据失败记录补齐反射与细节叠加、水面折射的雾 Alpha、双层地表、窗户、树木和灯塔模型等组合。修正 SSBump 反射法线和混合遮罩坐标。按 DXBC 实际读取解绑多余纹理，修正跨快照清空时的失败计数。
- `python -B scripts/shader_audit.py` 读取隔离 hl2 VCS，附加上述 14 份 console.log 与 `map_5f93d75577cb-shaderapidx11` 的 game.log、console.log。341 个程序、13,881 个注册键、5,038 个编译符号，170 个日志键无缺失，无已知 SKIP 冲突或越界。335 个布局相符程序在 1,092,682 个包内键中覆盖 13,257 个，包内数量不等于实际可达数量。`python -B scripts/check-shader-pairs.py` 复核 125 对实际 VS/PS，接口不匹配为零。`python -B scripts/shader_migrate.py --keys build/vcs-keys.json` 生成 13 个候选、12 份不同 DXBC。infected 专项 46 组资源和声明匹配，实际提交的 10 组指令摘要均不同，严格审计尚未通过。
- `--render_capture=y` 下用 `./scripts/capture-render-pair.ps1 -Run menu04 -Shot main -Frames 1 -Gpu` 配对 29 次绘制，差异退出符合预期，28 处起始索引、9 处采样器差异。菜单 960×540 JPEG 有 3,520 个变化像素。早期 `light01` 的 DX9 触发变量不可用，保留 JPEG，未得到可用 DX9 文本。修复诊断变量和脚本变量冲突后，用 `-Run light02 -Scene installed_world -Shot installed_world_light -High -Frames 1 -Gpu -Dx11Only` 复用参考图。204,766 次提交零失败，街道 JPEG 平均绝对误差 3.28/255，队友轮廓、角色位置和 HUD 不同，地面 x=[220,700)、y=[220,450) 误差 0.68。未认定双端像素等价。
- `./scripts/build-render-replay.ps1`、`./scripts/replay-render-frames.ps1` 与 `python -B scripts/render-diff.py` 已验证菜单及街道录制，街道 203 次绘制关联 GPU 标记。早期 menu01 第 60、61 帧同一录制重复回放，颜色和深度附件变化像素均为零。
- 恢复 `--render_capture=n`，`xmake build -j 10`、`xmake test -v` 全部 9 个目标通过，其中渲染 135 项，含生产纹理存储、深度偏移、PCF、普通采样和 Fetch4 的 WARP 像素测试。`./scripts/check-renderlab.ps1 -Run hqfinalwarp`、Python unittest 的 renderlab 和 performance、Node 的 campaign-visual 和 check-runtime-layout 通过。`./scripts/check-campaign-visual.ps1 -High -Quick -Maps c6m2_bedlam,c4m5_milltown_escape,c14m2_lighthouse -Run hqfocus01` 三图移动及转向有效，6 张截图均可解码，详见 `build/perf/campaign-visual-hqfocus01`。未重复全量战役、打包或联机。

### 2026-12-15 · 隔离 ZIP 与固定庭院镜头

- 以 `0f77ecf` 的 Release 产物运行 `./scripts/package-runtime.ps1 -Run native1215a -PrepareGame`、`./scripts/check-install-entry.ps1 -Run native1215a` 和 `./scripts/check-installed-runtime.ps1 -Run native1215a -Persistence`。证据目录 `build/perf/install-native1215a`。31 个 ZIP 项通过校验，缺引擎或客户端均返回 126，完整入口返回 0。街道与升级后重启进酒店各核对 30 个模块，分别提交 383,903 和 169,905 次，均无绘制失败或批次拒绝，两个进程均返回 0。EMS 和配置保留通过。
- 复用安装版街道庭院的五张截图，单独执行 `./scripts/check-visual.ps1 -Scene installed_world -Dx9`，对照图位于 `build/perf/installed_world-vis_f5619d95fa`。两端 1280×720，三处位置相同，角度差小于 0.001 度。按解码 JPEG 的 RGB 通道平均绝对误差（0～255）计算，近景 0.25、庭院 0.39，地面、切换投影光、重载分别为 1.88、1.82、1.83。后三张超过 12 的像素有 95% 以上位于右上角（x≥940，y<290），两次采集的队友轮廓位置不同。五张图中部区域 x=[300,980)、y=[290,610) 误差 0.23～0.52，此观察值不能充当冻结容差。
- 仅验本地隔离环境，未覆盖全战役、全部画质、真实订阅与联机。保留独立的安装和重启测试以发现模块路径与跨进程数据问题，不在日常回归中重复跑全战役或性能长测。

### 2026-12-15 · 2.4 默认 DX11 双地图通过

- 实机 `build/test-results/map_365a21ac03e1-shaderapidx11` 两图脚本回执、移动与退出正常，网格拒绝归零。进入可操作阶段后发现 17 类失败。对照冻结版 `shaderapidx8.cpp` 和 `vertexlitgeneric_dx9_helper.cpp:1246`，修复命令 15 使普通投影光能继续执行后续命令。迁移实际命中的世界与角色投影光、眼睛、双序列与描边粒子、绳索、折射、反射遮罩、黑色雾、亮度比较和高亮合成。无阴影组合与启用深度阴影的组合分开处理，后者未验收。
- 生产 DLL 与渲染测试共用 `dx11_sm5`，本轮 81 个程序、9,498 个组合键、2,794 份离线字节码。把[实机组合检查](../tests/render/native_sm5_tests.cpp)前移到离线阶段。双图脚本合并菜单截图，换图等待新检查点，保留开场与出生时间。移动后转向屋顶，避免只拍到墙面。
- `xmake build -j 10`、`xmake build -j 8 launcher_install`、`node scripts/check-runtime-layout.cjs release`、`xmake test -v`（L4D2_CONTENT 指向隔离资源）全部通过，9 个程序 208 项，含 131 项渲染测试。`./scripts/check-renderlab.ps1` WARP 通过。`./scripts/check-dx11-map.ps1 -Trace` 的 `build/test-results/map_5f93d75577cb-shaderapidx11` 记录默认 DX11、RX 9070 GRE、960×540、GPU 等级 0、两次 COMPAT_PASS、移动及正常退出。人工检查菜单、屋顶和街道安全屋，5,412 帧、550,368 次提交、0 失败、0 批次拒绝，103 个实际程序组合均已收录。

### 2026-12-15 · 首次原生实机验收与静态颜色流

- 使用 `xmake f -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y`，构建 shaderapidx11、render_tests、launcher_install。修复 Windows 宏和头文件冲突，修正 2×1 sRGB 读回用例把一行当成四行的问题，增加 mip、面和压缩行数检查。重链两份中断的标准材质 DLL。运行 `node scripts/check-runtime-layout.cjs release` 核对 31 个文件，目录脚本单测 6 项通过。
- `./scripts/check-renderlab.ps1 -WithTests` 和 `-Hardware` 通过。WARP 和硬件记录分别为 `build/test-results/20261215-221012-558` 和 `20261215-221034-773`。126 个渲染用例及两组各 6 个 Python 用例通过。
- 在隔离目录用 `-localbaseline -insecure -testscript` 和 `-dx11tracepasses` 采集 `v1215221223383-dx11-map`。RX 9070 GRE，FL 11_1，首次 Present 成功，退出码 0。酒店脚本通过，街道脚本报告玩家模型尚未就绪。发现 14 类失败和额外网格拒绝。对照冻结版 `engine/l_studio.cpp:4130–4157` 的整块写入，静态 VB 保留分配长度，动态 VB 仍按写入游标裁剪。新增颜色流及动态回收用例，待下一轮验证。

### 2026-12-15 · 2.3 正式工厂与离线 SM5 接入

- [两个 ABI 外观](../src/materialsystem/shaderapidx11/native_api.cpp)和[调试纹理](../src/materialsystem/shaderapidx11/native_debug.cpp)接入正式工厂。对照 `491f7e1` 的 `shaderapidx8.cpp:4517–4772,5301–5346,8049–8165,13054–13105` 和 `shaderdevicedx8.cpp:3577`，补齐快照到采样与固定状态、遮挡查询、输出与独占切换。交叉核对后修正 D16 与 D24 偏移、HDR 线性视图与共享深度目标。
- 按 [原始组合键](dx11-shaders.md#首条-dx11-垂直闭环)生成 SM5，保留 C++ 材质决策，运行时只查询字节码。首批含 Unlit、Lightmapped、VertexLit、部分角色与感染者、菜单、天空、投影阴影、单序列粒子、部分 HDR 和后处理。多序列粒子、手电、环境反射和交叉组合尚未齐备。两名子代理分别核对矩阵、灯光、实例与输入签名。新增双端工厂、变体反射、WARP 切换纹理和 Alpha 测试源码。
- `git diff --cached --check` 和文档链接、锚点检查。开发阶段未插入编译或运行。下一项统一验收，以实际构建、离屏像素、地图日志和截图取证。

### 2026-12-15 · 2.2 原生网格与实例命令

- 对照 `491f7e1` 的 `meshdx8.cpp:1567–1736,2709–3130,3501–3787,5470,6444`，新增[静态网格](../src/materialsystem/shaderapidx11/native_static_mesh.cpp)与[独立缓冲](../src/materialsystem/shaderapidx11/native_stream.cpp)。动态网格保留覆盖缓冲、写入计数、颜色与 Flex，批次按材质的一次 DrawMesh 回调推进每个 Pass。独立流编号大于 2、额外定制流与编辑器选择仍需单独处理。
- 对照 `shaderapidx8.cpp:4209–4277,6905–7834,11562–11743`，按原始 x64 [命令流](../src/materialsystem/shaderapidx11/native_commands.cpp)解码跳转、调用、常量、纹理、实例调制、骨骼、环境与本地灯光。保留预留的实例环境贴图操作码处理。交叉复核后改为每批清局部反射槽，仅有实例命令时才选实例模板，不污染下一批。
- 静态复核 `git diff --cached --check` 和文档链接、锚点。补充命令边界、动态追加、部分解锁等 GoogleTest 源码，未构建、未运行。下一步统一接入生产构建与真实离线程序表。

### 2026-12-15 · 2.2 状态、矩阵与网格数据

- [矩阵栈](../src/materialsystem/shaderapidx11/native_matrix.cpp)按冻结版的行列、视图与投影顺序生成 c4、c8、c58，用户裁剪面在像素中心调整前求值。[快照](../src/materialsystem/shaderapidx11/native_render_context.cpp)对照 `491f7e1` 的 `vertexshaderdx8.cpp:3539–3667` 和 `shaderapidx8.cpp:13695`，按首次请求分配 VS、PS 句柄，清除后按原顺序复用空位。输出绑定失败按槽和视口保持，直至对应重绑成功。
- [提交层](../src/materialsystem/shaderapidx11/native_mesh.cpp)沿用冻结 `meshdx8.cpp:4125–4310,6444` 的双偏移，增加独立颜色和 Flex、R32 索引及点线三角形和条带。R16 条带的 0xffff 先提升为 R32。仅当版本、地址和长度均相同时复用同一槽最后一次静态数据。动态范围始终 DISCARD。
- 交叉复核后补充快照地址稳定、跨 Pass 失败与索引范围用例。执行 `git diff --cached --check` 和文档链接、锚点检查，尚未构建或运行。下一步用材质回调逐 Pass 绑定实例和原始程序组合。

### 2026-12-15 · 2.1 系统内存表面、块压缩与读回

- 对照 `491f7e1` 的 `shaderapidx8.cpp:10043–10335,12038–12279,12397–12726`。[纹理存储](../src/materialsystem/shaderapidx11/native_textures.cpp)以 4×4 块计算 BC 上传范围，含 1×1 尾级。系统内存纹理使用紧密排列的 CPU 表面，更新时按冻结版矩形语义校验边界。读回从实际 OM 主槽复制并处理行距、格式与缩放。
- 增加[上传、锁、局部复制、读回用例源码](../tests/render/native_texture_tests.cpp)。交叉复核区分普通 MSAA 读取与 typed sRGB 的明确拒绝。已用 `git diff --cached --check` 核对差异，未运行编译或测试。下一步随公开接口统一接入这些路径，验收时检查像素和失败边界。

### 2026-12-15 · 2.2 动态 IMesh 入口

- `git show 491f7e1:src/materialsystem/shaderapidx9/meshdx8.cpp` 对照 2341、4028、4114、4214、5914 行和 `shaderapidx8.cpp:6720`。[动态网格](../src/materialsystem/shaderapidx11/native_dynamic_mesh.cpp)复用冻结 PC 顶点描述，保留追加、部分解锁、绘制后重用、索引子段、材质与实例颜色相乘、模型矩阵转置。公开索引容量沿用 `INDEX_BUFFER_SIZE`，顶点按步长和关图预算限制。
- 交叉复核后处理空锁临时指针、独立容量耗尽、非法布局及颜色流标志。新增容量用例源码。`git diff --cached --check` 和本地文档链接、锚点静态核对，未构建、未运行测试。当前仅接非蒙皮单流三角形列表，未接覆盖缓冲、独立颜色流、实例灯光和队列。实际通过条件仍是同一材质两次绘制和切换第二材质时，矩阵、调制、采样、首索引及 Pass 顺序均与 DX9 一致。

### 2026-12-15 · 2.2 单流网格和常量缓冲

- `git show 491f7e1:src/materialsystem/shaderapidx9/shaderapidx8.cpp` 核对 4209、10731、12734 行，另核对 `meshdx8.cpp:3863,4308`。[材质绘制](../src/materialsystem/shaderapidx11/native_draw.cpp)保留材质页比较和首实例 Alpha，通过原材质回调推进 Pass。[动态网格](../src/materialsystem/shaderapidx11/native_mesh.cpp)分开校验顶点基址、最小索引和图元起点，单流单实例 R16 三角形列表用 WRITE_DISCARD 和 DrawIndexed。VS/PS 各自使用 b0，按能力限制常量范围。
- 交叉复核后补充失败 Pass 阻断和释放时解除 IA、VS/PS 缓冲引用。新增[网格与常量回读用例源码](../tests/render/native_mesh_tests.cpp)。`git diff --cached --check` 静态检查，未构建、未运行测试。下一项为动态网格调用方，仍缺实际管线、命令解析和 SM5，不能据此认定已出图。

### 2026-12-15 · 2.2 静态快照与动态常量

- 对照 `491f7e1` 的 `shadershadowdx8.cpp:217,629,728` 与 `shaderapidx8.cpp:3445–3491,5430–5515,10711–10774`。[Shadow 外观](../src/materialsystem/shaderapidx11/native_shadow.cpp)记录程序名、静态组合、采样与管线状态，复用原 PC 顶点描述计算。按有效状态复用短整数 ID，清表后重建默认快照。交叉复核后修正 AlphaToCoverage 失效、顶点维数校验与默认状态重建。保留动态组合、浮点常量和跨 Pass 网格。
- `git diff --cached --check` 静态检查，新增快照归一化、跨 Pass 和空常量范围用例源码。未构建、未运行测试。顶点程序存在性目前按请求名称记录，实际变体可用性、排序与 GPU 提交待接入。

### 2026-12-15 · 分离设备与 ShaderAPI 外观并修复目标状态

- `194639d` 对照冻结 `491f7e1` 的 `shaderapidx8.cpp:1978–1981`，为设备建立单独虚表。模式切换核对设备与 API 的归属，保留同一个生命周期和后端。
- 交叉复核 `shaderapidx8.cpp:8049–8069,8190–8220,8790–8814,9035–9325`。成功绑定后才更新语义状态，次槽保留主槽与深度，切换目标和删除纹理清除采样别名。视口限制随目标恢复，空查询也返回一个视口。补充双阶段解绑用例源码。
- `git diff --cached --check` 静态检查。按用户要求未构建、未运行测试。不同尺寸 MRT 逐槽切换仍待验证，下一步接快照与提交。

### 2026-12-15 · 调整原生 DX11 后端分层

- 根据新架构审查，确认先补齐完整纹理 API 会把资源、ABI、设备恢复和材质绘制顺序耦合在一起。文档改为两个独立 ABI 外观、共享 `NativeBackend`、`SourceRenderContext` 和 `D3D11Backend`，并将 `UnlitGeneric` 垂直闭环设为 2.1→2.3 的首条实现路径。
- 同步更新[重构方案](dx11-rebuild.md)、[路线图](roadmap.md)和[接口映射](dx11-interfaces.md)。保留 DX9 冻结基准、显式缺失能力、PBR 延后和禁止伪造成功的约束。仅修改文档，未构建、未运行测试，未宣称运行时等价。

### 2026-12-15 · 建立共享后端与 Source 语义状态边界

- 新增 `NativeBackend` 和无 D3D 依赖的 `SourceRenderContext`。后者保存快照代次、Pass、RenderTarget、纹理槽、视口、裁剪、网格双偏移和 VS/PS 常量脏区。保留 `NativeDeviceBase` 作为过渡 ABI，不注册不完整的两个公开接口。
- 将设备初始化、缩放、Present、设备移除和关闭状态发布到共享后端，接入生产 Xmake 文件。UnlitGeneric 的 DX9 调用链和 `m_FirstIndex` 双重语义已同步到 Shader 文档。
- 交叉 Review 后补充多 Pass 索引、顶点纹理槽、64 位 `VertexFormat_t`、网格状态清理和 DX9 顶点基址与 primitive 首索引的区分。静态检查通过，未构建、未运行测试。SourceRenderContext 尚未接入正式 `ShaderApi029` 绘制调用，仍不能宣称 DX11 可启动或与 DX9 等价。
- 接入原生纹理句柄的格式查询、批量创建、配对深度、删除、修改和锁定入口，设备停用时 `IsTexture` 仍可查询旧句柄。当前 `TexImage2D`、`TexSubImage2D`、系统内存纹理和正式 ShaderAPI 绘制仍未接通。
- 补入 PC `TexImage2D` 和 `TexSubImage2D` 的单切片上传入口，忽略 DX9 的 tiled 标志，按源格式、压缩块行距、子矩形和修改句柄转交 `TextureStore`。系统内存纹理、`UpdateTexture`、完整格式转换和正式绘制仍未接通。
- 接入首批 `BindTexture`、`BindVertexTexture`、`SetRenderTarget`、`SetRenderTargetEx`、单视口、`BeginPass`、`RenderPass` 和 `ClearSnapshots` 语义桥。`RenderPass` 目前只记录 Pass 状态，尚未提交 Shader、网格和 Draw 调用，缺失能力会继续阻断正式工厂注册。

### 2026-12-15 · 2.1 延迟切模式、挂起和设备移除

- 设模式提交 `c95259d`。对照冻结版 `shaderdevicedx8.cpp:2464–2519,2722–2866,3427–3564`、`shaderapidx8.cpp:5195,12009` 与 `cmaterialsystem.cpp:1531–1618,3477–3572`。在[设备抽象基类](../src/materialsystem/shaderapidx11/native_factory.cpp)按线程区分呈现前后检查，合并最小化和其他程序初始化，保留最后一次受支持的窗口模式请求，翻页后按原槽位重绑默认目标。补四项[生命周期用例](../tests/render/native_lifecycle_tests.cpp)。
- 子代理复核后修正缩放失败重试、嵌套挂起、跨线程可用标记与外部设模式绕过挂起。若部分释放后设备移除，通过 [ShaderFactory 私有服务](../src/materialsystem/managed_release.h)在旧表存活时补齐纹理和光照页释放，不重放已执行的回调。`git diff 491f7e1 -- src/materialsystem/shaderapidx9/shaderdevicedx8.cpp src/materialsystem/shaderapidx9/shaderapidx8.cpp src/public/shaderapi/ishaderutil.h src/materialsystem/ctexture.cpp` 为空，检查暂存差异与文档链接和锚点。未构建或运行测试。共享材质系统改动须复验 DX9，原生端尚缺具体纹理接口、窗口消息来源和网格实现，未验证真机设备移除、重试和队列同步。

### 2026-12-15 · 2.1 两种设模式入口和失败重试

- 生命周期提交 `6ef1eab`。对照冻结版 `shaderapidx8.cpp:2240,2553–2708`、`shaderdevicedx8.cpp:1249,1375–1455` 和 `cmaterialsystem.cpp:1419–1444,1563–1616`。在[工厂](../src/materialsystem/shaderapidx11/native_factory.cpp)区分游戏首次启动和管理器按接口释放的路径。新设备成功初始化后才恢复材质，失败保留恢复责任。接入同步开关和强制纹理的 SetDefaultState。补四项[模式用例](../tests/render/native_lifecycle_tests.cpp)。
- 子代理核对重试、回调与接口偏移。改用模块内有类型的实例分别核验两个接口，避免从外部接口向下强转。`git diff --cached --check`、文档链接与锚点检查通过。未构建或运行测试。公开接口仍未注册。物理后备缓冲为 BGRA8，逻辑 BGRX、16 位候选及目标 alpha 仍需同卡对照。待接真实丢设备触发与延迟切换，验证重试不重复释放光照页或下载纹理。

### 2026-12-15 · 2.1 设备资源释放、恢复与窗口缩放

- 帧同步提交 `9a688af`。对照冻结版 `shaderdevicedx8.cpp:1633–1660,2496–2699`、`shaderapidx8.cpp:2553–2708,4957–5001` 和 `cmaterialsystem.cpp:1419,1531–1618`。[设备基类](../src/materialsystem/shaderapidx11/native_device_base.h)复用原线程事件与 ShaderUtil，首次释放先排空查询，最后恢复先绑定默认目标。重复初始化复用已有同步对象。窗口缩放同步垂直同步设置。补五项 [GoogleTest](../tests/render/native_lifecycle_tests.cpp)。
- 子代理复核后修正两处。缩放回调前只发布 KeyValues 条件，仍读旧尺寸。排队的释放不覆盖已完成标记，缩放重试不能消费外部释放层次。`git diff --cached --check` 与本地链接、锚点静态检查通过。未构建或运行测试。网格、状态重置和其他程序初始化仍需具体实现，未注册半成品设备。待接完整换设备、最小化和延迟模式切换，验证首启无重复下载、换模式后恢复一次、失败可重试。

### 2026-12-15 · 2.1 帧同步与设备失败时的资源所有权

- 格式选择提交 `4deacb7`。对照冻结版 `shaderapidx8.cpp:4327–4481`、`shaderdevicedx8.cpp:2337–2456` 和材质系统的 BeginFrame，加入[双槽事件与纹理同步](../src/materialsystem/shaderapidx11/native_sync.cpp)及 [WARP 用例](../tests/render/native_texture_tests.cpp)。设备初始化与关闭负责分配和排空。Present、缩放失败时不再直接销毁句柄表。管理器按设备是否存在阻止绕过释放的重新初始化。
- 子代理对照首轮等待次序、时间上限、材质释放顺序和跨线程事件。复核后改为可选同步纹理创建失败仅告警，设备移除仍报错。`git diff 491f7e1 -- src/materialsystem/shaderapidx9/shaderdevicedx8.cpp src/materialsystem/shaderapidx9/shaderapidx8.cpp src/materialsystem/cmaterialsystem.cpp` 仅见已记录的预览依赖移除。检查暂存差异、文档链接与锚点。未构建、未运行测试。正式同步调用、失效设备恢复与强制纹理路径的状态副作用仍待对照。

### 2026-12-15 · 2.1 按设备能力选择纹理格式

- 高精度上传提交 `abfe5fb`。对照冻结版 `colorformatdx8.cpp:100–451`、`texturedx8.cpp:183`、`shaderapidx8.cpp:8633,9328` 和 `shaderdevicedx8.cpp:2218`。[设备初始化](../src/materialsystem/shaderapidx11/native_device.cpp)检查 DXT1、DXT3、DXT5。[纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)分开公开查询、实际创建和请求格式记录。加入 I8、IA88、A8、5551、4444，补三项 [WARP 用例](../tests/render/native_texture_tests.cpp)。
- 子代理复核后分开线性与双视图能力，按实际采样、立方体和体纹理维度检查候选，A8 共用线性视图。在 [CPixelWriter](../src/public/pixelwriter.h)只新增内联原始锁区入口，无新成员或虚函数。IA88、UV88 可按原始字节读写，逐像素写入大小保持零。`git diff 491f7e1 -- src/materialsystem/shaderapidx9/colorformatdx8.cpp src/materialsystem/shaderapidx9/shaderdevicedx8.cpp src/materialsystem/ctexture.cpp` 无差异。静态检查暂存差异、文档链接与锚点。未构建或运行测试，未验证正式接口、同卡格式表与旧 DX9 复验。

### 2026-12-15 · 2.1 高精度纹理上传与 BC1 别名

- 清除提交 `cf774b4`。对照冻结 `colorconversion.cpp:1269–1385`、`cmaterialsystem.cpp:1628` 和 `imageformat.cpp:327`，在[纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)接入 RGBA16 整数与半浮点互转、半浮点到 RGBA32F 和整数到常用字节格式。DXT1_ONEBITALPHA 与 DXT1 按相同 BC1 块直传。新增一项 [WARP 用例](../tests/render/native_texture_tests.cpp)并扩展尾 mip 检查。
- 子代理复核后将紧排行跨度乘积改为 64 位，避免 16384² 的 RGBA32F 转换缓冲长度回绕。`git diff 491f7e1 -- src/bitmap/colorconversion.cpp src/bitmap/imageformat.cpp src/materialsystem/shaderapidx9/texturedx8.cpp` 无差异。静态检查暂存差异和文档链接，未构建或运行测试。RGB32F 输入和跨压缩格式转换仍待对照。

### 2026-12-15 · 2.1 视口与裁剪范围内清除

- 共享深度提交 `88012cf`。按冻结版 `shaderapidx8.cpp:12038–12096,12151–12272,13671`，在[纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)处理颜色清除、独立深度与模板掩码和指定值的模板矩形。逐槽用线性颜色视图，线性帧缓冲沿用 `GammaToLinear` 查表和 8 位截断。局部深度与模板复用 [BlitVS](../src/materialsystem/shaderapidx11/native_blit.hlsl)，不更换共享深度。新增三项 [WARP 用例](../tests/render/native_texture_tests.cpp)。
- 子代理复核后修正先清默认 DSV 再创纹理时的设备归属，限制共享深度清除范围，并在测试中初始化 MathLib。`git diff 491f7e1 -- src/mathlib/color_conversion.cpp src/materialsystem/shaderapidx9/shaderapidx8.cpp` 无差异。静态检查 `git diff --cached --check`、文档链接及锚点。未构建或运行测试。正式 API 仍需对接渲染抑制、状态提交、模板启用与实际裁剪，单独保留服从模板的材质绘制。MSAA、遮挡查询和临时颜色面的成本未验证。

### 2026-12-15 · 2.1 小颜色目标共享较大深度

- 跨格式上传提交 `6076388`。对照冻结版 `shaderapidx8.cpp:9209,9261,9340`、`matsys_interface.cpp:677–755` 和 `viewpostprocess.cpp:1697–1742`。[纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)保留原 DSV，将较小的自建颜色目标临时扩展至深度尺寸。重新绑定前按逻辑范围回写，保持原采样尺寸和颜色槽，缩放前统一解绑。新增两项 [WARP 用例](../tests/render/native_texture_tests.cpp)。
- 子代理发现外部 ClearState 后增量更新可能恢复旧 MRT。改为读取实际 OM 视图，补不同尺寸重绑回归。`git diff 491f7e1 -- src/materialsystem/shaderapidx9/shaderapidx8.cpp src/materialsystem/ctexture.cpp src/engine/matsys_interface.cpp` 无差异，静态检查暂存差异、文档链接与锚点。未构建或运行测试。局部深度与模板清除、非等大后备颜色、MSAA、额外显存与复制成本待验证。

### 2026-12-15 · 2.1 常用未压缩纹理跨格式上传

- 双向复制提交 `7d02a5c`。对照冻结版 `texturedx8.cpp:608,845`，在[上传入口](../src/materialsystem/shaderapidx11/native_textures.cpp)按源字节数检查行距、层距和最后一行，逐行调用 [bitmap](../src/bitmap/colorconversion.cpp)，所有层转换成功后一次提交。新增三项 [WARP 用例](../tests/render/native_texture_tests.cpp)，覆盖蓝幕立方体子区、非对齐 4444、A8 掩码和体纹理的跨层边界。
- 子代理复核了转换器、修改副本轮换和奇数行距。将旧用例中已支持的 BGRA 输入改为不支持的 P8。`git diff 491f7e1 -- src/bitmap/colorconversion.cpp src/materialsystem/shaderapidx9/texturedx8.cpp` 无差异，检查 `git diff --cached --check` 与文档链接。未构建或运行测试。仍需核对创建时的最佳格式、压缩和高精度转换，并接入正式 ShaderAPI。

### 2026-12-15 · 2.1 当前颜色槽双向复制

- 上一提交 `b3ecfc8`。按冻结版 `cmatrendercontext.cpp:2120,2217`、`ctexture.cpp:4021,4041` 和 `shaderapidx8.cpp:10031–10107,10281–10324` 对接[纹理层复制](../src/materialsystem/shaderapidx11/native_blit.cpp)。同格式等尺寸按区域复制，缩放或换格式走离线 SM5。新增五项 [WARP 用例](../tests/render/native_texture_tests.cpp)，覆盖 MRT、双向偏移、过滤、颜色 Alpha、视图恢复和失败边界。
- 子代理复核后补上外部强类型 sRGB 的线性临时纹理与整数格式拒绝。多采样目标和强类型 sRGB 多采样源尚不支持。正式接口未接通，待核对放大时邻色、驱动舍入和内部 Draw 对遮挡查询的影响。用 `git diff 491f7e1 -- src/materialsystem/shaderapidx9/shaderapidx8.cpp src/materialsystem/ctexture.cpp src/materialsystem/cmatrendercontext.cpp` 确认参照无差异。检查暂存差异和文档链接，未调用 FXC、构建或运行测试。

### 2026-12-15 · 2.1 光照页锁与过程纹理副本

- 体纹理提交 `a80d721`。对照冻结版 `cmatlightmaps.cpp:679,2007`、`ctexture.cpp:1480`、`shaderapidx8.cpp:9350–9553`。在 [纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)加入按修改句柄上传和锁定、首次写入轮换、解除 VS/PS 绑定、按矩形保留像素及解锁回写。新增六项 [WARP 用例](../tests/render/native_texture_tests.cpp)，覆盖六副本绕回、HDR 光照页、立方体面、行跨度溢出和锁失效。
- 子代理交叉复核后，对齐了普通二维纹理忽略面号、超出 mip 不轮换、有效 mip 在尝试加锁前轮换的先后顺序。同步读回有成本，未测性能。多副本 RT 和深度不支持，上传仍需统一格式适配。用 `git diff 491f7e1 -- src/materialsystem/shaderapidx9/texturedx8.cpp src/materialsystem/ctexture.cpp src/materialsystem/cmatlightmaps.cpp` 核对参照文件无差异，`git diff --cached --check` 与文档本地链接和锚点检查通过。未构建或运行测试，正式 API 调用和画面尚未验证。

### 2026-12-15 · 2.1 体纹理与颜色校正

- 对照冻结版 `ctexture.cpp:3634`、`texturedx8.cpp:814` 和 `ccolorcorrection.cpp:149`，扩展 [原生纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)。深度 0 归一为 1，深度大于 1 创建 3D 资源。按 mip、Z 区间、行距和层距更新，保留其他层。颜色校正的 BGRX8888 按 RGBA 存储，采样 Alpha 为 1。新增三项 [WARP 用例](../tests/render/native_texture_tests.cpp)。
- 子代理对照冻结源码复核了 32³ LUT、通道、尾 mip、单片与整卷长度。用 `rg -n 'TexImage2D|TexSubImage2D' src/materialsystem/ctexture.cpp`、`git diff --cached --check` 及本地链接与锚点检查静态核对。未构建或运行测试，实际采样、正式 API、跨格式输入和设备恢复仍待验证。

### 2026-12-15 · 2.1 阴影占位目标与多目标切换

- 硬件配置提交 `66d1f32`。对照冻结版 `clientshadowmgr.cpp:1539`、`cmatrendercontext.cpp:1622`、`shaderapidx8.cpp:9210` 和 `colorformatdx8.cpp:99`，保留 NV_NULL 句柄、尺寸和槽位，仅绑定真实输出。销毁占位目标保留独立深度。ARGB8888 和 RGB565 渲染目标分别按 BGRA8888 和 BGR565 存储。
- 子代理交叉复核发现旧副槽与新主槽尺寸冲突。新增 `TargetBindings` 收集逐槽请求并整组校验提交。仅有占位颜色时允许较大深度，仍须在正式 API 中按逻辑尺寸设视口，并在清除、复制、采样或绘制观察状态前提交。新增四项 [WARP GoogleTest](../tests/render/native_texture_tests.cpp)。用 `git diff --cached --check`、`rg -n 'CommitRenderTargetAndViewport' src/materialsystem/cmatrendercontext.cpp` 及本地链接和锚点检查静态核对。未构建或运行测试，实际阴影画面与恢复未验证。

### 2026-12-15 · 2.1 共享硬件配置与适配器能力

- 对照 `491f7e1` 的 `InitAdapterInfo`、`OnAdapterSet`、`ComputeCapsFromD3D`、`ReadHardwareCaps`、`SetMode`，接入 [分级](../src/materialsystem/shaderapidx11/native_profile.cpp)和 [dxsupport.cfg 覆盖](../src/materialsystem/shaderapidx11/native_support.cpp)。共享 Windows 的 `CHardwareConfig`，保留 DX9 头文件顺序。新增 [12 项 GoogleTest](../tests/render/native_profile_tests.cpp)，覆盖厂商、HDR、雾、阴影、GL 模拟、分级及配置覆盖顺序。
- 子代理指出多卡顺序漂移、探测设备失效后被复用、配置初始化延后和 GL 模拟遗漏。现按管理器生命周期固定 DXGI 枚举，临时设备在探测后释放，先缓存全卡数据再重新计算选中卡。仍须核对图元与纹理限制、驱动私有格式、显卡移除及重连。`git diff 491f7e1 -- src/materialsystem/shaderapidx9/hardwareconfig.cpp`、`git diff --cached --check` 和本地文档链接及锚点检查用于静态复核。未构建、未运行测试，2.1 未验收。

### 2026-12-15 · 共享 WMI 显存查询修复

- 设备底层提交 `61a4e93` 后，单独修复 `shaderapidx9/wmi.cpp` 的既有缺陷。空枚举不再解引用空对象，每次成功枚举后释放本轮对象，保留最后一次成功读取的 `AdapterRAM`。两个后端均使用此文件，修复不计入等价迁移。
- `git diff 491f7e1 -- src/materialsystem/shaderapidx9/wmi.cpp` 与子代理静态复核确认成功路径取值顺序未改。`git diff --check 491f7e1` 无报错，检查 1,336 个本地文档链接及锚点无失效项。`git rev-parse codex/dx11-foundation 'snapshot/dx11-foundation-20261215^{}'` 均为 `491f7e1`。未构建或运行测试。恢复后先对照冻结版与本分支 DX9 的正常推荐设置，另验空结果、中途失败和多卡释放。

### 2026-12-15 · 2.1 替换预览入口与原生设备、纹理底层

- 2.0 审计提交 `d32efd6`。根据[依赖表](dx11-dependencies.md)删除手工材质分派、旧 Shader 和预览接口，替换 Xmake 工厂。共享路径恢复 DX9 的启动、线程、SpriteCard、贴花和 UI 条件。保留手动 DX9、无渲染源码与选择入口。冻结点没有独立的 shaderapiempty Xmake 装配目标，未验证该模式可运行。
- Windows x64 设备枚举和 Present 统计取自 `491f7e1` 的 DXGI 代码，保留 GPU 查询。新增原生纹理及五项 WARP GTest，迁移 [Render Lab](render-lab.md)。正式接口检查保留完整要求，当前预期失败。原生产解码和真实贴花动态网格仍需恢复覆盖。
- 子代理对照冻结 DX9 复核。修正多卡二次选卡、无桌面模式、工厂查询范围、模式回调时机、sRGB 后备视图、MRT 次槽和设备错误诊断。暂拒绝未接通释放恢复的重复设模式。用 `git diff 491f7e1 -- src/materialsystem/shaderapidx9`、`rg -n 'SHADER_PREVIEW_VERSION|SHADERAPI_EMPTY_BASE_ONLY|dx11_decal.h' src tests` 和 `git diff --cached --check` 静态核对。未执行构建或测试，2.1 未通过验收。

### 2026-12-15 · 2.0 冻结与静态审计

- `git status --short --branch` 仅显示 `## codex/dx11-foundation`，`git rev-parse HEAD` 为 `491f7e1a7492f640fcde473b502b622b7d778cad`。执行 `git tag -a snapshot/dx11-foundation-20261215 491f7e1 -m '冻结原生重构前 DX9 行为基准与 DX11 预览底座'` 与 `git switch -c codex/dx11-native 491f7e1`。用 `git rev-parse 'snapshot/dx11-foundation-20261215^{}'` 核实目标。
- 按 `rg -n 'SHADER_PREVIEW_VERSION|nativeDX11' src` 和冻结源码交叉审查[接口](dx11-interfaces.md)、[Shader](dx11-shaders.md)及[依赖](dx11-dependencies.md)。补入 DLL 探测、贴花条件声明、ATI2N 圆外差异和依赖旧日志的证据脚本。组合清单不代表运行时覆盖。仅静态核对，下一项为替换入口并明确报告缺失接口。

### 2026-12-15 · 明确等价重构边界

- 统一架构、路线和重构方案中的 1:1 定义，补充共享代码的独立对照、画面偏差的阻断条件及提效证据要求。
- 核对本地链接、锚点和 `git diff --cached --check`。仅改文档，未构建或测试。下一步按业务行为建立清单。

### 2026-12-15 · 原生后端与可选 PBR 设计

- 对照 `git status -sb`、`git log -3 --oneline` 和 `rg -n 'SHADER_PREVIEW_VERSION|CShaderShadowEmpty' src/materialsystem` 涉及的接口，结合 `dd02170` 的材质规则，更新技术路线、架构、旧底座说明和索引。
- 静态核对文档链接、锚点及 `git diff --cached --check`。本次仅更新设计，未删适配器、未创建重构分支、未构建或测试。下一项通过条件为三份清单能追到实际调用方及替换范围。

### 2026-12-15 · 基础版文档复核

- 移除 4.1 和第五阶段对增强包与画质档位的依赖，统一构建、安装、Mod、性能和兼容性说明。旧实验保留在历史专题和 `dd02170`。
- 对照容量查询与现有脚本，检查 Markdown 本地链接、标题锚点和 `git diff --check`。未构建、未运行测试，下一步仍为静态核对网格锁定和贴花布局。

### 2026-12-15 · 三方只读复核

- **范围**　迁移后由三位子代理分别对照 `62dea8f`、`dd02170` 和 `0f38fa5`，检查渲染、工程及工具。`git rev-parse HEAD:src/materialsystem/shaderapidx11 62dea8f:src/materialsystem/shaderapidx11` 均为 `9b9a21e6dd35b94f6c3aaacf82f4d307bd47048a`。安装模块解析、ZIP 装配、Workshop 和 EMS 生产路径保留。
- **修正**　战役复核按基础版记录读取，恢复性能采样停止标记及前台保护。普通 Mod 样例共用生成脚本，恢复缺包、截断、胜出包与预缓存诊断。移除无使用方的游戏内 RenderDoc 配置，默认符号检查与现有四个模块一致。
- **限制**　静态检视和 `git diff --check` 不覆盖编译或运行。未运行测试。直接绘制预算回到 32,768，优先核查高密度模型，详见[网格容量风险](foundation.md#网格容量风险)。

### 2026-12-15 · 混合回退

- 从 `0f38fa5` 创建基础分支，`git restore --source=62dea8f --staged --worktree -- src/materialsystem/shaderapidx11` 恢复后端。拆除外部 PBR、画质预设与屏幕空间光照依赖，保留普通光照、挂载和资源释放修复。
- 通过 `git diff 62dea8f HEAD -- src/materialsystem/shaderapidx11` 核对零差异。精简增强专项，保留原版场景、基础 Render Lab、安装与 Mod 对照。按用户要求未运行构建或测试。旧记录只描述当时版本。

### 2026-12-15 · 冻结增强版并隔离对照入口

- **变更**　快照包含原工作区 145 个文件。底座复用现有管线，锁定增强开关，新增启动参数冲突测试，扩展街道脚本。测试文件未发现完全重复项，抽查重复断言使用不同输入，未删除。
- **已完成**　`./scripts/check-renderlab.ps1 -WithTests -Python $py -Run parityBase01` 通过渲染 GTest 69 项、Python 34 + 6 项、WARP 32 项。`xmake build -j 8 game_runtime` 和 `xmake build -j 8 launcher_install` 通过。
- **暂停**　街道对照在 DX11 运行阶段按要求中止，恢复隔离目录原配置与日志，未启动 DX9。未完成双端画面对照，后续先审查世界材质。

### 2026-12-15 · 3.5 实机光照与 3.7 战役批次

- **变更**　测试专用开关随主视图下发并清历史，档 0 与档 3 分进程。双图脚本固定机位和曝光，对照点灯、撤灯、手电、单项恢复、移动与回位。战役脚本按原版任务清单批量换图，独立回读 CPU、GPU、内存与 Present 窗口。新增显式档 0 覆盖保存档 3 的设置用例。
- **离线**　`xmake build -j 8 game_runtime`、`xmake build -j 8 launcher_install`，`./scripts/check-renderlab.ps1 -WithTests -Run hotwarp02 -Python $py` 与 `-Hardware -Flip -Run hotgpu02 -Python $py`。渲染 GTest 68 项、WARP 与硬件各 32 项通过。`node --test tests/runtime/*.test.cjs` 149 项，Python unittest discover 的 runtime、renderlab、performance 分别 58、34、6 项通过。runtime 首次缺编码器，补入本地 courtyard-codec 和 hash-libs 后重跑。
- **实机**　`./scripts/run-lighting-review.ps1 -Run light01` 首轮 52 帧有颗粒干扰。禁用测试颗粒后 `light02` 采集 64 帧，系统 python 占位程序无法评审，改用 `& $py scripts/review-lighting.py build/perf/lighting-review-light02/q0 build/perf/lighting-review-light02/q3 --out build/test-results/lighting-light02` 成功。第二轮回位档 3 平均绝对差为街道 0、沼泽 0.22（8 位），未据静帧判断没有拖影。脚本现提前检查 Python 依赖。
- **分项复评**　`./scripts/run-lighting-review.ps1 -Run light03 -Quality 3 -Python $py`，`& $py scripts/review-lighting.py build/perf/lighting-review-light02/q0 build/perf/lighting-review-light03/q3 --out build/test-results/lighting-light03`。复用档 0 的 16 帧，新采档 3 的 60 帧，无硬错误。街道、沼泽的诊断图恢复校正后响应像素分别为 GTAO 35.49% / 26.89%、SSGI 9.27% / 2.52%、SSR 0% / 0.07%。仅说明诊断可见变化，未经材质加权的显示值不代表实际收益。正常图街道 GTAO 超噪声块 4.19%，两图 SSGI 与手电阴影未见可靠改善。下一步只选有明确反射权重和遮挡边缘的机位，保持通用参数，不按图调强度。
- **独立安装**　`./scripts/package-runtime.ps1 -Run hotzip01 -PrepareGame` 验证 31 项。相同编号的 `check-dx11-profile.ps1` 10 组和 `check-c1-addon-cycle.ps1` 5 阶段通过。该 ZIP 早于仅测试用的颗粒锁定改动，未当作最终同构建交付。
- **批次**　原版资源只读补齐至隔离目录，`./scripts/run-campaign-review.ps1 -Run full01 -Python $py` 启动 14 战役批次。第 9 战役后主动暂停，36/57 图、27 次换图、72 张截图有效，无移动和黑白屏告警。C10～C14 共 21 图未跑。大量机位落在安全屋，继续采集对 3.5 归因收益低。入口现默认离线回读，候选版显式加 `-Full` 才启动全量。

### 2026-12-15 · 五包并行主体开发与隔离回归

- **代码**　并行完成 3.3 世界与道具、3.4 角色与动态模型、3.6 特效与最终画面，以及 4.1 只读挂载审计和 4.2 重 Mod 证据框架。共享 RT、材质槽位、探针准入和历史资格位未改变默认档与旧路径。
- **验证**　`xmake build -j 8 game_runtime`、`xmake run runtime_tests` 通过。`./scripts/check-renderlab.ps1 -WithTests -Run pack03` 通过 66 个 Render GTest、28 个 Python Render Lab、6 个性能测试和 32/32 WARP。硬件 HDR-FLIP `packgpu03` 32/32。Node 运行时测试、PowerShell 入口和文档检查通过。
- **实机**　`./scripts/check-campaign-visual.ps1 -Run packprobe01 -Smoke -Fixture build/perf/install-light35mods/cycle-source` 通过。两次刷新复用计数为 2，酒店和街道各捕获一帧，模块和源包摘要一致。`./scripts/run-mod-cycle.ps1 -Run packcycle01 -Fixture ...` 两轮通过，私有内存峰值变化约 13.2 MiB，专用显存峰值变化约 −2.5 MiB。该短测不代表重 Mod 长期无泄漏。
- **未签收**　真实 Workshop 更新、停用、退订恢复、重 Mod 大包、真实联机和 3.5/3.7 跨战役画质收益仍未完成。Render Lab 和两轮小包压力不能替代全游戏签收。

### 2026-12-15 · Render Lab 离屏、时域与硬件联调

- **入口**　按[测试说明](render-lab.md)执行 `./scripts/check-renderlab.ps1 -WithTests -Run release-warp04 -Golden build/test-results/rehearsal-warp` 和 `-Hardware -Flip -Run release-gpu04`，用 `-Python` 指定本地解释器。Release x64 渲染 GTest 63 项、Python 25+6 项、两后端各 26 项通过。用 `python scripts/lab_golden.py build/test-results/suite02 build/test-results/rehearsal-warp --approve` 创建演练快照，47 份浮点文件匹配。此次没有启动游戏。
- **结果**　WARP 含基线比对约 1.58 秒，RX 9070 GRE 含 HDR-FLIP 约 2.09 秒，均不含构建和 Python 启动。合成输入上 SSR 542 处命中与解析交点一致，八帧 SSGI 闪烁 MAE 比值 0.519、亮度漂移 0.95%，斜边 SMAA 覆盖误差降低 56.05%。这些数值不能代表全战役效果。
- **验证失败路径**　用临时清单将 GTAO 容差收紧至 1e-12，`python scripts/renderlab.py --manifest build/test-results/negative.json --out build/test-results/negative03 --capture-on-failure` 返回 2 并生成 RDC。独立验证 RenderDoc 1.47 抓帧及回放。严格编译曾遇阴影测试常量折叠警告，改由常量缓冲传参后通过。
- **未签收**　`./scripts/check-renderlab.ps1 -Run final-perf -Hardware -Golden build/test-results/rehearsal-gpu -PerfGate` 使用同构建演练快照，91/92 通过，SSR 三轮 GPU P95 约 4.28～6.71 微秒，跨过 4.64 微秒门槛，返回 3 待复核。该轮在阴影夹具改用常量缓冲之前完成。最终构建用 release-gpu04 创建 rehearsal-gpu04 后跑 release-perf04，仍为 91/92，SSR 通过，BRDF 的 GPU P95 为 0.181～0.435 微秒，跨过 0.283 微秒门槛。两轮未见同一项持续超限。真实帧率、资源覆盖和视觉收益另验，未改运行时或默认档。

### 2026-12-15 · 离线渲染与轻量冒烟

- **日常**　按[构建命令](build.md#render-lab)执行 `xmake build renderlab_warp`、`python scripts/renderlab.py --out build/test-results/renderlab-v1`，五组生产函数全部通过。本机一次读回、差异计算和报告约 0.19 秒，不含构建。首轮解绑 UAV 时传空数组导致崩溃，已改传含空视图的数组。仅覆盖合成输入下的函数，未覆盖完整光栅化和时域序列。
- **回归**　`xmake build -j 8 render_tests` 和 `xmake run render_tests` 通过 63 项。按构建页运行两个 Python 模块通过 9 项，`node --test tests/runtime/*.test.cjs` 通过 133 项。已测单像素 alpha 差异、缺帧、无效浮点值和阈值反例。
- **实机**　`./scripts/check-campaign-visual.ps1 -Run labsmoke02 -Smoke` 单进程酒店、街道各一帧，硬件 DX11、模块摘要、换图和退出均通过。首轮采集与验证脚本版本不同，且 JPEG 写盘消息可能延后，已拆分地图顺序和截图身份检查。酒店帧处于开场动画，只证明流程可走通。
- **性能**　用 `scripts/sample-render-load.ps1 -ProcessId 17820 -Samples 3 -OutputFile build/test-results/loadgame.csv` 在首轮隔离客户端验证 CPU、3D 引擎与内存读数。用 `python scripts/analyze-presentmon.py build/perf/20261213-123151-213-room/main-chain.csv` 回读 3332 个间隔，平均帧率、1% Low 和 P99 与旧摘要一致。未测新构建正式性能，未接入 Tracy 或自动抓帧。
- **下一项**　以完整 Pass 的浮点目标和历史输入复现局部退化，保持日常零游戏启动。正常画质改善、真人合作和全战役覆盖仍未签收。

### 2026-12-14 · 3.5 通用光照首轮与隔离 Release

- **实现**　[通用材质与光照](architecture.md#通用材质与光照)接入原有世界和模型数据纹理的线性视图、模型点光来源、投影阴影面积过滤、GTAO 与 SSGI 重建和历史限制。档 0 保留旧路径。未新增定制材质或地图渲染分支。
- **构建**　Release x64，依次执行 `xmake build -j 6` 的 `game_runtime`、`launcher_install`、`render_tests`、`runtime_tests` 目标，`xmake run render_tests` 58 项、`xmake run runtime_tests` 34 项通过。先前嵌套着色器头查找失败已修复。测试与客户端争用启动文件后改为串行装配重跑。
- **复验**　[无包实机记录](dx11-acceptance.md#无包光照跨战役对照)含档位、手电、点光、阴影、切镜、缩放与正常移动。`node --test tests/runtime/*.test.cjs` 127 项，Python unittest 发现 `tests/runtime/*_test.py` 50 项、`tests/resources/test_*.py` 35 项通过。
- **样板**　`./scripts/prepare-c1-preview.ps1 -Run light35a -Pack robe01` 与 `./scripts/package-runtime.ps1 -Run light35mods -PrepareGame` 校验 31 项、安装升级和损坏拒绝。ZIP SHA256 为 `BBE21D9C8C69C8E2D70746932EC637A7490A66C614B1F33A730E965F368FF84D`。[四图对照](build.md) enhanced `bc99e5d197`、stock `4b89a86e31` 各 15 张，增强组 55 项选中、41 项实绘、50 张上传。旧 Mod 五阶段、同进程换图和密集模型重启 `4486cb30d4` 通过，`c1-stability.cjs` 回读成功。地图原有模板警告仍存在。
- **专项**　`python scripts/measure-studio-decal.py ff4e420eec` 验证动作往返，单层贴花变化 1105、恢复 1104。`python scripts/measure-smoke-occlusion.py 7845306578 27374e54cc` 通过快速遮挡和屋顶逆光，双向移动均约 0.33 秒，太阳切换亮度差 57.94。SMAA 运动与缩放 `34d80e6145`、画质启动优先级 `2cd2f6cf61` 通过。
- **补充复验**　单换额外 VTF 前后 `e6a3589d3f/4d32b69e34` 分别命中与回退。按 [SMAA 实机复验](smaa.md#实机复验)执行 `measure-smaa.py`，720p `9331673c87 f2a1ccc195 1ad89f70ec` 和 1440p `9732898100 5f0b52ae61 dc56d3cbff` 三档均通过，准星分别保持 128 和 256 像素。首次菜单流程中断，重新跑 `check-dx11-menu.ps1 -Run light35mods` 的 720p `b22b936cde` 和加 `-Height 1440` 的 `bf9aa6c56d` 均通过编辑与重启，各 11+4 张。开发目录与试玩包的六个被测 DLL 摘要一致。
- **边界**　未完成真人合作、真实订阅、重 Mod 或自建非 VAC 联机。下一项按上方步骤分离可见性损失，不能把诊断图当作最终收益。

### 2026-12-14 · 第三阶段按无包画质收益验收

- **变更**　保留阶段编号，优先推进 3.5。同步[架构](architecture.md#通用材质与光照)、[路线](roadmap.md#第三阶段--全游戏画质升级)、[场景与验收](visual-upgrade.md#无包画质对照)、材质回退及构建说明。冻结 C1 资产范围，通关签收与通用开发并行。
- **验证**　核对 `git status --short --branch`、`git log -3 --oneline` 和现有材质选择、光照分项及启动参数。`git diff --check` 通过。用 Node.js 扫描 19 份 Markdown，724 处本地引用中含 303 处标题锚点，均有效。用 PowerShell `Parser.ParseInput` 检查两组命令的语法，并对照街道脚本的九个截图点、曝光切换和结束标志。
- **未验证项**　本次仅修订文档，未构建、运行 GTest 或启动游戏。未改变运行时默认值，未签收 C1，未验证无包跨图收益。
- **下一步**　按[街道无包对照](build.md#固定视角画面对照)分离预设与 AA 影响，定位一个可在其他战役复核的光照问题。

### 2026-12-14 · 庭院地面步速和眼高补偿

- 两次执行 `./scripts/check-courtyard-reverse.ps1 -Run c1studio17 -Walk -Variant stock` 及对应 soft 组。首轮 32 帧的 soft 只到 X=2307.394，未覆盖终点。保留 X≥2308 的要求，延至 48 帧。
- `python scripts/measure-courtyard-motion.py 442e8c78cd 601a382934` 两组峰值均为 84.998。按眼高补偿后相对残差为 0.361、0.426，详见[实测](courtyard-surface.md#地面步行与视角起伏)。旧横移 fad2d81798、202bf3d9df 回放结果不变，8 项庭院测试通过。
- 保留自动曝光和原始水平配准结果。未验正常连续游玩，近景无过锐、运动无可见闪烁才冻结 soft-v1。


### 2026-12-14 · c1studio17 四图与密集场景

- 以下均为 -Run c1studio17。scripts/check-c1-preview.ps1 的 enhanced 9f1abe2987、stock 3a85b39580 各 15 张，均退出 0。scripts/compare-c1-preview.ps1 -Run c1studio17 -Enhanced 9f1abe2987 -Stock 3a85b39580 生成 11 机位对照。node scripts/c1-stability.cjs 回读两组均无贴花生成失败。两组各报一次 joint27、block size 16，模板成员各 44 条，缺失模板分别 9、11 条。
- scripts/check-c1-tile-route.ps1 归档 7aa862f304。node scripts/c1-preview-audit.cjs build/perf/c1-materials-robe01 build/perf/install-c1studio17/enhanced-c1_9f1abe2987 build/perf/install-c1studio17/tile_7aa862f304 核对 41 + 24 − 10 = 55 项实绘和 50 张上传，补充 20 机位无漂移。node scripts/check-c1-sources.cjs 对同版 Game Root 回读四图 NAV 16.14 及更新实体。
- scripts/check-c1-density.ps1 归档 87e8b11d9b。首进、换图返回、重启三次均显示 24 个实例，移除后为零，模型恢复点 335、373、358，残留 0、0、24。六处 BSP 贴花逐个计数到 6，清除后为零，画面残留 1、0、1。继续核对同版旧 Mod 和配置。I2 仍缺真人连续通关。

### 2026-12-14 · StudioRender 贴花临时区与 c1studio17

- 首次 f78dc40674 使用未注册的 r_drawmodeldecals，已弃用。改为切换模型线框和清除贴花，旧构建 572e42aaaf、bde3da060f 可复核变化。将网格和投影顶点临时区移出栈，补条带、局部映射、16 位追加检查及未完成层清理。按[两组实机命令](mod-stability.md#模型贴花的投影与回收)复测 a156599ae6、4c1822d41f。Nick 单次最高 14,388 个索引，门两次累计 2,022。未验证调试线框绘制、超限模型分批与连续形变。
- xmake build -j 3 launcher_install 通过，保留旧 StudioDecalHandle_t 转换警告。xmake test -v 通过 8 个程序共 125 项。node --test tests/runtime/*.test.cjs 通过 125 项，python -m unittest discover 的 runtime、resources 分别通过 36、35 项。
- scripts/prepare-c1-preview.ps1 -Run c1studio17 -Pack robe01 验证安装、升级、配置保留、损坏及缺失客户端拒绝。ZIP 共 31 项，摘要 EE1E31D83C86D1F99EA1E0BCC6C2069562DEAFF40985A7C11AE54A21A45C3942。相较 c1cloth16 仅 bin64/studiorender.dll 改变。下一步用新包复核四图、空包、补充路线和兼容性。

### 2026-12-14 · 商场玻璃、感染者与酒店反射

- 按[实机命令](dx11-acceptance.md#商场玻璃与感染者)运行 mall_glass 和 check-infected.ps1 三组。be377d5e74 的三处玻璃开关恢复差不超过 0.531，门区无变化。8fe0ff72c1、58aad68723、79d2594512 三轮各有 17 次同实体采样，动作与服装跨轮不同。逐帧复核空图、控制区及实际 SMAA 模式。未验正常合作路线。
- 按[探针与屏幕空间反射](remix-alignment.md#货架探针与屏幕空间反射)运行四轮共 64 张，python scripts/measure-shelf-reflections.py 60e44f706c 07a5126fd2 a7301e83bb 6b5dc9af0c 通过。只开探针时未形成同样反差，开 SSR 后左邻平均灰度从 6.825 到 17.333，斜带只变 0.075。保留原版，下一步检查已入包表面的反射边界。
- 隔离 Release 设置 L4D2_CONTENT 后 xmake test -v 通过 8 个程序共 124 项。node --test tests/runtime/*.test.cjs 通过 125 项。python -m unittest discover 分别在 tests/runtime 的 *_test.py 和 tests/resources 的 test_*.py 通过 31、35 项。未修改运行时或候选包。

### 2026-12-14 · 衣物三档与战役记录

- 按[衣物往返与投射光](smaa.md#衣物往返与投射光)运行三档采集和 python scripts/measure-survivor-motion.py --smaa 660874180c b88cd4ba00 68059715c1。三轮均退出 0，同姿势往返最大平均灰差 0.158 以内。后续看正常播放时的高光。
- 10935af 核对过图保存边界、同轮终局事件顺序、加油者、撤离人数和胜利地图。node scripts/c1-campaign-evidence.cjs build/perf/install-c1focus15/audit_27ec6662e9/console.log --negative-control 返回 campaignAccepted=false。仍需正常合作记录。
- node --test tests/runtime/*.test.cjs 通过 125 项。python -m unittest discover -s tests/runtime -p '*_test.py' 通过 26 项，tests/resources 下 test_*.py 通过 31 项。仅调整工具，未改客户端。

### 2026-12-14 · 烟柱往返和屋顶

- scripts/check-visual.ps1 -Scene smoke_occlusion -SmokeSweep 和 -Scene smoke_roof 各跑原版以及 -SmokeFade 24。python scripts/measure-smoke-occlusion.py 667a8679cd 1eb521f0f7 54d8a3fe68 923ba8be09 同构建 154 图，均退出 0。往返截边峰值 217、209 降至 4、6。屋顶亮背景两组均可见烟火。python tests/runtime/smoke_occlusion_test.py 通过 8 项。未把独立 VPK 装入预览。下一步在正常行走和直射逆光下确认浓度与提示可见性。


### 2026-12-14 · c1cloth16 四图复验

- scripts/prepare-c1-preview.ps1 -Run c1cloth16 -Pack robe01 回读 31 项。scripts/check-c1-preview.ps1 -Run c1cloth16 的 enhanced 和 stock 分别为 b3ca26dcd3、2b12bf0007，各 15 图，退出 0，空包无增强。scripts/compare-c1-preview.ps1 -Run c1cloth16 -Enhanced b3ca26dcd3 -Stock 2b12bf0007 生成 11 机位对照。node scripts/c1-stability.cjs 两组各报一次 joint27 和 block size 16，模板成员各 44 条，缺失模板 12 和 15 条。
- scripts/check-c1-tile-route.ps1 -Run c1cloth16 的 294b0e7987 通过 20 个机位，node scripts/c1-preview-audit.cjs build/perf/c1-materials-robe01 build/perf/install-c1cloth16/enhanced-c1_b3ca26dcd3 build/perf/install-c1cloth16/tile_294b0e7987 回读 55 项全部绘制、50 张 DDS，机位无漂移。下一步在本样板 Play-C1.cmd 选 R 正常游玩，记录三次真人交接、商场警报、加油与撤离。以上采集均不能替代 I2。


### 2026-12-14 · 货架 ORM 分离和挂袍整包复核

- [货架分离命令](remix-alignment.md#货架-orm-分通道)通过原输入与四份 BC7 对照。每组四件绘制、八张上传，重编码灰差 9.625，遮蔽、粗糙度、金属度组分别为 9.600、3.292、1.983。保留原版货架。node --test tests/runtime/*.test.cjs 通过 124 项，python -m unittest discover 分别在 tests/runtime 和 tests/resources 通过 21、31 项。
- scripts/prepare-c1-preview.ps1 -Run c1cloth16 -Pack robe01 装配的 runtime.zip 与 c1focus15 同摘要。scripts/check-c1-robe.ps1 -Run c1cloth16 -Variant enhanced 归档 c06f61d76d。上轮五组 measure-c1-robe.py 参数末尾追加 build/perf/install-c1cloth16/enhanced-robe_c06f61d76d，实机六机位共 12 图、退出 0，正面和右袖 P99 分别 130、146，和单件 cloth 一致。下一步复核该包四图、补充路线和无包回退。


### 2026-12-14 · 挂袍材质单变量与新组合候选

- scripts/check-c1-robe.ps1 -Run c1focus15 的 48492965d9、c82d19d9ec 排除烟雾，肩线和下摆仍暗。补俯仰角后，[五组实拍和回读命令](remix-alignment.md#挂袍肩线与下摆)共 60 图，均退出 0。原版右袖 P99 为 145，完整增强 224.17，单件 225，金属度归零 173.17，粗糙度再提高至 0.72 后为 146。node --test tests/runtime/c1-robe.test.cjs 通过 3 项。
- node scripts/c1-materials.cjs robe01 --tile hdr01 --surface soft-v1 --survivor bc5-v1 --robe cloth 生成 55 项，四图适用 31、31、37、49 项。核对 report.json 仅变更挂袍两个标量，50 张 DDS 逐字节相同。下一步用独立样板复核完整包、空包与 24 项地砖，保留旧样板证据。


### 2026-12-14 · 预览包兼容性、地砖与货架

- 以下隔离测试均用 -Run c1focus15。scripts/check-c1-audit.ps1 的 27ec6662e9 记录警报播放、淡出、停止，按预期拒绝脚本通关。scripts/check-dx11-profile.ps1 的 1da2b94bea 九组启动通过。scripts/check-c1-density.ps1 的 4eefc79f17 三次 24 实例恢复 338、368、345 点，残留 11、1、1，六贴花区域残留 1、0、0。scripts/check-c1-addon-cycle.ps1 五阶段数据源与摘要通过，node scripts/c1-stability.cjs build/perf/install-c1focus15 回读同阶段显存差 −3 MiB。非真实订阅，未作长期性能结论。
- scripts/check-c1-tile-route.ps1 -Stock 的 4cf4525bc8 无增强记录。node scripts/compare-c1-tile-route.cjs build/perf/install-c1focus15/tile_f9193a0b99 build/perf/install-c1focus15/tile_4cf4525bc8 生成 20 机位对照页。三处窄面仍有门框、围网或木板遮挡，不能按绘制日志判定全部可见。首轮 Node 118 项和 Python 运行时 21、资源 25 项通过。Python 首次缺 ispc_texcomp，按构建环境补入 build/tools/courtyard-codec 和 build/perf/hash-libs 后复跑。
- scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -DdsExpected props -PbrPackRoot 依次用 build/perf 下的 remix-props-m2-xy、remix-shelf-no-normal-m2-xy、remix-shelf-no-orm-m2-xy。python scripts/measure-remix-shelf.py ee81d1e6fe a89f0e1e0e c223507898 回读七个固定样本、四项实绘、8/7/7 张上传。左邻减暗带 9.583、9.358、−0.158。下一步在相同编码条件下拆分 ORM，不据此单独归因法线或金属度。


### 2026-12-14 · 庭院自动曝光和衣物原位切灯

- scripts/check-courtyard-reverse.ps1 -Run c1focus15 -Motion -Variant stock、soft 各 35 图。python scripts/measure-courtyard-motion.py fad2d81798 202bf3d9df 通过。两组各 30 对地面条带对齐，残差中位数 0.844、2.181，按水平纹理差归一的平均残差 0.252、0.257。近景骨料更清楚，正常步速的动态观感仍需复核。python tests/runtime/courtyard_motion_test.py 通过 6 项。
- scripts/check-visual.ps1 -Scene survivor_motion -SurvivorPackRoot 分别使用 build/perf/survivor-pbr-body-bc5-v1 和 build/perf/survivor-pbr-body-v1。python scripts/measure-survivor-motion.py 0e1c04ad94 4813a6235f 通过[八姿势对照](pbr-materials.md#衣物姿势与投射灯)。48 图，四件均绘制，撤灯最大平均灰差 0.296。开灯两包灰差依次 0.618、1.004、0.687、0.258。中间两件衣褶可辨，两侧照度较低。python tests/runtime/survivor_motion_test.py 通过 5 项。只改测试道具同步，未验证真实玩家连续运动。


### 2026-12-14 · c1focus15 同构建四图与补充路线

- scripts/check-c1-preview.ps1 -Run c1focus15 -Variant enhanced 和 stock 归档 ecb23f7692、861ae1670b，各 15 图、退出 0。scripts/compare-c1-preview.ps1 -Run c1focus15 -Enhanced ecb23f7692 -Stock 861ae1670b 生成 11 机位对照。商场扶梯左侧仍能辨认地砖缝，中心教学提示覆盖一部分地砖。node scripts/c1-stability.cjs 回读两目录，joint27 与 block size 16 各一条、模板成员各 44 条，缺失模板分别 6 与 13 条。未改变地图行为。
- scripts/check-c1-tile-route.ps1 -Run c1focus15 归档 f9193a0b99。node scripts/c1-preview-audit.cjs build/perf/c1-materials-survivor01 build/perf/install-c1focus15/enhanced-c1_ecb23f7692 build/perf/install-c1focus15/tile_f9193a0b99 回读通过。20 机位无漂移，41 项快验和 24 项地砖重合 10 项，55 项均有绘制，50 张 DDS。烟柱 ef57215a3f 六模块与样板逐一匹配。下一步补同路线空包与窄面目检，正常合作另验。


### 2026-12-14 · 双分辨率焦点与脚本错误检查

- scripts/check-dx11-menu.ps1 -Run c1focus15 -Height 1440 的 menu_76e8f8a61e 编辑 11 图和重启 4 图均通过。将 L4D2_CONTENT 指向隔离 Release 的 game/left4dead2，xmake test -v 通过 8 个程序共 124 项。键码覆盖不能证明实体手柄输入。
- 实机报错拼作 AN ERROR HAS OCCURED。四图、战役、稳定性、密集模型、烟柱和庭院检查补单 R 及编译报错。node --test tests/runtime/*.test.cjs 通过 113 项，含完整事件中插入三种报错的拒绝用例。重新读回三组烟柱通过。衣物 e9fc8ef81a 和 9828ae86f9 虽有 96 条正确姿势，首姿势撤灯灰差均超过 9，继续改为原位切灯。


### 2026-12-14 · c1focus15 菜单、烟柱与地砖

- xmake build -j 3 gameui 和 launcher_install 通过。scripts/prepare-c1-preview.ps1 -Run c1focus15 -Pack survivor01 回读 31 项，runtime.zip SHA-256 为 8C43349F884CB57704740D847F93A0E204A1D2E642D7F5AB37614C893F06F614。scripts/check-dx11-menu.ps1 -Run c1focus15 的 menu_c8a2c06309 通过编辑 11 图、重启 4 图。原生 VGUI 键码覆盖双向跳过禁用项、十字键、摇杆、确认和取消。未接实体手柄。node --test tests/runtime/*.test.cjs 通过 112 项。
- scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeOblique 依次使用原版、追加 -SmokeFade 24、再追加 -SmokeLegacy。早期侧视对照缺等待，旧包校验混入挂载前预读，弃用。修正后 python scripts/measure-smoke-occlusion.py ef57215a3f 408b1d848b 65996a5eac 复读 81 图，侧视截边峰值 123、32、47。挂载后六次读取均由旧包覆盖，源文件未变。候选仍有短平顶，继续跨场景和移动验证，不随预览启用。
- node scripts/c1-tile.cjs mask01 $py 复查原版反射遮罩，顶级 254 种值，乘染色后均值 0.038024，换用均值的均方根误差 0.012432。十级逐级记录，产物与 hdr01 相同。tests/resources/test_c1_tile_normal.py 通过 4 项，相关 Node 测试 26 项。未改渲染，下一步检查窄面和 GPU 过滤。
- 四件衣物早期样本 f34a96ef0f 画面静止，d087fffdf5 姿势回放错位，e7678cb43f、2271b9fde9 的 SetPose 被控制台分号拆断。四组均不采信。拆开动作与序列同步命令，补脚本报错、四项绘制和投射通道检查，需图像复验。


### 2026-12-14 · 密集模型和贴花复验

- scripts/check-c1-density.ps1 -Run c1smaa14 首轮 5afc01ec90 的初始模型区域恢复 362 点、残留 401 点，未通过。复查原图和 RGB 差值，蓝色队友轮廓移动进入测量区。第二轮 bd5436c727 因客户端不识别 sv_disable_glow_survivors 被拒。
- 仅在[隔离取景脚本](../tests/runtime/c1_density.txt)采样时将普通队友轮廓三色置零，结束后恢复默认值。保持判定阈值不变，重跑 8e3412ad24 通过。scripts/measure-c1-density.ps1 -Directory build/perf/install-c1smaa14/density_8e3412ad24 回读首次、酒店往返和重启的模型恢复点为 343、371、345，残留均 0。六处贴花分别恢复，区域残留 0、0、1。该测试覆盖 24 个实例，未验证单一高密度网格。下一步继续核对正常路线的角色动作和提示。

### 2026-12-14 · 集成版复测和旧 Mod

- [双分辨率命令](smaa.md#实机复验)复跑，六个 DLL 的 SHA-256 与 c1smaa14 解包文件逐一相符。720p 的 eff12dac78、d7a692e8df、823ec8da33 电线区差分为 16.718、10.945、10.814。1440p 的 aeed9cd15a、8f8c2a6038、2ffb9bf7d1 为 11.624、7.660、7.678。准星各保持 128 和 256 像素。归档 edges720.json、edges1440.json。
- scripts/check-visual.ps1 -Scene smaa_motion -Smaa 0、2 归档 9f96ede5cc、a2e615e6ae。每档 28 张，90° 至 102° 往返和 1280×720 → 1024×768 → 1280×720 通过。用 Pillow 转灰度，取 x=[270,995)、y=[40,560)，NumPy 计算同角度往返 11 对图像平均绝对差，最大 0.047/255。恢复尺寸与初始差 0.015、0.017。此项只测可重复性，没有连续运动闪烁或设备丢失结论。
- scripts/check-c1-addon-cycle.ps1 -Run c1smaa14 通过换序、酒店往返、停用与恢复，源 VPK 摘要未变。node scripts/c1-stability.cjs build/perf/install-c1smaa14 回读同阶段显存差 0 MiB。离线样例不代表真实订阅。

### 2026-12-14 · c1smaa14 同包四图和菜单

- scripts/check-c1-preview.ps1 -Run c1smaa14 -Variant enhanced、stock 分别归档 36b349f464、b32b8aa071。两次退出 0，各 15 图，Ultra 三遍。scripts/compare-c1-preview.ps1 -Run c1smaa14 -Enhanced 36b349f464 -Stock b32b8aa071 通过 11 个机位，node scripts/c1-stability.cjs 回读两目录。两组各有一次 joint27 和 block size 16 提示，模板成员警告各 44 条，人偶模板缺失分别 11、14 条。保留原行为。
- scripts/check-c1-tile-route.ps1 -Run c1smaa14 归档 c936399bf4。node scripts/c1-preview-audit.cjs build/perf/c1-materials-survivor01 build/perf/install-c1smaa14/enhanced-c1_36b349f464 build/perf/install-c1smaa14/tile_c936399bf4 通过。20 机位无漂移，41 + 24 − 10 = 55，50 张 DDS。空包无增强记录。仅覆盖候选清单。
- scripts/check-dx11-menu.ps1 -Run c1smaa14 -Height 1440 归档 menu_411c26ea49，编辑和重启共 15 图通过。node --test tests/runtime/*.test.cjs 通过 111 项。
- scripts/check-visual.ps1 -Scene smaa_motion -Smaa 0、2 的 1309acf638、95d0f51d90 均在第一步仍读到 90°，未到目标 91°。改等 0.15 秒再读，保持 0.01 容差。须复验 28 个样本和窗口往返。以上脚本不能代替 I2。

### 2026-12-14 · 原生 SMAA、配置和安全屋交接

- 使用上游 iryoku/smaa 71c806a，在 DX11 主视图（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_post.cpp`）合成后执行三遍。早期 High 样本 6c002647b1 只有 HUD，定位到 PostVS 输出 UV 在寄存器 1，而像素入口读寄存器 0。补齐 SV_Position 后重建。新增图像检查已拒绝旧坏图。
- 按[实机复验命令](smaa.md#实机复验)用同一组模块完成 6 次启动、18 张图。按关、High、Ultra 排列，720p 电线区水平二阶差分为 16.717、10.942、10.814，1440p 为 11.622、7.657、7.678。准星分别保持 128 和 256 像素，天空和路面均值跨档最大差 0.08。720p 原图复查电线和准星。两档差异随场景变化，静态指标不判定运动稳定。
- 随后合入菜单与[交接观测](build.md)，xmake build -j 3 launcher_install，设置 L4D2_CONTENT 为隔离游戏内容后 xmake test -v 通过 8 个程序、124 项。node --test tests/runtime/dx11-menu.test.cjs tests/runtime/c1-campaign-evidence.test.cjs 通过 13 项。scripts/prepare-c1-preview.ps1 -Run c1smaa14 -Pack survivor01 回读程序 ZIP 31 项，SHA-256 为 CAD971BDCE15C6817328EF98EE5BC03848E1F2FAF53B302028E859003A5EE202。此前静帧组与此 ZIP 的模块摘要不同。
- scripts/check-dx11-menu.ps1 -Run c1smaa14 归档 menu_135633cae4，两次启动 11+4 图。原抗锯齿行打开 DX11 设置，取消后保留 v1 211110，另存 v2 3001100，重启实读自定义关闭。scripts/check-dx11-profile.ps1 -Run c1smaa14 归档 profile_e2222eaf5e，九组启动均通过，包含损坏配置和临时单项覆盖，启动未改写文件。尚未验证手柄和正常战役。

### 2026-12-14 · 3.6 后处理排期

- 在[技术路线](roadmap.md)明确原生 DX11 复用边界、外部实现来源和逐项验收条件。C1 优先 SMAA，CAS、Deband 和 LUT 校准等四图对照后按需评估。
- 本次只修改文档，检查本地链接、锚点和 git diff --check。未构建、未运行客户端。下一步仍为 SMAA 关闭路径和三遍处理的同机位对照。

### 2026-12-14 · SMAA 方案交接

- 本次只交付文档。核对 DX9 多采样、DX11 单采样、后处理与设置来源。把 3.6 的 SMAA 1x 提前列入 C1 B3，保留 3.5 光照历史、3.7 全战役默认值与阶段 5 的边界。详见[方案](smaa.md)。
- 临时试验曾执行 xmake build -j 3 launcher_install 和 scripts/check-visual.ps1 -Scene smaa_edges -Quality 3 -Smaa 0、1、2。三轮退出 0，菜单测试人工停止。源码及测试改动已撤回，当前主线不能直接运行这些新参数。[试验归档](smaa.md#实机复验)仅供复查。文档检查包括本地链接、锚点和 git diff --check。

### 2026-12-14 · 同构建覆盖复核

- scripts/check-c1-tile-route.ps1 -Run c1preview11 首次 4e6f0e5ac2 因中庭开局时序造成机位漂移被拒。仅延长等待，保持机位和阈值，重跑 a2f7f8912b 通过 20 个机位。node scripts/c1-preview-audit.cjs build/perf/c1-materials-survivor01 build/perf/install-c1preview11/enhanced-c1_275221180f build/perf/install-c1preview11/tile_a2f7f8912b 回读 41 + 24 − 10 = 55，归档 coverage-55.json。实绘不代表逐面画质通过。
- 引擎增量回归为渲染 50/50、运行时 34/34、资源 Python 24/24 和烟火 4/4。未签收正常通关，下一步按 R 入口从酒店验证交接、关警报、加油和撤离。

### 2026-12-14 · 烟柱截边对照

- scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 用 -ParticleTrace 和 -SmokeFade 12、24 各跑一次，scripts/measure-smoke-occlusion.py d09ae07108 8c54bbbbb1 e3a6934756 复核 54 图。原材质关闭深度淡化，最大单行跳变像素为 216、94、11。选 24 作后续候选，仅验证独立包，未改默认渲染或预览包。需继续检查转身、其他场景及同名 Mod。

### 2026-12-14 · 合作存读负对照

- scripts/check-c2-save-rejection.ps1 -Run c1menu12 归档 saveprobe_92ef30a71d。显式 -maxplayers 1 后服务端仍为 18，sv_cheats 0，原生拒绝 save 与 load，存档目录清单与摘要未变。未验证 .sav 真实读回，不改槽位和玩法。下一步核对正常过图的状态交接。

### 2026-12-14 · A1 道具取舍

- python scripts/remix-prop-audit.py 核对 12 项来源并分组复读四份归档。替换两件睡袋会丢失细褶，货架暗带与烟灰缸偏绿未随原主色恢复消失。55 项候选继续排除这四项，后续独立检查反射和粗糙度。没有重跑这些旧场景。

### 2026-12-14 · 高级视频菜单

- scripts/check-dx11-menu.ps1 -Run c1menu12 生成 menu_9fc175d16c。编辑轮 9 图、重启轮 4 图。实测高档进入，恢复默认并切中档后取消，重开仍为高档。极高档关闭 PBR 后 IBL 和 SSR 联动关闭，保存并重启读回 300110。已复核 1280×720 自定义截图。
- Play-C1.cmd 新增 S，按本地设置启动。E、B、R 仍固定档 3。当前菜单保存后均需重启，尚未验手柄和其他分辨率。xmake run render_tests、runtime_tests 分别通过 50、34 项。

### 2026-12-14 · 四图衣物和地砖组合预览

- node scripts/c1-materials.cjs survivor01 --tile hdr01 --surface soft-v1 --survivor bc5-v1 制作 55 项包，清单 dd1762fb…，scripts/prepare-c1-preview.ps1 -Run c1preview11 -Pack survivor01 装配隔离 ZIP 221e0e9e…，仅含 31 项程序。scripts/check-c1-preview.ps1 增强 275221180f、空包 a784741a8d 各 15 图，均为 DX11 档 3，scripts/compare-c1-preview.ps1 输出 11 组同机位，node scripts/c1-stability.cjs 双归档检查通过。
- 增强实绘原 27 项、地砖 10 项、衣物 4 项。剩余 14 项地砖需在此版另跑双图路线。空包无增强绑定及 DDS 上传。四图脚本未验正常通关。

### 2026-12-14 · DX11 本地设置与启动优先级

- scripts/check-dx11-profile.ps1 -Run c1profile10 在 profile_3312292a94 以不同于程序目录的工作目录启动五次。首次 Present 对照默认、已保存、自定义单项、显式预设和非法依赖，全部符合预期，未改写配置。xmake run render_tests 50/50，包含非法记录、命令行优先级和原子替换。菜单另验。

### 2026-12-14 · 烟火动态遮挡

- scripts/check-visual.ps1 -Scene smoke_occlusion 分别用 -Quality 3 和 -Quality 0 -Dx9 取得 57c6b9c9e5 与 bee288b4be，各 18 帧。scripts/measure-smoke-occlusion.py 复读，DX11 热色区域在遮挡时为 0，移开后 95.6%，返回后为 0。手动 DX9 对照同趋势。两组天花板处均有水平截边，需查烟柱本身的深度淡化。

### 2026-12-14 · 复核地砖实绘

- scripts/check-c1-tile-route.ps1 -Run c1preview07 的 16fa059627 和 dce9c642c2 各 20 图，商场 6 项、中庭 18 项实绘，补齐固定视角只绑定的 14 项。node --test tests/runtime/c1-tile-route.test.cjs 通过 2/2。后者修正警报室与升降梯取景。仍需正常游玩和反射遮罩复查，未逐面验收。

### 2026-12-14 · 正常合作战役取证

- Release 不开放 net_showevents 和 con_logfile。显式本地审计复用服务端事件并保留原 console.log。scripts/check-c1-audit.ps1 -Run c1audit09 的 audit_e56e798847 记录开作弊、报警播放 441、按钮 152 引发淡出 501、停声 534。正式检查拒绝此脚本，负例通过。node --test tests/runtime/c1-campaign-evidence.test.cjs 通过 8 项。
- 预览启动器新增 R，须从酒店实际通关后复核日志。负例没有覆盖正常安全屋、加油与撤离。

### 2026-12-14 · 衣物 BC5 回读

- scripts/check-visual.ps1 -Scene street_lighting -Quality 3 -SurvivorPackRoot build/perf/survivor-pbr-body-bc5-v1 返回 0，归档 f67d33cc9f。按 [BC5 复读命令](pbr-materials.md)核对 4 张 2048²、48 级，四件实绘，普通和手电均用法线。未开启蒙皮 IBL，动作高光待复核。

### 2026-12-14 · 普通蒙皮衣物样板

- 用 scripts/check-visual.ps1 -Scene street_lighting -Quality 3 对照原版 74df805af0 与 -SurvivorPackRoot build/perf/survivor-pbr-body-v1 的 660b4df9f1，各 5 图。node scripts/survivor-pbr.cjs --check 对增强日志复核 4/4，含普通和手电绘制。复用原主色、粗糙度 0.72，无局部探针时关闭 IBL。头部、伤口、烧灼和多实例仍走专用路径。
- node --test tests/runtime/survivor-pbr.test.cjs 通过 3/3，xmake run render_tests 和 runtime_tests 分别通过 47/47、34/34。四图 preview07 的增强 0f824f5f86 与空包 8be9db0619 各 15 图，未合并衣物。下一步独立核对 BC5、运动和近景，尚未验收正常战役。

> 历史记录只说明当时的结果。旧双入口和全量重制方案已被替代。以[单入口 ZIP](architecture.md#压缩包里有什么)、[自制分级](visual-upgrade.md#高清资源选材)和[下一步](#下一步)为准。

### 2026-12-14 · 商场与中庭按地图匹配 SSBump

- **接入**　仅接受单层、不透明、原版主色、独立 BC5、原 DXT5 自阴影及法线 alpha 反射遮罩的受支持包。按 BSP Patch、底层 VMT、主色、SSBump、LDR 和 HDR 探针核对六份来源。低档旧材质可能只留下贴图名，加载时补读原 SSBump，不在运行时转换。保留原方向光权重和遮罩，探针使用本图路径。
- **验证**　`xmake build -j 2 launcher_install`、`xmake build -j 2 render_tests`、`xmake run render_tests` 44/44。独立组 ce71f026 的 24 个 Patch 全部匹配，实绘 10 个。`./scripts/prepare-c1-preview.ps1 -Run c1preview07 -Pack tile-soft01`、`./scripts/check-c1-preview.ps1 -Run c1preview07 -Variant enhanced`，0f824f5f86 四图 15 张，上传 46，绑定 51，绘制 37，未入镜的 14 个变体不算画面通过。商场和中庭各有一个关键变体具备 BC5 和本图 IBL。后续补更多机位、同版空包及自然路线。

### 2026-12-14 · 庭院主色降锐与多实例跨图

- **庭院**　用 `./scripts/check-courtyard-reverse.ps1 -Turn -Variant` 分别采集 plain、flat、tail 和 soft。第二份 soft 添加 `-SoftRun soft-v2 -Run c1persist06`，沿用相同模块。`python scripts/measure-courtyard-turn.py --bands 2ae53e6396 f28781d412 a38f65ccb5 fd0550c8d8 27dee6b57e 2df1557037` 及尾项改为 95b75093b6 均通过。soft-v1 近景相邻亮度差 6.806 降至 3.562，普通视距基本不变。v2 降至 1.920，骨料轮廓偏软，保留为对照。两者都只离线制作。
- **多实例**　`./scripts/package-runtime.ps1 -Run c3dense1 -PrepareGame` 后运行 `./scripts/check-c1-density.ps1 -Run c3dense1`。先修正脚本参数和贴花间距，再用 `./scripts/measure-c1-density.ps1 -Directory build/perf/install-c3dense1/density_40d3a81c01` 复读。两进程退出 0，15 张截图，三次检查均生成 24 个购物车并清场，6 处贴花逐枚核对后清零。显存 225/240/223 MiB，不能判断长期泄漏。详见[容量专项](mod-stability.md)。

### 2026-12-14 · C1 同构建对照与转身复测

- **本机入口**　build/perf/install-c1preview06/Play-C1.cmd。按[四图对照步骤](build.md)运行 stock、compare-c1-preview 和 c1-stability。增强 abfdffcf0d 与空包 4c981334c0 的 ZIP 均为 3c4eb348…，两次退出 0，各 15 张截图，11 个固定机位位姿吻合。已核对本地 Compare 页两侧文件、前后切换和滑块。空包无 PBR 绑定，两组均无 Sprite_DX9 跳绘，仍保留人偶模板与 joint27 诊断。
- **庭院**　`./scripts/check-courtyard-reverse.ps1 -Turn -Variant stock` 与 full，随后 `python scripts/measure-courtyard-turn.py 2ae53e6396 f28781d412`。弃用偏移的 bb7ae8005d，原版补跑关闭鼠标输入。两组各 42 张，15 对重复角度，浓雾中两种灯光状态的异常血迹像素均降为 0。近景相邻像素亮度差约为原版 5.45 倍，需要复核过锐和动态稳定性。这里使用单场景包，不能把结果直接外推至每张地图。
- **下一项**　收敛近景纹理，核对商场和中庭专用材质。正常合作战役需独立记录三次安全屋交接、报警与关闭、加油和撤离，尚未打 v0.3.0 标签。

### 2026-12-14 · 街道和商场发光精灵、浓雾贴花

- **修复**　DX11 接入原生 Sprite_DX9 加法混合与光晕。TransAdd 读场景深度，Glow 和 WorldGlow 使用客户端可见性。保留 HDR 比例和原顶点颜色选择。DecalModulate 独立计算雾中渐隐，未更改 Spritecard 的 MOD2X。没有扩展到双遍动画等其他旧模式。
- **构建**　`xmake build -j 2 launcher_install` 后构建和运行 render_tests、runtime_tests，分别 43/43、34/34。`node --test --test-concurrency=1 tests/runtime/*.test.cjs` 73/73，`python -B -m unittest discover -s tests/resources -p 'test_*.py'` 16/16。布局 31 项。战役检查器拒绝 9aa7ba494d 的快验日志，尚无自然通关记录。
- **实机**　`./scripts/prepare-c1-preview.ps1 -Run c1preview06 -Pack hall-v1` 后执行 `./scripts/check-c1-preview.ps1 -Run c1preview06 -Variant enhanced`，abfdffcf0d 四图 15 张、45 DDS、27 项均绘制，退出 0。街道和商场分别记录 glow_test02、light_glow03，未再报告跳绘。新增扶梯镜头确认能看到大厅。`./scripts/package-runtime.ps1 -Run c1persist06 -PrepareGame` 生成相同 ZIP 3c4eb348…，`./scripts/check-installed-runtime.ps1 -Run c1persist06 -Persistence` 两进程均退出 0，覆盖升级后 EMS 和配置可读。
- **待验**　商场 carpet002 缺少匹配通道，保留原版。四图快验未证明灯光绝对强度、烟雾遮挡、近景锐度及实际战役可通关。多人合作不绕过引擎原生存取档限制。

### 2026-12-14 · 四图本地包和撤包对照

- **资源**　隔离开发树补入商场和中庭的 12 份原始数据，逐份核对 SHA-256。`node scripts/c1-materials.cjs hall-v1` 重建 27 项、45 DDS，清单 d2658f80…，去除街道专属探针。四图去重 301 个世界根材质，商场和中庭直接引用增强的面为 366/9549、217/4325，不能推算屏幕覆盖率。两款睡袋、货架和烟灰缸保留原版。
- **快验**　`./scripts/prepare-c1-preview.ps1 -Run c1preview03 -Pack v2`，随后 `./scripts/check-c1-preview.ps1 -Run c1preview03 -Variant enhanced` 与 stock。相同 ZIP 26490552…，归档 7169f50022 和 231344c565 均四图、14 图、退出 0。首次后台检查误把 ShaderAPI 当路径，改用具名参数后对两个归档重验通过。增强上传 45，绑定和绘制 27/27，空包无绑定或上传。挂袍有烟雾遮挡，商场第二镜头贴墙，另加广角。街道 Sprite_DX9 跳绘尚待修复。
- **兼容**　`node scripts/check-c1-sources.cjs "build/perf/install-c1preview03/Game Root"` 与[三份换图记录](official-compatibility.md)核对模板、NAV、退出及显存。IVP 小块池首次扩容不等于内存耗尽。未覆盖高密度长测和真实存档，脚本换图不算战役通关。

### 2026-12-14 · C1 旧 Mod 同局换序

- 使用雾修复前的独立样板，运行 `./scripts/package-runtime.ps1 -Run c1swap1 -PrepareGame`、`./scripts/check-c1-addon-cycle.ps1 -Run c1swap1` 和 `node --test tests/runtime/c1-addon-evidence.test.cjs`。六次加载、五次固定机位、五段各两次 VPK 读取，退出 0。换序与酒店往返均为 a6094c9b，停用回到 ba497290，重开恢复 22f2a58a。只覆盖本地样例，未连 Steam，尚缺真实存档和高密度跨图验收。

### 2026-12-14 · C1 反向投射光与雾

- **实机**　修复前执行 `./scripts/check-courtyard-reverse.ps1 -Variant full` 及 stock、flat、constant。四组退出 0，使用 `scripts/measure-courtyard-reverse.py --matrix 0160b52db4 173297ee32 8046f24433 500fbf88d1` 对照。东西与手电撤灯均无残留，运动采样间距有差异，不能排除帧间闪烁。
- **修复**　旧世界和模型投射光与 PBR 共用雾透射计算，保留基础雾色。执行 `xmake build -j 2` 构建 shaderapidx11、launcher_install、render_tests、runtime_tests，随后 `xmake run render_tests` 43/43、`xmake run runtime_tests` 34/34。`node scripts/check-runtime-layout.cjs release` 核对 31 项。需在新构建复跑，尚未冻结默认画质。

### 2026-12-14 · C1 四图快速验收

- **范围**　以 cc2032c 的隔离 Release 执行 `./scripts/package-runtime.ps1 -Run c1quick01 -PrepareGame`，从本机游戏只读复制 left4dead2/maps 与 update/maps 中 c1m3_mall 和 c1m4_atrium 的 12 份地图、导航、更新及排除清单文件到隔离样板对应目录，逐份核对 SHA-256。未写 Steam 目录。
- **选材**　样板的 enhanced/packs/local 取自 m2-xy 两组和庭院 bc4-half。保留原版两种睡袋、金属货架及烟灰缸，其他 18 项主色替换、8 项原版主色复用和 1 项庭院候选共用 45 份 DDS。只在本机使用，未进入程序 ZIP。
- **结果**　在样板的 Game Root 目录下以 `-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript c1quick.txt -condebug -perfbackground -dx11stats -dx11quality 3 -tracevpk materials\concrete\concrete_floor_02.vtf +sv_lan 1` 运行[场景脚本](../tests/runtime/c1quick.txt)（复制到隔离 left4dead2/testscripts）。四次 Map 与结束标记齐全，三次 changelevel、12 张截图、退出码 0。用 `node scripts/remix-evidence.cjs` 复读包和 c1-console.log，27 项绑定、24 项绘制，电梯零件、木墙和挂袍只见绑定。计数为全局去重，不代表每张图的覆盖率。样板根目录 Play-C1.cmd 供手动选关，实测选项 3 直接加载商场。
- **未验项**　街道出现 joint27 骨骼警告，商场出现人偶模板查找失败，需对照原版。自动脚本关闭 Director 并使用自由视角，未验证安全屋自然过关、商场警报、中庭加油和撤离。下一步按[并行计划](visual-upgrade.md#c1-预览版并行计划)补齐正常路线与画质，未打 v0.3.0 标签。

### 2026-12-14 · M1～M6 并行集成

- **M1**　接手时 main 干净，基线 bb4fabe。首次构建发现清单测试未限定命名空间，且运行时把 crc32: 和八位数字的总长误算为 13。1066bca 修复两处并增加末位非十六进制对照。
- **M2、M4**　8ec6a3d、1927e57、4c3c75a、aafed10 接入原版主色、按图重置探针和可追溯的离线法线转换。仅允许模型 HDR 子块覆盖三个反射系数，避免误用有纹理或代理覆盖的原材质。运行 `./scripts/check-visual.ps1 -Scene remix_batch`，分别无包、加 `-PbrPackRoot build/perf/remix-batch-m2-xy -DdsExpected roughness`、加同目录下的 stock 和 `-DdsExpected original`。每组 11 图，三个 hashes.csv 一致。用 `node scripts/remix-evidence.cjs` 复读两组上传与绘制，见[双图画面对照](remix-alignment.md#双图画面对照)。刷纹混凝土已在街道命中 c-768_3511_160 和 c-3466_2140_169 等局部探针，部分面仍为 none。30 项绘制不代表全部画质通过。
- **M3**　b73b7a8 修复 DX11 DecalModulate 缺少顶点格式导致批处理跳过贴花，补齐客户端投射灯衰减距离。运行 `./scripts/check-visual.ps1 -Scene courtyard_light` 的[四组对照](courtyard-surface.md#庭院投射侧光和贴花)，再用 `scripts/measure-courtyard-light.py --require-effects 9e8e21a56d d04171ff43 ed969362a8 92a20de77b` 复读。完整组贴花由修复前 0 个可逆像素升为 18,873 个，清除后无差值达 12 的残留。每组均采到 32 个不同横移位置。单向侧光未分辨法线与粗糙度优劣。衰减初始化为双后端共用，未单跑 DX9，位移面、高密度贴花和局部闪烁仍需另验。
- **M4 复查**　976467a 的[四道具组](remix-alignment.md#四项道具主色对照)仅切换主色。两组均绘制 4 项。原主色保留更多睡袋褶皱，降低烟灰缸亮度，货架的三角明暗分界仍在。
- **M5**　c5588de 在更换挂载前验证清单。隔离 Patch 组 c83c29ffd7 通过，单换额外 VTF 的 be00a51e62 从 2f8c6122 变为 46c6442a 并拒绝旧包。执行 `./scripts/check-addon-refresh.ps1 -Run m5ext1 -Extended`，10 段顺序与元数据通过，五次异常刷新保持两包，源 VPK 摘要不变。仅为离线样例。
- **M6**　0f8e31d 修复 EMS 边界读取、超长文件句柄及写入路径。执行 `xmake build -j 2 launcher_install`，用[装配命令](runtime-paths.md#zip-装配与验收)运行 m6final1、m6zh1。入口缺失 engine、client 和完整时分别返回 126、126、0。早期 m6ems1 在 Windows PowerShell 5.1 未取到退出码，后续缓存进程句柄。`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check-installed-runtime.ps1 -Run m6zh1 -Persistence` 街道和酒店进程均返回 0，各观察到 30 个模块。存档只验证占位文件保留，未验证实际存取。
- **最终集成**　Release x64 串行执行 `xmake build -j 2` 的 game_runtime、launcher_install、render_tests、runtime_tests 目标及 `xmake run render_tests`、`xmake run runtime_tests`，43/43、34/34 通过。仍有 C4005 宏重定义警告。`node --test --test-concurrency=1 tests/runtime/*.test.cjs` 55/55，按[离线环境](remix-alignment.md)运行 `& $py -B -m unittest discover -s tests/resources -p 'test_*.py'` 16/16。`node scripts/check-runtime-layout.cjs release` 核对 31 项。用 `./scripts/package-runtime.ps1 -Run m16integrated -PrepareGame -ChineseRoot -LegacyRoot <原版只读根>` 重新装配，`./scripts/check-install-entry.ps1 -Run m16integrated` 与 `./scripts/check-installed-runtime.ps1 -Run m16integrated -Persistence` 通过。ZIP 仅作隔离样板，未包含本地材质和旧 DLL。
- **下一步**　先按上方验收条件解决庭院和酒店局部问题，未向 Steam 安装写入，未发布 ZIP。

### 2026-12-13 · 庭院对照、RTX 实机、启动路径与动态网格

- **3.1～3.2**　扩展材质显式纹理依赖摘要，保留旧五项顺序。按[庭院步骤](courtyard-surface.md#运动与同会话重载)完成五组固定视角盲评、去法线和常量粗糙度对照、两条各 32 点原版与增强运动、缩放、跨图和同会话清单撤下恢复。[真实 RTX 三图](remix-alignment.md#刷纹混凝土实机对照)通过直接绑定、撤包及末通道损坏后切换到 base 的实机检查。_10 没有探针，尚未验收完整光照。
- **4.1～4.2**　EXE 和 launcher 共用宽字符根目录解析，检查模块导入来源。DX11 动态顶点预算按写入布局计算，换图小预算与正常预算分别核对边界。尚未在真实重包上复现密集贴花问题，隔离目录仍按开发布局装配。
- **集成**　依次运行 `xmake build -j 2 render_tests`、`xmake run render_tests`、`xmake build -j 2 runtime_tests`、`xmake run runtime_tests`。Release 分别 37、29 项通过。编译仍有 C4005 宏重定义警告。`node --test --test-concurrency=1 tests/runtime/*.test.cjs` 41 项通过。`node scripts/check-runtime-layout.cjs` 核对 31 个 PE，共 38,790,912 字节。`./scripts/check-visual.ps1 -Scene street_lighting -Quality 3` 的 5fe9aeea43 五图未复现草片穿墙和衣服镜面白斑，未改原版 GPU 等级。

### 2026-12-13 · 街道植被与角色光照

- 修复透视半透明 UnlitGeneric 草片缺少深度测试、普通模型未绑定高光遮罩仍发亮的问题。新增 [street_lighting 场景与复验方法](dx11-acceptance.md#街道植被与角色光照)。
- 依次运行 `xmake build -j 2 render_tests`、`xmake run render_tests`、`xmake build -j 2 runtime_tests`、`xmake run runtime_tests`，Release 34 项渲染、26 项运行时测试通过。运行 `pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 0`，另加 -Dx9 对照，五张截图均已人工复核。原版低档下两处现象消失。未验证高档和特殊 Mod，感染者残骸未纳入本次角色判断。

### 2026-12-13 · RTX 全量数据对齐

- 在固定版本 723bfb0 上运行 `python scripts/remix-hashes.py --all`，核对五组原版 VPK，79 个纹理哈希和 7 个水面逻辑名均唯一命中。111 份 DDS 对应 136 条引用，文件内容及布局校验通过。`python tests/resources/test_remix_hashes.py` 通过 5 项。
- [移植清单](remix-alignment.md)记录直接引用、图层和原始参数。尚未合成 USD，5 个网格及 18 个灯光只清点定义，未建立 Source 实体映射。先验证 _10 的实际绘制，庭院 _02 继续独立处理。

### 2026-12-13 · RTX 原版纹理反查

- **变更与验证**　运行 `python scripts/remix-hashes.py`，按[反查流程](courtyard-surface.md#原版哈希反查)确认 29 个哈希均唯一命中。另用 world-pbr.cjs 读取 VMT 与地图，酒店直接引用 _10，街道同时引用 _02 和 _10，均无这两项的内嵌覆盖。
- **导入**　`node scripts/import-pbr.cjs build/perf/usd-fixture-723bfb0/floor10.json floor10-723bfb0` 导入 _10，依赖摘要 27e2df72，三张 DDS 输出 SHA-256 与输入一致。未挂载、未进行实机验收。下一步在 _10 实际可见处核对命中、法线方向和粗糙度，禁止按名称把它套到 _02。

### 2026-12-13 · 原生 DDS 首包与庭院同源对照

- **变更**　补全中断的清单与纹理加载，复用 CTexture 管理压缩块和设备恢复。限定二维 DDS，逐级校验，主色按 sRGB，参数按线性。清单先查 local 再查 base。修复实机发现的 CRC32 终值缺失，庭院原版摘要与制作端均为 ba497290。新增[受限 USDA 导入](pbr-materials.md#受限-usda-离线导入)、[庭院实机流程](courtyard-surface.md#独立-dds-对照)和[多包与模型配套诊断](mod-stability.md)。
- **验证**　Windows x64 Release，执行 `xmake build -j 2 render_tests`、`xmake run render_tests`、`xmake build -j 3 runtime_tests`、`xmake run runtime_tests`，分别通过 34、26 项。`node --test tests/runtime/*.test.cjs` 通过 32 项。WARP 检查 BC4、BC5、法线方向、ORM/常量、BC7 sRGB 与线性采样及 2×2、1×1 尾级。以两张类型明确的 BC7 测试纹理分别验证，单个 typeless 资源同时建立两种视图的试验曾触发访问异常，该组合未通过。
- **素材**　`node scripts/import-pbr.cjs build/perf/usd-fixture-723bfb0/audit.json world-723bfb0` 盘点 RTX 世界层 18 项、49 次 DDS 引用、35 份不同内容。12 项可继续核对。刷纹混凝土三张 2K DDS 已做虚拟目标导入，未确定与庭院对应。庭院使用已有原版 AI 母图的 sample-v1，未新生成图片或更改 Steam 安装。
- **实机**　[庭院记录](dx11-acceptance.md#独立-dds-同源对照)列出同构建证据。Patch 引用原版内容 2bb20b92a7 命中，单改包含文件 6e51428769 两次 source_mismatch，显式关闭 de548ef783 未查包，原生声明 8222fb02ba 保留 RGB 法线和 ORM。均退出 0。卸包后重启补拍 27ce99192c，三个区域恢复原版。不同进程的样例不能证明同会话更新或真实 Workshop。
- **4.1 / 4.2**　按[来源与回退复测](courtyard-surface.md#来源与回退复测)执行冲突场景。66847002dc 接受两包，分别拒绝缺失和截断包，workshop/123.vpk 的单图覆盖优先于 manual.vpk 和原版，独立包因失配停用。源文件前后哈希相同。双端模型 681/2048、声音 19090/20000，停用音频时首错对应文件实际可打开。隔离样例不代表真实订阅。
- **阻塞与通过条件**　高并发编译时 VTF 试跑 da3822680c 首机位为零，结束标记后退出 -1073740791，未取得新转储。该次作废，完整装配后串行复测 6c3724323f 正常，原因未定位。已加固定机位检查。继续以近景和移动盲评为推广条件，截图运行不作为性能基准。

### 2026-12-13 · 统一原生材质加载和离线制作边界

- **变更**　确定保留 VMT/VTF，3.1 计划在现有材质与纹理系统中接入 DDS 和 KeyValues。USD 限于离线输入。区分现有 VPK 试包与独立增强成品，清理未采用的素材调研和相关链接。
- **验证**　核对现有 PBR 初始化、纹理格式与试包脚本。执行 `node build/perf/verify-roadmap-docs.cjs`、`git -c core.safecrlf=false diff --check`，另查未跟踪文档、旧引用和表格。检查通过。仅修改文档，未构建或启动游戏。
- **通过条件**　同一庭院表面能按有效来源选中成品，换肤或依赖失配后保留当前材质。分别验证通道解码、实际 mip 和卸载恢复。

### 2026-12-13 · 庭院逐层验证与 RTX Remix 核对

[参考代码与资产](courtyard-surface.md#rtx-remix-参考分析)仅静态核对。DX11 单层世界新增线性 Detail mode 0，PBR 复用该调制。按[复现命令](courtyard-surface.md#隔离复现)从同一 2K 主色生成 detail/full 两包，原版、主色、Detail、完整四组均退出 0。完整组前两次因遮挡排除，使用 de305e6a1c。3 档普通 delta1 相对原版依次 100%、97.4%、140.1%、137.6%，完整组均值 99%、delta4 131.3%、切换手电 delta1 137.7%、近景 delta1 268.6% 触发复核。自然曝光两组各 32 帧，正常设置下原版和增强主色实际顶级为 256 和 1024，插值不完全同步。不能据此判定无闪烁。试样的高度、法线和粗糙度由亮度估计，尚未通过美术验收。

Release 依次执行 xmake build -j 8 加 shaderapidx11、stdshader_dx9、render_tests、game_runtime，xmake run render_tests 通过 27/27。node --test tests/runtime/ai-floor-surface.test.cjs tests/runtime/ai-floor-export.test.cjs tests/runtime/concrete-vtf.test.cjs tests/runtime/world-pbr.test.cjs 通过 16/16。对照入口 build/perf/courtyard-surface.html。未验证其他混合模式、所有地图或 RTX 项目实机。

### 2026-12-13 · 确认分档和原版 AI 分块增强

默认 2K，按用途选 1K 或 4K。按[离线流程](visual-upgrade.md#原版贴图的离线-ai-增强)从原版 512² 提取四块 256²，模型逐块输出 1254²，合图 2508²。首轮从 build/perf/ai-floor/slabs.png 以 stock 模式导出 slabs-2k、slabs-1k，随后用 split 和 join 复核合图 SHA-256 完全一致。node --test tests/runtime/ai-floor-export.test.cjs tests/runtime/concrete-vtf.test.cjs tests/runtime/world-pbr.test.cjs 通过 12/12。

两次隔离 DX11 画质 0 退出 0，日志确认 2048²、1024²。./scripts/measure-courtyard.ps1 97051cc97d 分别配 0b5041dcc7、56ee0e77e8。按 2K、1K 排列，普通 delta1 为原版 97.4%、97.5%，手电 97.3%、97.4%，近景 271.9%、140.4%。对照页 build/perf/ai-slabs-compare.html。2K 近景 delta4 达 160%，需复核过锐与运动稳定性。两档仅为本地试包，未做有效 4K 母版、压缩或自然曝光移动验收，未替换正式资源。

### 2026-12-13 · 仅本机的模型增强试样

从原版 512² 地面提取主色，图像模型重建为 1254²，缩至 1024²。用 ./scripts/check-visual.ps1 -Scene pbr_world -Quality 0 -ReferenceRoot build/perf/ai-floor/mount 和同目录 mount2 实测，均退出 0。./scripts/measure-courtyard.ps1 97051cc97d 分别配 e08843d4b1、e9b911f602。相同 1K 顶层，全链重算与保留原版 512² 以下（含 512²）各级相比，普通 delta1 为原版 68.5% 与 97.6%，近景 150.1% 与 149.3%，手电 68.8% 与 97.9%。后一组仅通过固定曝光静帧初筛，近景略暗。对照页 build/perf/ai-floor-compare.html。只作实验，不纳入自制成品。未测同源 2K、自然曝光、移动时颗粒跳变与闪烁，不据此确定生产档位。

### 2026-12-13 · 庭院原版画质下限

以 DX11 画质 0 的原版 97051cc97d 为基准，程序生成的 4K 主色 7be678bb45 在普通视角和切换手电后的 delta1 均为原版 41%，仅留作工程夹具。复拍原版 af76dfe585，用 measure-courtyard.ps1（`../scripts/measure-courtyard.ps1`） 核对 12 项比值，四舍五入后为 0.999～1.001。跨后端负例被拒绝。

### 2026-12-13 · 自制混凝土实机对照、路径清单和首错来源

- **3.1**　按[离线步骤](visual-upgrade.md#自制混凝土三档对照)运行 node scripts/concrete-master.cjs、concrete-vtf.cjs、world-pbr.cjs --concrete 和 verify-concrete.cjs。母版 SHA-256 为 c70c2e1552fe331dc7b728fc375b20c5f6ba97abe57870d2d411603cbc63af2a。三档六包回读通过。node --test tests/runtime/*.test.cjs 通过 14 项，含缺 mip、摘要错、UV 错和同名冲突。
- **构建**　Release x64 用 xmake build -j 6 分别构建 game_runtime、runtime_tests、render_tests。修复预缓存诊断缓冲区常量未声明后通过。运行 Release 目录的 runtime_tests.exe、render_tests.exe，分别通过 25、26 项。原有 Windows 宏重定义警告仍在。
- **3.2**　首次 4K 实际只申请 2048，场景命令 mat_picmip 不可用。改用[单纹理测试参数](dx11-acceptance.md#自制三档与恢复)，不改默认设置。首次直接替换还导致板块放大，按原图尺寸补偿 UV 并只对单层世界 PBR 放行正向轴对齐缩放。早期错比例截图作废。按该节命令运行 pbr_world 与 -PrecacheTrace，全部退出 0。首尾原版均为 512，三档分别为 1024、2048、4096，重载尺寸一致。仅 PBR 组命中庭院 IBL。部分镜头被感染者遮挡，隔离脚本增加清场并补拍三档近景。
- **本机证据**　运行 `node scripts/compare-courtyard.cjs 4ef4527357 38e1c8b850 8202024dd8 a43dc4e811 90afd39414 1b3ff2b03e 26368b5d01 e6f6da70d1` 生成 build/perf/courtyard.html。1280×720 固定曝光下普通镜头三档接近，贴地时 1K 偏糊，4K 比 2K 的细骨料更清楚，保留 4K 候选。近景仅补拍 PBR。新图表面磨损和裂纹偏少，尚不能认定整体优于原版。
- **4.1**　对照 runtime-layout.json 和当前隔离 bin，31 个文件长度与 Get-FileHash SHA-256 匹配。三项路径测试通过。未切换入口，未覆盖 Steam。
- **4.2**　运行 `./scripts/check-visual.ps1 -Scene pbr_world -PrecacheTrace -NoSoundPrecache`，222db778da 退出 0。客户端声音表一次 load_null，lookup_source=loose，Test-Path 确认 sound/player/footsteps/survivor/walk/concrete1.wav 存在。正常场景双端模型 681/2048、声音 19090/20000，未改容量。
- **未验证与下一步**　未验证正式匹配、跨图覆盖、真实订阅、联机和性能。按[下一步](#下一步)先补同源法线与移动镜头，区分材质细节和光照贡献。

### 2026-12-13 · 4K 母版与三档验收

- **变更**　将母版、导出、打包、路径、首错、独立复核和集成拆成七项。庭院首轮直接对比三档，替代先试两档再决定是否制作 4K 的安排。
- **验证**　运行 git status --short --branch、git log -3 --oneline 和 rg 核对现状，运行 node build/perf/verify-roadmap-docs.cjs 与 git -c core.safecrlf=false diff --check，检查链接、锚点和格式。
- **未验证项**　本轮调整计划，未生成资产、构建或运行游戏。首次合流需确认三档来自同一母版，六包通过回读校验。

### 2026-12-13 · 首轮并行分工

- **变更**　核对资产、装配、预缓存三条路径，明确[分工与交接](#下一步)。现有 4×4 测试贴图不能代替分级资产，当前装配仍使用两处 bin，预缓存请求名不能证明最终包来源。
- **核对**　运行 git status --short --branch、git log -3 --oneline、git diff --stat 和 rg，检查现有脚本、场景和测试。用 node build/perf/verify-roadmap-docs.cjs 和 git -c core.safecrlf=false diff --check 检查文档。
- **范围**　本轮只拆分工作，未构建或实测。首个合流条件为同档两包的基础色摘要一致，能在隔离场景区分基础色与着色变化。

### 2026-12-13 · 自制材质按 1K、2K、4K 分级

- **变更**　统一路线、架构、生产输入、优先级和验收矩阵。2K 为常用起点。成品按贴图选一个尺寸，保留 mip 链。
- **验证**　用 rg 复查全套文档中的材质优先级、路径和性能口径。运行 `node build/perf/verify-roadmap-docs.cjs`、`git -c core.safecrlf=false diff --check`，另查未跟踪文档格式。链接、锚点和格式检查通过。
- **未验证项**　仅修改文档，未制作贴图、构建或启动游戏。显存、加载时间和帧率变化未测。
- **下一步**　先让庭院样板在隔离目录通过依赖校验，再对照原版与自制画面。

### 2026-12-13 · 通用引擎与可选高清资源分离

- **变更**　统一[架构](architecture.md)、[路线](roadmap.md#开发顺序)、材质优先级、ZIP 边界和验收口径。全战役仍检查游玩画面，高清覆盖、增强通过和可见面积分别统计。
- **验证**　运行 `git status --short --branch`、`git log -3 --oneline`、`git diff --stat -- docs`，用 `Get-Content` 和 `rg` 核对装配、入口、订阅、试验脚本及材质初始化。运行本机 `node build/perf/verify-roadmap-docs.cjs` 检查链接和锚点，`git diff --check` 检查格式，另查未跟踪文档。用 `Import-Csv` 核对候选表 32 个唯一路径，四组分别为 15、6、10、1 项。链接、锚点和格式检查均通过。
- **未验证项**　仅更新文档，未构建、启动、安装、订阅或转换资源。现有离线脚本会排除指定的冲突包，尚不能为其制作匹配增强。单入口 ZIP 与真实订阅同步仍待验收。
- **下一步**　按上方 3.1 验证有效依赖清单，确保更换单张贴图后能定位新的生效来源。

### 2026-12-13 · 确定单入口替换方案

- **变更**　统一架构、路径、构建、路线和协作说明。保留旧 DLL 和原用户数据路径，分开验证 Steamworks 同步、只读挂载与离线增强。
- **验证**　用 `rg` 和 `Get-Content` 复核文档及当前装配路径，运行 `node build/perf/verify-roadmap-docs.cjs` 和 `git -c core.safecrlf=false diff --check -- AGENTS.md README.md docs`。仅修改文档，未构建、打包或改动 Steam 安装。
- **下一步**　画质主线继续庭院法线和 ORM。4.1 先让路径解析测试与装配清单一致，再验证旧 DLL 同名冲突和原路径读写。

### 2026-12-13 · 补齐脚本 Mod 持久化边界

- **变更**　4.1 增加 [EMS、配置和存档的配对读写](runtime-paths.md#脚本与-mod-写入兼容)，将 ems 纳入用户数据保留范围。
- **验证**　用 `rg` 和 `Get-Content` 核对 VScript、导演表、配置与存档路径。`Test-Path` 未发现本机原版 left4dead2/ems。运行 `node build/perf/verify-roadmap-docs.cjs` 与 `git diff --check -- docs`。未执行 Mod 或修改运行逻辑。
- **下一步**　隔离样板验证脚本建目录、重启读回及缓存清理后保留。

### 2026-12-13 · 文档一致性复核

- **变更**　统一[清单职责](runtime-paths.md#清单和缓存的边界)、[材质优先级](pbr-materials.md#选择与回退)与[只读挂载验收](official-compatibility.md#验收矩阵)，区分第二阶段道具样例、第三阶段街道试验和当时的安装草案（已废止）。
- **验证**　用 `rg` 和 `Get-Content` 核对世界着色器、材质声明、只读挂载和场景参数。运行 `node build/perf/verify-roadmap-docs.cjs`、`git diff --check -- AGENTS.md README.md docs`，检查入口和阶段引用。仅修改文档，未重新构建或复测游戏。
- **下一步**　继续庭院法线与 ORM 对照，再验证旧换肤与增强包共存。

### 2026-12-13 · 街道世界 PBR、只读换肤与预缓存首错

- **3.1**　运行 `node --test tests/runtime/world-pbr.test.cjs`，4 项通过。运行 `node scripts/world-pbr.cjs` 生成三个独立样例及清单。用 `--preview` 分别传入换肤和同名 VMT 样例，均从 13/15 降为 0/15，移除参数后恢复 13/15。仅处理显式输入，未接入自动配对。
- **3.2**　世界着色（历史文件 `dd02170:src/materialsystem/shaderapidx11/world.hlsl`）与刚性道具共用 GGX、ORM、反射和手电响应，保留 BSP 光照贴图和雾。首次镜头被盆栽遮挡，移至 2300 4760 464。禁用不可靠的全局模型探针后，`431c42128f` 记录 0 次 IBL，`af6d7fe9d1` 诊断旧环境图为空。改为显式 [`$pbrprobe`](pbr-materials.md#vmt-字段)，未改默认档位。
- **构建和测试**　Release x64 运行 `xmake build -j 8 game_runtime`，设置 `L4D2_CONTENT` 为隔离的 left4dead2 目录，依次运行 `xmake run runtime_tests`、`xmake run render_tests`、`xmake run resource_tests`，19、25、6 项通过。早期游戏运行时装配被文件占用，退出后重跑成功。执行 `node build/perf/verify-roadmap-docs.cjs` 和 `git diff --check`。本轮未复测 Debug 或 DX9。
- **实机**　运行 `./scripts/check-visual.ps1 -Scene pbr_world -PrecacheTrace`，分别加 `-Pack world-gray`、`-Pack world`、`-Pack stock`。本机 `build/perf/pbr_world-vis_` 后缀依次为 `52c868cf1f`、`c307a87711`、`376e84fed5`。三轮退出 0，各 4 张图。中灰地面可见栏杆反射，原纹理包绘制 4 种世界 PBR 材质，仅地面命中探针，5 级 mip、2,436 次 IBL 绘制。重载后仍可见原纹理，无包恢复旧路径。角色和贴花有变化，未做逐像素等价断言。
- **4.1～4.2**　同一脚本加 `-ReadOnlyFixture -PrecacheTrace`，`8aa0dc98b6` 在探针修正前验证本地清单，未用 `-localbaseline` 或 `-vpk`。日志一次 accepted=1、skipped=0，青色地面可见，无世界 PBR 绘制，源文件哈希相同，退出 0，4 张图。街道服务端和客户端分别提示声音表达到 90%，清图均记录模型 681/2048、声音 19090/20000，未触发添加或加载首错。未改容量或协议。
- **剩余范围**　按[下一步](#下一步)补表面细节和三类输入共存。只读样例尚不能证明真实订阅、运行中更新或正式安装的写入行为。首错去重已测，尚缺真实加载失败样例与包来源。未跑性能长测。

### 2026-12-13 · 早期安装布局调研（已废止）

- **历史决策**　曾评估双客户端和独立用户数据目录，后改为单入口替换。保留集中定义路径、复用 Source Path ID 和隔离装配测试的设计。
- **核对范围**　用 `rg`、`Get-Content` 和 `Test-Path` 核对入口、装配、模块重试、写入回退、存档、只读挂载以及 DX11 着色器嵌入规则。仅有静态检查和文档验证，未构建、安装或启动。

### 2026-12-13 · 新会话交接与文档整理

- **变更**　根目录合并为 [AGENTS.md](../AGENTS.md)，增加[架构总览](architecture.md)。交接时 HEAD 为 `50505ee`，本地已有未提交的 DX11 时域、Xmake、重投影测试和场景脚本改动，包括未跟踪的 `scripts/check-visual.ps1`、`tests/runtime/legacy-props/` 与 `tests/runtime/pbr_temporal.txt`。下一次以实时 Git 状态为准，保留已有工作。
- **验证**　运行 `git status -sb`、`git log -3 --oneline`、`rg`、`node build/perf/verify-roadmap-docs.cjs` 和 `git diff --check`，核对入口、链接、锚点与阶段编号。校验脚本是本机临时文件，其他检出不依赖它。
- **未验证项**　仅整理文档，未重新构建或运行游戏。尚未提交的内容只在共享此工作目录的新窗口可见。
- **下一步**　按上面的[交接顺序](#下一步)先验证一个世界表面。


### 2026-12-13 · Workshop 原包复用与重启验收

- **变更**　4.1 增加[原包直读和无变化重启](official-compatibility.md#workshop-文件复用与重复拷贝)验收，区分安装器移动、订阅请求、跨启动挂载与会话内重载。
- **验证**　核对 `ugc_utils.cpp` 和 `filesystem_engine.cpp`，执行 `node build/perf/verify-roadmap-docs.cjs`、`git diff --check -- docs`。
- **下一步**　正常挂载路径记录拷贝字节、请求与刷新次数。未启动游戏，尚无实际重复下载、复制或耗时证据。

### 2026-12-13 · Workshop 增量加载设计

- **变更**　[4.1](official-compatibility.md#workshop-启动与重复加载)与 3.1 共用清单。挂载时只读原版资源和订阅包，成品、用户配置、可重建索引分开存放。
- **验证**　用 `rg` 和 `Get-Content` 核对订阅等待、菜单刷新、插件重挂载及会话刷新分支。执行 `node build/perf/verify-roadmap-docs.cjs` 和 `git diff --check -- docs`。
- **下一步**　区分网络等待与本地重复刷新，先验证会话状态等价时的跳过条件，再复用跨启动索引。仅完成静态检查与设计，未改变游戏逻辑或实测加载耗时。

### 2026-12-13 · 三类材质输入与旧版社区内容

- **变更**　3.2 共用光照并验证三类材质输入，4.1 按[包内内容与宿主架构](mod-stability.md#旧版社区内容兼容)验收。
- **验证**　运行 `node build/perf/verify-roadmap-docs.cjs` 和 `git diff --check -- docs`。
- **下一步**　用代表性旧换肤、模型和地图做隔离对照。本次没有执行包内程序、启动游戏或验证真实订阅兼容率。

### 2026-12-13 · 画质优先与增强包职责

- **变更**　明确阶段 3～4 不以性能数字验收。保留必要的稳定性修复，统一后置 CPU、GPU、内存优化。区分[现有 VPK 样例与计划中的来源匹配](pbr-materials.md#增强包与旧-mod)。
- **验证**　核对金属门 VMT、场景挂载参数和 DX11 材质绑定。执行 `node build/perf/verify-roadmap-docs.cjs` 和 `git diff --check -- docs`。仅更新文档，未运行游戏或性能采样。
- **下一步**　酒店和街道世界 PBR 样板，配套验证同名材质及仅替换贴图的旧 Mod。

### 2026-12-13 · 明确本地增强版范围

- **变更**　[路线](roadmap.md)限定原版 Workshop 和自建非 VAC 服。加入[画质设置](visual-upgrade.md#玩家画质设置)、[轻量离线初稿](visual-upgrade.md#轻量离线工具与工作量)及[低风险 Mod 专项](mod-stability.md#首轮优先级)。下方早期记录的公开发布和安全服准入已移出范围。
- **验证**　用 rg 检查视频菜单、画质缓存和插件文件操作。运行本机临时脚本 node build/perf/roadmap-sort.cjs 重新扫描 57 张图，五组计数合计 2,043。用 node build/perf/verify-roadmap-docs.cjs 和 git diff --check -- docs 检查文档。
- **未验证项**　仅更新规划。未构建、启动、联网、改写用户资源或运行性能测试。719 个单层候选未实际转换，菜单、只读同步和重包修复均待开发。
- **下一步**　从 15 个普通候选试做离线初稿和世界着色，记录人工复核用时，同时验证一个只换 VTF 的旧 Mod。

### 2026-12-13 · 调整画质主线并盘点合作地图

- **变更**　重排[五阶段路线](roadmap.md#开发顺序)，将内部离线生产提前到 3.1，玩家工具继续后置。补充[画质计划](visual-upgrade.md)、[Mod 容量](mod-stability.md)和[联机条件](official-compatibility.md#原版-workshop-与自建社区服)。原 2.4～2.8 六轮计划归档，既有测量留作历史诊断。
- **验证**　用 `rg` 核对着色与容量路径，`git show c6e36f8:README.md` 复核来源，并查阅 Steamworks 官方文档。运行本机临时脚本 `node build/perf/roadmap-inventory.cjs`，只读五组 VPK 和 57 张合作地图，校验读取的 VMT 数据 CRC。按首个 Patch 引用追溯并排除 `materials/tools/` 后得到 1,923 个 `LightmappedGeneric` 和 120 个 `WorldVertexTransition` 候选。完整清单 `build/perf/roadmap-pbr-candidates.csv` 留在本机，[首批 32 项](pbr-first-pass.csv)随文档保存。用 `Import-Csv` 复核分组和去重，`node build/perf/verify-roadmap-docs.cjs` 检查本地链接、锚点和阶段编号，`git diff --check -- docs` 检查格式。
- **未验证项**　未改变装配、渲染默认值、游戏文件或网络逻辑，未重新构建、启动游戏、跑 GTest 或采样，未向 Valve 发送申请。静态候选不代表全游戏最终材质数、实际可见比例、重包稳定性或发布资格。
- **下一步**　3.1 与 3.2 联合验证世界单层材质、烘焙光、局部反射和旧换肤的同场表现。核对贴图来源及卸载恢复后扩展地形和蒙皮。

### 2026-12-13　时域、旧 Mod 和最终画面复核

- 调整当前视口深度保留、SSGI 半分辨率历史坐标与遮挡拒绝。增加切镜测试和独立开关实测。`visual-141537` 的单开 SSGI、单开 GTAO、单加 SSR 与全关组合符合预期。切镜脚本原先只等待两个渲染帧，部分画面早于模拟更新，改为等待 80 毫秒。
- `visual-140815` 室外中灰与原贴图、`visual-141024` 传统换肤与恢复均通过。保留 DX9 原有的全屏队友栏。`rdoc-141331` 已用 RenderDoc 1.47 实抓 3 档烟火场景并成功回放。默认构建不链接或加载抓帧工具。
- 新增单场景脚本 `scripts/check-visual.ps1`。候选版已验证 3 档烟火、转身、关灯、恢复自动曝光后 3 秒和 18 秒的静止画面。两次运行退出 0。详见[阶段验收记录](dx11-acceptance.md)。两种构建各 44 项通过。按用户最新安排，性能长测和优化继续后移；WPR 权限及 WPA 环境仍未解决，未将其记作通过。

### 2026-12-13　修复换图后粒子插值的 x64 崩溃

- `visual-141537/lifecycle-3` 第二次换图后退出 100。转储异常 C0000005 位于同版 `client.dll+0x3DC672`，MAP 指向 `particle_sort.cpp` 的插值分支。反汇编从 32 位偏移符号扩展后读取上一帧向量，访问地址与转储一致。将向量迭代器偏移改为和标量一致的 `intp`。未改变粒子文件或网络格式。
- 新 GTest 仅提交两个端点页，在 4 GiB 间距的两端验证双向地址和 Y 分量插值。Release `ptr-game.log`、Debug `build-debug-142923` 构建装配成功。最终两种配置均通过渲染 24、运行时 14、资源 6 项测试。Debug 5 份符号匹配。
- 隔离 Release `visual-142850` 的酒店→街道→酒店、单开 GI、沼泽、增强全关各退出 0，各有 7 张截图。两组缩放均恢复原尺寸。原崩溃点之后成功拍到返回酒店的空调。保留失败转储；通过一次复现路线不能排除其他低频问题。

### 2026-12-13　第六轮集成与四档对照

- 生成 14 个道具材质的覆盖包和中灰诊断包。`visual-135849` 复用固定街道镜头，四档均退出 0，共 24 张图。0 档无增强提交，其余三档各绘制 7 件增强材质，2 档 3326 次合成、3 档 3124 次合成。各档均确认手电阴影和烟雾双序列。`pbr_outdoor.txt` 已准备，室外中灰包尚未实测。
- 使用 `scripts/report-quality.ps1` 汇总实际二进制哈希、前台状态、帧时间、显存和每帧提交。保留 6 个有效样本，排除 7 个失焦样本。用户要求暂停长测。正式采样的预热失焦检查和采样中止已加入脚本，已验证 `-PrepareOnly` 与旧日志汇总，未再启动采样验证中止分支。新增可选 `--perf_symbols=y`，仅验证关闭时的构建，优化版 PDB 仍待验。
- Debug 更新两份 DLL 后再次运行渲染、运行时、资源 GTest，合计 42/42，5 组 Debug 符号均匹配。详细异常、已知差距和阶段三待办见[验收记录](dx11-acceptance.md)。

### 2026-12-13　第六轮烟雾与火焰修复

- 同机同镜头 `tests/runtime/smoke_fire.txt` 在街道生成原版 `smoke_medium_01` 与 `env_fire_medium`。`build/perf/visual-135132` 的 DX9 和修复前 DX11 均退出 0，后者存在宽大的火焰贴片、直边和相邻图集内容。`visual-135730/after-0` 修复后退出 0，空景、1 秒、4 秒、5 秒共四张截图，稳定帧不再出现原来的矩形火焰。单序列和双序列均有实际提交，`vistasmokev1_min_depth_nearcull` 插值 0.21875。粒子有随机性，不作逐像素相同承诺。
- `CMaterial` 对标准 SpriteCard 放开原生顶点流，DX11 解码朝向、旋转、裁剪、距离淡出和图集 UV。着色器补齐双帧、双序列、最大亮度、颜色渐变、自发光混合、雾衰减并保留目标 Alpha。样条继续沿用旧路径。共享 UI 顶点从 32 增至 64 字节，后续检查拆分粒子顶点的收益。
- `build-debug-134811` 完成 Debug 游戏及三组 GTest 22/22、14/14、6/6。烟火改动合并后单独重编 Debug 的 `materialsystem`、`shaderapidx11` 并更新隔离模块。`build-release-135708` 完成 Release 游戏及同三组 42 项测试。两个粒子着色器入口均通过 FXC 严格编译。

### 2026-12-13　第五轮屏幕空间光照与反射

- 统一启动开关、场景资源、合成与 GPU 计时。GTAO 和 SSGI 使用各轴一半分辨率，SSGI 每像素取 6 或 12 个样本，反弹源为可分离的手电漫反射。只有静态世界使用历史。SSR 使用全分辨率深度，最多 24 或 48 步，按命中置信度替换已有 IBL。水面仍走原反射路径。
- Release 实机 `build/perf/pbr-131438` 的街道模式 13、11、12、0 均退出 0。金属椅面有 SSR 命中，接触处可见 AO，金属漫反射为零。`pbr-131730` 用非金属椅面对比模式 5 和 12，开灯可见椅背反弹，关灯静帧未见光斑。放大 16 倍的间接光图存在斜纹，调整采样相位和上采样权重后需重测。
- 初版采样 `build/perf/quality-131924` 保留 300 FPS，预热 30 秒后采集 60 秒。屋顶 0 档平均 235.383、1% Low 97.283，3 档 225.842、91.267。尸潮 2 档 153.450、66.221，GPU 均值 2.511 ms，CPU 渲染段 4.991 ms。三轮均无失焦，启用详细计时，只作为单轮诊断。首次室内 3 档和尸潮 3、0、1 档失焦，全部剔除。

- 修正嵌套渲染目标返回后主场景多目标绑定、全屏绘制计数和 SSGI 采样。`build/perf/build-release-134637` 中 Release `game_runtime` 编译装配成功，render、runtime、resource 分别通过 22、14、6 项 GTest。`visual-134753` 全效果酒店→街道→酒店与沼泽两组均退出 0，各生成 7 张 JPEG。两次 1280×720→1024×768→1280×720 均重新建立历史。酒店与街道共提交 12 个 PBR 材质，134796 次增强绘制中有 113709 次 IBL。烟火专项单独处理。

### 2026-12-13　第四轮场景缓冲与时域输入

- 主视图的模型与世界不透明绘制使用多目标输出。静态世界、普通模型、增强模型分开标记。手电额外写入未加雾的动态漫反射，BSP 混合烘焙光不作为反弹源。复用主视图深度与颜色快照，在贴花后、水面及透明之前合成。`-dx11scene 1` 至 `10` 分别检查眼距、世界法线、粗糙度、分类、动态漫反射、间接漫反射、可用历史、探针反射、接收色和反射权重。
- Release `client`、`shaderapidx11` 和 `render_tests` 构建成功，渲染测试 21/21。`build/perf/pbr-130436` 的街道模式 4、7、5、2 均退出 0。模式 4 共 2543 次合成，画面区分绿色椅子、橙色旧模型和蓝色世界。模式 7 静止时白色历史区只覆盖 BSP，模型拒绝历史。模式 5 可见椅面局部手电光。未验收镜头运动、换图和尺寸改变后的稳定性。
- `pbr-130725` 的金属、粗糙和非金属三组酒店转街道均退出 0。附近探针亮度方向差异明显，街道最近探针 mip 1 各面平均线性亮度约 0.005～0.010。尚不能由空间距离断定实际绑定的具体探针。下一轮补中灰金属与镜头对照，不对所有原版材质全局提亮。
- `scripts/check-perf-symbols.ps1` 在已有 Debug 输出校验 5 对 DLL/PDB 的 GUID 和 Age，并验证缺失或错配时退出 1。优化构建符号和新版本 Debug 复编仍待验证。

### 2026-12-13　第三轮模型 PBR 与 IBL 集成

- `stdshader_dx9` 在材质初始化时检查扩展字段、加载纹理并记录有效位。`shaderapidx11` 通过独立 SM5 入口计算 GGX 直接光、环境漫反射和探针反射，构建时生成 64² RG16F 积分表。关闭增强不创建该表。启动参数 `-dx11quality 1`，可用 `-dx11pbr 0` 或 `-dx11ibl 0` 单独关闭。保留手动 DX9 对照。
- `pwsh -File tests/runtime/new-pbr-fixtures.ps1` 生成六组隔离 VPK。`build/perf/pbr-125559/on` 酒店切街道实测 11662 次增强提交、9167 次绑定探针、两件材质、积分表 16384 字节。`pbr-125757` 街道八组均退出 0，包含两种粗糙度、金属、ORM、法线、缺图、关闭 PBR、关闭 IBL。缺图报告 `$pbrorm` 回退。Release 编译通过，新增两项开关测试后渲染 GTest 17/17。
- 第一批探针仅一层，金属接近全黑。已优先绑定实例探针，仅 DX11 IBL 保留原文件提供的环境 mip，并按整数 HDR 路径解码 FP16 文件探针。`pbr-130725/metal` 两张地图均实测 6 层、倍率 16，退出 0，顶部出现反射但正面仍很暗。常规 mip 近似粗糙反射，不能等同专用 GGX 预过滤。仍需核对亮度、材质重载、覆盖率和开销。以上为 1280×720 功能诊断，无正式帧率结论。

### 2026-12-13　街道采样与第二轮接口

- `build/perf/r1-124123/{dx9,dx11}` 同一客户端各自从酒店转街道，均有两次 `COMPAT_PASS`、一致的地标视角、室内 `mat_fullbright 0`、截图和退出码 0。使用后台诊断，仅做画面对照。`tests/runtime/new-fixture-vpk.ps1` 生成的 161 字节测试包显式挂载前、挂载时、移除后，`-dx11snapshot` 依次读到原版 1024×512、覆盖 256×256、原版 1024×512，均退出 0。设置 `L4D2_CONTENT` 后资源 GTest 6/6。常规 Workshop 扫描与联机未测。
- 高画质专项 `build/perf/r1-123552/` 两次退出码 0。实体 348 的烧灼动作序列 93 从周期 0.0536 到 0.4821，连续截图可见上肢、腿部和躯干姿态变化，实测 `first wound shadow cutout, skinned=1`。沼泽第 7844 帧依次为反射、天空、阴影、主视图贴花结束、水面复制与绘制、透明粒子、第一人称模型、后处理、HUD、Present。选择主视图贴花结束作为后续场景效果插入点。沼泽全程有 9428 次实例化提交、25544 个实例。
- 酒店 `20261213-123405-560-horde` 25 秒实测，5 次负载记录为 30、33、32、25、25 只活跃普通感染者，4 名生还者。4565 个前台帧间隔，平均 182.349 FPS，1% Low 73.051，0.1% Low 36.125，P50/P99/P99.9 为 5.2416/9.1497/25.0648 ms。GPU 完整 4440 帧均值 1.65575 ms，阴影 0.01746 ms。实际采样 1024² 手电阴影。尸潮 Low 距目标 180 仍差约 107 FPS，短测不能替代多轮基准。
- 酒店 `20261213-123753-783-roof` 的 VProf 诊断共 3488 帧。`CViewRender::Render` 每帧 2.325 ms，其中 `CModelRenderSystem::DrawModels` 0.745 ms、`DrawWorld` 0.599 ms。WPR CPU 启动报 `0xc5585011`，当前令牌无法启用系统分析权限，未找到 WPA。尚无内核调度证据。
- 同路线 `20261213-123928-695-roof` 15 秒前台短测，平均 241.414 FPS，1% Low 103.443，0.1% Low 46.429。复用 `CFrameTimer` 输出的 3480 帧 CPU 渲染段均值 3.003 ms，GPU 时间戳均值 1.057 ms。帧 13059、tick 1598 的帧间隔 28.868 ms，渲染段 27.436 ms，服务端和异步汇合均为 0。其结束前约 0.56 ms 完成的 Present 调用耗时 13.042 ms，下次 Present 间隔 26.119 ms。后续排查渲染提交、驱动和调度，不能将整个长帧归因于 GPU。各段可能嵌套或并行。
- 本地提交 `b2464c1` 独立保存失焦开关。Release `client`、`shaderapidx11`、`render_tests`、`runtime_tests` 构建成功，隔离装配后 15 项渲染和 14 项运行时 GTest 全通过。
- 街道 `room` 同路线预热 10 秒、采样 12 秒，原生 2560×1440，`SyncInterval=0`，实测材质线程模式 0。两轮均为前台、无后台开关，52 次前台检查无丢失，退出码 0。`build/perf/20261213-123258-499-room` 未开启 GPU 计时，3319 个间隔，平均 276.645 FPS，1% Low 112.440，0.1% Low 51.507，P50/P99/P99.9 为 3.4823/5.9037/14.4293 ms。`20261213-123151-213-room` 加 `-dx11gputime -dx11order`，3332 个间隔，平均 277.369，1% Low 118.908，0.1% Low 46.335。平均差 0.262%，仅作流程短测，不能据此判断计时成本或正式达标。
- 前台计时轮采样窗内 3240 帧 GPU 时间戳均值 0.3852 ms，主场景 0.30761 ms，后处理 0.07685 ms，未观察到独立深度阴影耗时。全进程收回 13052 组，无未就绪、无效或跳过。第 7936 帧顺序为天穹、主视图不透明贴花结束、透明粒子、第一人称模型、引擎后处理、解析、HUD、Present。水面分支另验。材质生命周期和线性采样约定见[绑定设计](dx11-material-binding.md)。

### 2026-12-13　第一轮构建与失焦对照

- 保存 `73eae89` 与已有未提交文件、二进制及哈希到本机 `build/perf/round1-base/`。修复前酒店和街道均有 `COMPAT_PASS`，退出码 0。原采样实际开启同步，首轮短预热仍在过场，均排除出基准。
- `xmake f -m release --game=y --tests=y --sdk_checks=y --perf_background=y` 后增量构建 `engine`、`shaderapidx11`、`stdshader_dx9` 成功。DX11 使用显式 `-mat_vsync 0`，硬件支持时允许无同步撕裂，缩放沿用创建标志。
- 隔离菜单实测两次 1280×720 → 1280×715、最小化、恢复到失焦可见、退出码均为 0。`build/perf/focus-121913/` 中常规路径每秒等待约 940～986 ms，诊断路径为 0 ms，帧计数每秒约 274～287，均保留上限 300。仅说明失焦等待解除，不能代替地图性能。先前驱动异常根因未确认。
- `build/perf/r1-122127/` 保存 `animation`、`effects_water`、`effects` 实机日志和截图，三次退出码均为 0。酒店、街道、沼泽均有 `COMPAT_PASS`。实测遮挡代理、Boomer 覆盖层绑定与恢复、沼泽岸边及转向。感染者同一实体 11 个采样点中烧灼动作周期从 0.0263 推进到 0.2895。首段动作变化不足，手电深度设置在脚本内报告未知命令，需高画质启动复跑。
- `build/perf/20261213-122008-198-roof/` 已对齐酒店屋顶视角、1440p 和 `vsync 0`，PresentMon 丢失 169954 个 ETW 事件且无 CSV，判为无效。已停止上轮残留的专属会话，并补异常清理与丢事件检查。

### 2026-12-13 · 拆分 2.4～2.8 并行任务

- **计划** 按主代理和三名子代理拆成六轮。先隔离画面对照与性能采样，PBR 验证后单独处理屏幕空间公共输入，最后按四档验收。
- **核对** 检查了 `model.hlsl`、`world.hlsl` 的颜色输出和雾处理，以及 `FinishScene`、`ResolvePost` 的调用位置。本轮只制定计划，未执行六轮开发或新增实机验证。
- **下一步** 固定 1-M 基准构建，将同一版本交给 1-C 采样，1-A 与 1-B 同时核对动画、材质和特效。

### 2026-12-13 · 引擎性能专项与光照分档

- **变更** 保留 PC 的 300 FPS 上限。2.5 开始采样，2.8 验收渲染功能，第三阶段根据实测集中优化 CPU、GPU 和资源管理。发布验收调整到第四阶段，离线工具放到第五阶段。原先的单一帧率预算由[四档目标](performance.md#参考机与目标)取代。
- **核查** `Get-CimInstance` 确认 i5-12400、RX 9070 GRE、32 GB 内存和 1440p、144 Hz 显示模式。`wpr.exe -profiles` 与 `wpr.exe -profiledetails CPU` 确认本机有采样栈、上下文切换和线程就绪事件。核对了引擎限帧、VProf、交换链日志和 PresentMon 官方命令参数。
- **文档验证** Node.js 校验 118 个本地链接（含 45 个锚点）、阶段编号和四档帧间隔换算。`Invoke-WebRequest` 核对采样方案的 7 个外部链接，PowerShell 语法解析和 `git diff --check -- docs` 通过。
- **未验证项** 当前 Release 输出未找到 `engine.pdb`，Debug 的符号不能代用。本轮仅调整文档，未安装采样工具、录制跟踪或重测游戏。既有 720p 同步结果不能证明四档目标可达。
- **下一步** 2.5.1 将固定场景的预热和稳定游玩分开，首先取得同一档位可重复的主交换链 CSV，核对交换链分辨率、限帧与有效时间段。

### 2026-12-13 · 调整增强渲染与验收顺序

- **变更** 将 PBR 与实时 GI 分开验收，避免在光照模型确定前反复逐图调参。当天早期方案中的发布编号和帧率预算已由上方五阶段方案替代。
- **验证** 仅调整文档，使用 Node.js 检查本地链接、标题锚点与阶段编号，运行 `git diff --check -- docs`。未重跑游戏或构建。
- **下一步** 用相同双地图场景复测换图退出，确认检查点齐全、退出码为 0，并单独记录异常轮次。

### 2026-12-13 · 2.4 与 2.5 的两轮渲染改造

- 第一轮接入地形双层混合、法线和 SSBump、六面环境贴图、模型切线和 Phong、感染者伤口与烧灼、Source 测光查询、32³ 调色表、雾和模板状态。酒店与街道脚本通过，首轮截图暴露出手臂高光过曝、室内偏暗和雾过重。
- 第二轮修复 Phong 指数为零时的纹理选择。`viewrender.cpp` 在后处理前将曝光复位为 1，现于主场景绘制时保存实际曝光。街道自动曝光约为 5，临时强制 2 时日志与画面均发生变化，已恢复自动模式。依照 `common_fxc.h` 和 `common_ps_fxc.h` 使用水平距离、密度上限与平方混合。最终两处固定视角亮度接近 DX9，模型暗部、烟火和部分高光仍有差异。
- 增加粒子深度淡化、折射遮挡、绳索、水面、手电深度和 3×3 PCF、光晕四道处理、运动模糊、局部对比度、暗角、噪点与 Boomer 参数。实测世界与蒙皮模型写入阴影，显式开启手电阴影时采样 512×512 深度。确认感染者调色、伤口裁剪、粒子淡化、绳索和四道光晕提交。尚未确认所有逐帧变形、烧灼和特殊状态。常规遮挡代理维持可见，仍记录 `Occlusion_DX9`、`Downsample_nohdr`、`BlurFilterX` 和 `Black` 跳过次数。
- 静态索引范围按网格缓存，修改时失效。相邻且绘制状态相同的刚性模型复用骨骼常量缓冲进行实例化，透明、蒙皮和带独立模板或伤口的实例保留原路径。一次双图运行将 5,094 个刚性实例合为 2,547 次绘制。最终双图另一次运行静态上传 45,268,936 字节，缓存命中 3,430,920 次。计数受场景及帧数影响。
- 两种配置分别运行 `xmake build --shallow -j 8 shaderapidx11` 和 `xmake build --shallow -j 8 stdshader_dx9`。`xmake test -v` 触发无关模块的全量编译，已停止，改为直接运行两种配置下既有的 9 个 `*_tests.exe`，各 71 项通过。隔离目录用 `-dx11snapshot -vpk dx11mod25/pak01` 验证标识覆盖为 256×256，移除参数后恢复 1024×512，两次退出 0。未改 Steam 安装或订阅。
- 按[高画质对照步骤](build.md#固定视角画面对照)在 1280×720、RX 9070 GRE、驱动 32.0.31041.1004 上实测。DX9 一次因加载未完成就执行定位而使用了旧坐标，随后在 `engine.dll` 异常退出。脚本两处等待均改为 30 秒后，DX9 与 DX11 各取得两张正确视角的截图、两个 `COMPAT_PASS` 和退出码 0。DX11 一次无边框退出异常落在 `amdxx64.dll`，加入仅在关闭设备时执行的限时等待后多次正常退出，根因未确认。另修复客户区高度缩小时整帧截图越界被拒绝的问题，1280×715 这一特定尺寸尚待复现。
- 最终 DX11 双图开启垂直同步，42 组各 300 帧的 Present 间隔中位数为 6.88～6.96 ms，P99 为 7.19～66.86 ms，采样本地显存最高 719 MiB，每两秒采样进程私有内存最高 1,669 MiB。另一轮中位数曾达 30.58～52.75 ms，原因待查。这些数据包含加载和菜单，不能据此推断相对 DX9 的性能提升。
- 额外在隔离目录复制 `c3m2_swamp` 的 BSP、导航和排除列表，保留更新目录的导航覆盖。双后端加 `+r_waterforceexpensive 1`，以 `setpos_exact -8192 7104 40` 和 `setang_exact 12 270 0` 对照。首测漏掉 `Water_DX9_HDR`，接入后发现平涂的黄色水雾。已将原版 `$lightmapwaterfog` 接到 BSP 第二组 UV，并用 `$flowmap`、噪声和两相位法线驱动水流。复测两个后端均有 `COMPAT_PASS c3m2_swamp`、截图及退出码 0。DX11 记录 `reflection=target, depth=1, lightmapScale=16, flow=1`。树木倒影、岸边和水花仍与 DX9 有差异。最终水面改动后复测了沼泽和两种配置的 GTest，酒店和街道对照取自水面专项之前。

### 2026-12-13 · Windows 125% 缩放下的无边框窗口

- 2560×1440 屏幕上，旧启动器的窗口被系统放大到 3200×1800，右侧与底部被裁切。Windows x64 启动器现在在加载引擎前调用 `SetProcessDPIAware()`，不改系统缩放设置。
- 中止不必要的全量重编后，运行 `xmake build --shallow launcher_main`，只将新 EXE 放入隔离目录。以 `-windowed -noborder -w 2560 -h 1440 +map c1m1_hotel coop` 复测 DX11。系统 DPI 为 120，物理窗口与游戏客户区均为 2560×1440，窗口左上角为 (0, 0)。未复测不同 DPI 显示器间拖动或 DX9。

### 2026-12-13 · 统一开发主线

- 确认原始源码、DX9 基线、DX11 预览版的提交依次包含在后续版本中。用 `git merge --ff-only feature-dx11` 将 `main` 快进到 `e5c6ab6`，保留原提交历史。原功能分支的回退节点见[里程碑标签](README.md)。
- 本次整理只涉及 Git 引用和文档。用 `git diff --check` 检查文档，用 `git ls-remote` 核对远端主线和标签。沿用预览版的构建及实机结果。

### 2026-12-13 · 2.4 与 2.5 并行开发首轮

- **范围** 三条线分别接入双纹理 HUD、粒子与折射，模型实例、感染者调色和投影灯，FP16 场景、GPU 测光、Bloom 和色调映射。主线整合渲染目标、深度复制、静态缓冲、缩放和双后端对照。两个阶段继续独立验收。
- **光照与崩溃** 酒店、街道只有 HDR 光照块。启用整数 HDR 后读到 RGBA16161616 光照页，按 16 倍解码，街道 mat_fullbright 为 0。两次加载崩溃的转储及链接映射指向 StaticPropColorMeshCallback。原先把整批 VHV 数据写入零步长占位地址。已为静态道具分配独立的 4 或 12 字节顶点流，实例和普通网格均可绑定。实测命中 4 字节流。
- **构建与运行** Release 和 Debug 均运行 `xmake build -j 6`、`xmake test -v`，各 9 个测试目标、71 个用例通过。RX 9070 GRE、1280×720、同步提交，手动 DX9 和默认 DX11 均完成酒店、街道固定视角对照。复测 `-dx11bloom 1` 时两次 COMPAT_PASS，返回主菜单后切到 1024×768，中文菜单可见，退出码 0。TERROR 默认禁用普通 Bloom，保留原版行为。整理脚本见[构建与测试](build.md#固定视角画面对照)。
- **画面** 对照文件位于本机 `build/stage25_roof.png` 和 `build/stage25_room.png`，左 DX9、右 DX11。修复 HDR 天空白图和 DrawInstances 未提交导致的围栏、家具消失。室内仍偏暗，雾、阴影、队友标识有差异。日志确认双纹理、Spritecard、折射、贴花、投影灯、静态和蒙皮实例以及感染者调色板。未逐动作核对感染者，也未实测完整水面、粒子变体或深度阴影。仍跳过 MotionBlur、SplineRope 等着色器。曝光采用对数平均，与 DX9 直方图算法不同。
- **静态网格** 顶点和索引按流缓存，修改后失效，跨设备重新上传。默认对照一轮统计 33,904,394 字节上传、2,044,361 次流缓存命中，不含独立 VHV，不能据此推断帧率。仍保留 CPU 副本和索引扫描，模型按实例逐次提交。后续排查日志中的 `running out of space: block size 16`。
- **资源覆盖** 在隔离目录以 `-dx11snapshot -vpk dx11mod25/pak01` 显式挂载本地测试包，标识 VMT 指向 256×256 的背景 VTF。移除参数后恢复原始 1024×512 标识，两次退出码均为 0。单放同名散装 VMT 未覆盖原包。未改变搜索顺序，未验证 Workshop 或真实联机。

### 2026-12-13 · 2.3 主菜单验收和 2.4 首次双地图运行

- **并行实现** VGUI 动态网格、字体图集局部更新、矩阵裁剪与混合，BSP 静态网格和 LightmappedGeneric，模型与 VertexLitGeneric 骨骼蒙皮三线并行。主线接入原版启动流程、单颜色渲染目标、D24S8、读回及资源释放。保留 `-dx11preview` 和 `-dx11snapshot`。DX11 暂用同步提交，不改变 DX9 的线程选项。
- **测试入口** 修复 Test_SendKey 的 Win32 扫描码。仅在 `-localbaseline` 跳过云和文件关联选择，保留 `-insecure` 提示。沿用现有 -testscript 和 compatibility.nut，增加[地图脚本](../tests/runtime/dx11map.txt)。
- **构建** Debug 和 Release 各执行 `xmake build -j 6`、`xmake test -v`，分别通过 9 个程序、71 项 GTest。实机使用 Release，Radeon RX 9070 GRE、FL 11_1。
- **主菜单** 默认 DX11 启动。确认提示后方向键切换到突变和写实模式，中文标题、说明和卡片随选择变化。960×540 改到 1024×768 后菜单仍可见，退出码 0。
- **地图** 按[DX11 双地图复测](build.md#dx11-双地图复测)启动本地 listen server。酒店日志确认光照贴图、静态模型和 gambler_head 蒙皮批次。前进一秒后坐标由 (518,5632,2912) 变为 (416,5690,2910)。切换到街道，两图均返回 COMPAT_PASS，截图可见场景、第一人称模型和 HUD，正常退出 0。此前黑屏由未支持的全屏效果误走普通矩形绘制造成，现跳过并记录不支持的着色器。
- **限制** 尚未核对感染者专用材质和连续动画。街道室内偏亮，部分界面文字对比度不足。UnlitTwoTexture_DX9、Shadow、Engine_Post_dx9、Spritecard 等仍缺失。静态网格暂存 CPU 并按批上传，光照贴图保留 CPU 副本，性能与峰值内存未测。日志仍有 joint27、出生点及字符串表警告。本轮未重跑 DX9 双地图，也未验证 Workshop 或真实联机。

### 2026-12-13 · 2.2 原版材质与 DX11 绘制接口

- **实现** 三个子任务分别完成 SM5 着色器、VTF 上传与动态网格。引擎通过 FindMaterial 获取原版 VMT，预览读取材质参数，沿 GAME 搜索路径加载 VTF。独立的 ShaderMaterialPreview001 使用同一设备、上下文和交换链绘制，不改变既有 ShaderAPI 的 ABI。当前只覆盖预览所需的 UnlitGeneric 参数，尚未实现通用 IMesh 和纹理句柄管理。
- **复用** DrawUnlit（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_unlit.h`） 接收行主序矩阵、线性颜色、透明混合、Alpha 测试、裁剪和深度模式。纹理使用 t0/s0，常量使用 b0。Texture（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_texture.h`） 支持多槽绑定、图集创建与矩形更新。DrawTriangles（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_mesh.h`） 支持不同顶点步长和 16/32 位索引。状态缓存与资源在设备关闭时释放，窗口缩放仅重建交换链视图。
- **构建** 设置 L4D2_CONTENT，Debug 使用独立 XMAKE_CONFIGDIR。Debug 和 Release 分别执行 `xmake build -j 6`、`xmake test -v`，各通过 9 个程序、71 项 GTest。FXC 离线编译一个顶点入口和两个像素入口。
- **实机** 按[材质预览命令](build.md#dx11-材质预览)运行 Release，RX 9070 GRE、FL 11_1。默认加载 shaderapidx11.dll 和 d3d11.dll，960×540 缩放至 624×345，关闭退出码 0。加 `-dx11snapshot` 回读后缓冲区并正常退出。背景为 vgui/maps/background01_exit_widescreen（BC1，256×256），透明标识为 vgui/left4dead2logo（BC3，1024×512）。
- **像素核对** 独立解码两张 VTF 的基础层，按原版 NOMIP、UV、双线性采样、sRGB 解码、线性空间透明混合和 sRGB 编码计算参考值。对 960×540 截图隔点采样，排除贴图边界，背景、标识和半透明区域共比较 379314 个 RGB 通道值，最大绝对误差 2/255。
- **未验证** 多级 Mip 实际采样、Alpha 测试变体、图集更新、裁剪和地图深度路径待对应场景复测。已有 Steam3Client 关闭警告仍在。本轮未复测 DX9 双地图、Workshop、真实联机或性能。

### 2026-12-13 · 2.1 DX11 首帧与手动 DX9 对照

- **基线** 将验证过的 DX9 工作区提交并推送至 `feature-dx12-xmake`，远端核对为 [0a1f91f](https://github.com/QiaoKes/left4dead2_src/commit/0a1f91fc2f6550f1fbbc759adf7364dcaaffc7af)。从该提交创建 `feature-dx11`。
- **实现** Xmake 装配 shaderapidx11 和 shaderapidx9。默认选择 DX11，显式选项优先。DX11 在原引擎窗口创建硬件设备、即时上下文、DXGI 交换链、颜色及深度模板视图。MaterialSystem 通过真实接口清屏和提交。以 ShaderFirstFramePreview001 标记隔离未就绪的启动图和游戏绘制，未实现的网格、纹理和状态接口暂复用 shaderapiempty 的基础实现。
- **构建** 两套配置分别执行 `xmake build -j 6`、`xmake test -v`，设置 L4D2_CONTENT，Debug 使用独立 XMAKE_CONFIGDIR。各通过 9 个程序、71 项 GTest，新增 DLL 加载与五个接口查询。
- **窗口** 按[预览命令](build.md#dx11-材质预览)运行 Release。未指定渲染模块时进程加载 shaderapidx11.dll 和 d3d11.dll，未加载 shaderapidx9.dll。RX 9070 GRE、FL 11_1、驱动 32.0.31041.1004。首次 Present 为 960×540，调整窗口后交换链为 592×353，前后中心像素均为 RGB(20,57,92)。正常关闭退出码 0。显式传入 `-shaderapi shaderapi_missing.dll` 或 `-adapter 9999` 均报错并以 1 退出，未自动回退。
- **DX9** 在隔离目录显式指定 `-shaderapi shaderapidx9.dll -testscript compatibility.txt`，酒店、街道均打印 COMPAT_PASS 并生成截图，退出码 0。日志仍有 Physics2、chromehtml 组件加载提示及 DX9 退出时 ShutdownMixerControls 警告。本轮未验收 DX11 游戏内容、性能或公网联机。

### 2026-12-13 · DX11 默认启动策略

- **决定** 将无参数启动 DX11 纳入 2.1。迁移期保留现有手动选用 DX9 的入口，不做自动回退。2.5 评估发布包是否仍需 DX9。旧材质可由 DX11 绘制，材质回退不切换设备。
- **核对** 用 `rg -n 'shaderapidx9|shaderapidx11' src/launcher/launcher.cpp src/materialsystem/cmaterialsystem.cpp src/materialsystem/xmake.lua scripts/runtime.lua` 核对默认值和装配。当前尚无 DX11 模块，实际启动仍为 DX9。仅更新规划和复测说明，检查文档链接及 `git diff --check -- docs`，未改启动代码或运行游戏。

### 2026-12-13 · 确定 PBR 资源边界

- **决策** 引擎只渲染成品资源。v1 在原 VMT 中显式声明增强字段，使用基础色、可选法线、ORM 或标量。所有旧资源推断和转换均在游戏外完成。2.6 用手工样例验收，当时工具列为低优先级待办，现行安排见[3.1](roadmap.md#材质接入顺序)。主线仍为 DX11 首帧。
- **核对** 查看 `src/materialsystem/cmaterial.cpp` 的 Patch、参数和代理解析路径，检查文档相对链接和 `git diff --check -- agent.md docs`。本轮只定规范，未实现 PBR 或转换工具，未运行构建和游戏。

### 2026-12-13 · 第二阶段改用原生 DX11

- **决策** 本条取代此前 DX12 选型。保留 DX9 默认启动和回退，新增后端采用 D3D11、DXGI、SM5、FXC 和 DXBC。优先复用 Source 材质与状态接口，先跑通首帧和真实材质，再推进地图、PBR 和 SSGI。测试仍按改动范围执行。
- **本机核对** 用 `Get-CimInstance Win32_VideoController` 确认 AMD Radeon RX 9070 GRE，驱动 32.0.31041.1004，系统另有虚拟显示适配器。使用 MSVC 临时探针（`cl /nologo /EHsc probe.cpp dxgi.lib d3d11.lib`）枚举 DXGI 硬件适配器，显式传入适配器调用 D3D11CreateDevice，依次请求 11_1、11_0。AMD 设备返回 S_OK 和 [11_1（0xb100）](https://learn.microsoft.com/en-us/windows/win32/api/d3dcommon/ne-d3dcommon-d3d_feature_level)。使用 Windows SDK 10.0.26100.0 的 x64 fxc.exe，分别以 `/T vs_5_0 /E VS` 和 `/T ps_5_0 /E PS` 编译最小着色器，两份产物均有 DXBC 文件头。探针仅在本机 build 目录，不是项目构建目标。
- **范围** 已核对文档链接、选型引用和 `git diff --check -- agent.md docs`。本轮未更改引擎代码，未重跑全量 GTest，未验证游戏内 DX11 首帧、画质或性能。

### 2026-12-13 · 调整 DX12 与测试优先级（渲染选型已更新）

- **决策** 保留已有 1.3 双地图证据，将 1.4、1.5 和完整原版验收移出 DX12 启动条件。测试沿用 Xmake、GTest 和原生脚本，暂缓通用扫描、报告及自动转储工具。此前记录中的执行顺序以新版[技术路线](roadmap.md)为准。
- **核对** 用 `rg -n 'shaderapi|SetShaderAPI|GetMaxDXSupportLevel' src/launcher/launcher.cpp src/materialsystem/cmaterialsystem.cpp src/materialsystem/shadersystem.cpp` 核对加载路径，并检查 Xmake 目标、运行目录装配和已有渲染测试。检查文档链接和 `git diff --check -- docs`。本次仅修改文档，未重跑构建或游戏，尚未验证 DX12 设备与旧材质的兼容性。

### 2026-12-13 · 官方版本兼容性首轮

- **来源与范围** 对比 WOA `1f95502`、Mac-Port `f09f0c2` 和本仓库 `78e3977`，详见[专项清单](official-compatibility.md)。12 个文件中的 270 项脚本注册名差异已补齐。按 Mac-Port 给地图配置文件名加引号，并修正出生点警告重复打印 Z 坐标的问题。未改变出生点判定、网络消息或存档字段宽度。
- **修复** 接入 update 声音搜索路径，补齐脚本注册和按挂载顺序读取同名扩展脚本。修正 AI 失败文本和 VScript 整数在 x64 的截断问题。绳索材质在客户端关闭时释放，避免静态析构访问已关闭的材质系统。
- **构建与回归** 两套 x64 配置分别运行 `xmake build -j 5` 和 `xmake test -v`，设置 `L4D2_CONTENT`，Debug 使用独立 `XMAKE_CONFIGDIR`。两种配置均通过 9 个测试程序、69 项 GTest，无跳过。首次 Debug 在打包时触发向量下标断言，已将 VPK 分块读写的临时数组改为按有效长度分配。另修正同目录有其他文件时的精确名称匹配，双 VPK 用例覆盖排在目标前面的文件和同前缀文件。
- **运行** 在隔离目录按[双地图复测步骤](official-compatibility.md#独立目录双地图复测)执行 Release，使用 Steam Build 26770911 资源、原生 DX9、局域网回环及两个临时同名探针。酒店和街道均有 COMPAT_PASS，均依次执行 update 和 left4dead2 探针。截图可见酒店开场、街道 HUD 和队友轮廓。两条声音加载错误及 GetMapName 异常未复现，退出码 0。运行期间 Xmake 重新装配会因 EXE 占用失败，已在退出后独立重跑测试。
- **限制** 仍有出生点和字符串表字典警告。没有逐个调用全部注册项，未实测已订阅 Mod、真实联机、存档恢复或原版画面对照。隔离模式不挂载 Workshop，不向公共服务器发起连接。

### 2026-12-13 · clice 代码导航

- **配置与验证** 按[构建与测试](build.md#clice-代码导航)运行 `pwsh -NoProfile -File scripts/update-clice.ps1`，生成 2,800 条 Release x64 编译命令。clice 1.2.0 的 `clice command src/engine/host.cpp` 读到 MSVC 和 C++23 参数。`clice inspect document-symbols` 对该文件、`src/game/client/c_rope.cpp` 和 `tests/runtime/runtime_tests.cpp` 均返回符号。
- **限制与后续** clice 提示 3,089 个文件不是 UTF-8，保留原编码。未验证全库索引和编辑器交互，下一步可抽查旧文件中的跳转位置。运行基线计划不变。

### 2026-12-12 · Mac-Port 与 Steam Build 26770911 对照

- **来源** 检出 [Mac-Port f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84)，在该检出运行 `git diff --shortstat c6e36f8 HEAD` 和文件级差异检查。相对共同基线改动 503 个文件。提交标题称同步到 Build 26770911。打包脚本依赖已有 Steam 安装，差异中没有 VPK、BSP 或 VCS，无法据此确认与官方游戏逻辑、联机协议完全一致。
- **版本核对** 本机 `appmanifest_550.acf` 当前 BuildID 为 26770911，`steam.inf` 的 PatchVersion 为 2.2.4.3。清单更新时间晚于首次换图截图。用 `Get-FileHash` 核对本体、update 和三个 DLC 的 `pak01_dir.vpk`，五份索引均与独立目录一致。未比对所有分包和散装资源，保留 1.2 当时的构建号记录。
- **可复用部分** 按 `src/game/server/vscript_server.cpp` 中直接注册的全局函数名去重，基线 57 个，本地工作区 58 个，Mac-Port 89 个。将差异作为 1.3.1 的候选清单，另查 NetProps、EntityOutputs、ResponseCriteria 和导航脚本绑定。1.3.2 可对照其截图和日志收集流程，1.4 可参考插件冲突提示。逐项验证脚本签名与实际行为，避免整体迁入 Metal、Havok 桥接和网络改动。
- **未验证** 仅静态对照，未运行 macOS 构建、部署或测试脚本。该提交未修改 `c_rope.cpp`，未确认能解决本项目的退出崩溃和声音加载问题。

### 2026-12-12 · 1.3 首次运行与路线细分

- **规划** 首次运行发现静态链接和离线接口用例未覆盖的动态依赖。将 1.3 拆为依赖清单、自动化游戏测试、崩溃诊断、集中修复和原版对照五步。新增命令和耗时均为规划，本次文档调整仅检查链接与内容一致性。
- **此前实测** 独立目录下使用 Release、原版资源和已登录的 Steam 客户端。首次启动因 `PlatformMenu.vdf` 指定的 `serverbrowser.dll` 缺失而停止。补建模块后，用 `-localbaseline -insecure -testscript baseline.txt` 在本地运行，`mat_info` 显示 `shaderapidx9.dll`。截图记录了启动警告、酒店场景及街道 HUD。尚未验证完整菜单交互和存档。
- **待复测** `mapspawn.nuc` 调用的 `GetMapName` 已参考 WOA `24f6278` 补注册并编译，尚未复跑。另有声音加载失败。换图后执行 `disconnect`、`quit` 时出现 `0xc0000005`，该次构建的 `client.dll+0xDB997` 对应 `CRopeManager` 析构期间的材质访问，需用匹配符号和转储确认根因。

### 2026-12-12 · 1.2 全量构建与离线验证

- **入口** [一键脚本](../scripts/build-win64.ps1)准备 x64 SDK、物理源码和 Xrepo 包，按配置调用 Xmake。引擎与游戏使用 MSVC 19.52、C++23、动态 CRT。参考工程仅用于移植和提取固定物理源码，无需同时运行 CMake。
- **构建** 设置 `$env:L4D2_CONTENT` 为原版 left4dead2 目录，运行 `.\scripts\build-win64.ps1 -Mode both -Jobs 9 -Tests -Content $env:L4D2_CONTENT`。Release 和 Debug 均完成链接和自动装配，各运行 9 个 GoogleTest 程序、66 项通过，无跳过。另用独立输出目录验证 `--game=n` 的 tier0 干净构建，编译命令含 `/std:c++23`。运行目录测试从 `game/bin` 和 `game/left4dead2/bin` 加载全部 28 个 DLL，包含引擎、客户端、服务端及匹配接口。
- **架构** 使用 `dumpbin /headers` 和 `dumpbin /dependents` 检查 Release 和 Debug 目录。每套 29 个文件均为 AMD64 PE32+。启动 EXE 不直接导入 tier0。launcher、engine、gameui、client、server 和 matchmaking 均导入 steam_api64.dll。shaderapidx9 导入 d3d9.dll 和 d3dx9_43.dll。
- **资源** 使用 Steam 构建 23990068 的原版资源，验证酒店地图 BSP、VPK 内 MDL 和 VTF，以及 infected_ps30、lightmappedgeneric_vs30、engine_post_ps20b 三个 .vcs 头。另用自建小型 VPK 回归同名资源优先级、定位与卸载。未修改游戏安装目录。
- **改动** 原生 Windows fibers 用于协程。修正 Win64 窗口回调、GameUI 句柄、启动器 PATH 和服务端 string_t 宽度断言。保留旧模型字段布局及网络位流。脚本自动嵌入 Squirrel 源文件，语音使用原 Speex，MP3 改用 minimp3。
- **限制** 仍有旧代码指针转换、宏重定义等警告。Bink、AVI 和 TrackIR 缺少配套 x64 组件，未验证相关功能。未运行主菜单、实际渲染、存档、多人会话、Workshop 或性能测试。

### 2026-12-12 · 1.2 分模块构建和集成

- **来源** 参考 [WOA 24f6278](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a) 的 Windows x64 文件清单、IVP、VPhysics、模型布局、VGUI 面板句柄、SSE 和 MP3 适配。根据原版 VPC 恢复游戏协调器和匹配任务。主工程直接使用 Xmake，未接入离线 Steam 库或 DXVK。
- **分工** 基础库和引擎、物理和服务端、渲染和 UI 各自使用独立配置与输出目录。主构建负责共享代码、资源、客户端、匹配模块、启动程序及运行目录。
- **阶段验证** Release 下 `xmake -j 4 filesystem_stdio`、`xmake -j 4 datacache`、`xmake -j 4 launcher_main`、`xmake -j 2 matchmaking` 已通过。真实 VPK 读取得到 MDL 和 VTF 文件头，散装地图 `maps/c1m1_hotel.bsp` 返回 VBSP 标记。此项只验证文件访问。
- **发现** 原版 Win64 CPUID 返回失败使 VPhysics 加载时报告不支持 SSE。改用 MSVC 内置指令识别 CPU 能力。数据缓存客户端 ID 改用指针宽度，并修复带通知的回收路径遗留快速查找记录的问题。回归覆盖高 32 位不同的 ID 和帧锁。

### 2026-12-12 · 基础库与物理依赖复核

- **基础库** 对照 WOA `24f6278` 的 CMake 清单，tier1 需要 tier0 和 Rpcrt4，vstdlib 需要 tier0、tier1、odbc32 和 odbccp32，mathlib 依赖 tier0。暂未发现需要额外采购或下载的第三方库，实际编译仍待验证。
- **物理** 对比两仓库 `src/public/vphysics_interface.h` 和 WOA 的接口注册，三个版本均对应 `VPhysics031`、`VPhysicsCollision007`、`VPhysicsSurfaceProps001`。接口版本相同不能证明行为一致。核实来源与许可后，先验证碰撞、布娃娃、物理休眠和旧地图加载。
- **后续模块** 参考分支的 bitmap 在 x64 下改用 stb_dxt 处理部分纹理压缩。原版 `snd_dma.cpp` 动态加载 vaudio_miles，需单独验证 x64 音频与语音。两者都不阻塞当前基础库阶段。

### 2026-12-12 · Windows x64 外部依赖

- **变更** 依赖分支 `codex/win64-dependencies` 的 `f8485b4` 提供 Steam API 和 D3DX9 准备脚本。全新检出已通过脚本验证。主工程增加可选的 [GTest 检查](../tests/win64_sdk_tests.cpp)。
- **验证** 见 [构建与测试](build.md)。开启 `--tests=y --sdk_checks=y` 后，Debug 和 Release 均通过 6 个 tier0 用例与 3 个 SDK 用例。`dumpbin /imports` 确认测试程序导入 `steam_api64.dll` 和 `d3dx9_43.dll`。未验证 Steam 登录、服务器、Workshop 或游戏画面。
- **剩余依赖** `dumpbin /headers` 确认旧 jpeglib、D3DX9、fileextd、mss32 和 binkw32 库是 x86。后续核对 fileextd 的系统 SDK 替代方案、Miles 和 Bink 的实际需求。Protobuf 需匹配生成代码与运行库版本，先核实哪些客户端目标需要它。IVP 和 VPhysics 仍缺实现。

### 2026-12-12 · 1.2 客户端编译范围初查

- **规模** 静态统计参考分支 `24f6278` 的 `src/**/CMakeLists.txt`，排除专服启动目标、空渲染后端及 ARM64 专用 minimp3，计 56 个库或程序定义。包含 Steam 占位库、protoc 和嵌套 Shader 目标。该数量只用于估算范围，尚未核实最小链接闭包。
- **基础库** 对照参考分支的 `src/tier1/CMakeLists.txt`，Windows 清单有 37 个 C++ 源文件，依赖 tier0 和 Rpcrt4。优先验证容器的 64 位元素对齐、符号表与位流兼容性。
- **依赖检查** 执行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 后，用 `dumpbin /headers src/lib/public/steam_api.lib` 确认机器类型为 `14C (x86)`。参考工程使用 `NO_STEAM` 和 `stub_steam`，无法证明真实 Steam x64 可链接或联机。

### 2026-12-12 · 统一仓库地址

- **变更** 根目录 README 的递归克隆命令指向 `QiaoKes/left4dead2_src`，与本地 origin 一致。子模块使用 `QiaoKes/left4dead2_libs`。

### 2026-12-12 · 系统工具链和依赖仓库

- **系统安装** 使用 WinGet 安装 Visual Studio Build Tools 2026、MSVC x64/x86 和 Windows SDK 26100。`vswhere` 检测到两个组件，Build Tools 版本为 18.13.12503.80。WinGet 提示重启，未重启。安装日志中 DCAT 更新注册同步遇到访问拒绝，编译与链接未受影响。
- **依赖** [子模块配置](../.gitmodules) 已切换为 `QiaoKes/left4dead2_libs`，锁定提交仍为 `3bd99127aac44bdfc7ad235840b7a8f47c285880`。已还原 LFS 属性文件和样本 `public/tier0.lib`，`dumpbin /headers` 确认为 x86，其余对象按需下载。
- **验证** 无需指定便携 SDK，Xmake 自动选择系统 VS 2026。按 [构建与测试](build.md) 分别重编译、运行 Debug 和 Release，两种配置均通过所有 6 个 GTest 用例。

### 2026-12-12 · 1.1 首个 x64 DLL 与 GoogleTest

- **变更** 新增根目录及 tier0 的 Xmake 配置。参考 Fork `24f6278` 适配指针宽度、对齐、CPU 查询和原子操作，处理 C++23 兼容问题，使用 SSE 控制浮点异常。x64 采用动态 CRT，暂不启用旧小块堆、dlmalloc、ETW 和 RAD Telemetry。
- **测试** 按项目要求统一使用 GoogleTest v1.17.0，移除临时独立测试入口。用 `xmake test` 运行测试目标，用 `xmake run tier0_tests` 核对 6 个用例，覆盖高位地址对齐、64 位原子操作、内存分配、线程局部整数、浮点控制与取整。
- **验证** Xmake 3.1.3、MSVC 19.52、Windows SDK 10.0.26100.0。首次使用用户目录工具链，配置时追加 `--sdk="$env:LOCALAPPDATA\l4d2-build\Contents"`。已核对 `/std:c++23`、`_MSVC_LANG=202302`、PE32+、AMD64 和导出符号。
- **范围** 仅验证了 tier0 及其测试程序。没有引入参考分支的离线 Steam 实现，未运行客户端、Mod 或联机测试。

### 2026-12-12 · 建立项目基线

- **决策** 采用 Xmake 管理主工程，以 C++23、Windows x64、原生 DX9 为第一阶段，后续直接开发 DX12。保留原版 Mod 与 Steam 联机作为兼容目标。
- **调研** 本仓库基线为 `c6e36f8`。参考分支 `port/woa-arm64` 增加了 x64 DX9 客户端预设、物理实现和测试。其默认 C++14 与离线 Steam 配置和本项目目标有差异。
- **检查** `git submodule status` 显示 `src/lib` 未初始化。`Get-Command xmake,cl` 在当前终端未定位到可执行文件，尚未确认系统安装情况。
- **验证范围** 仅完成静态检查及文档整理。未运行本仓库的编译、游戏、性能或联机测试。

## 后续记录模板

按日期倒序添加。相同日期的相关工作可合并。

```markdown
### YYYY-MM-DD · 阶段与任务

- **变更** 涉及的模块、提交或专题文档，必要时写明决策原因。
- **验证** 环境、实际命令或操作、结果及关键指标。
- **阻塞与未验证项** 复现条件和影响范围。
- **下一步** 一个可执行任务及其通过条件。
```
