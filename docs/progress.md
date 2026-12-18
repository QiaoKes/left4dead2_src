# 开发进度

## 当前状态

- 第一阶段改动以 `8c50f3d6` 为对照。Win64 队尾竞争和任务计数已修，短时压力及街道审计通过。动画库共用通道映射和四路 Quaternion48 解码，客户端与服务器均受影响。
- PC 默认并行预处理独立普通感染者的渲染骨骼，可[手动回退](performance.md#日常快速验证)。导航高度差缓存和搜索提前结束限隔离验证，已删除索引堆原型，保留原开放表顺序测试。
- 移除异步服务器试验入口与输入 Tick 修改，恢复原有碰撞、导航、空间查询、动画混合、模型 LOD 和 DX11 提交行为。历史实验成绩不代表冻结版本。正式性能基线未更新。
- [重 Mod](mod-stability.md) 和 [共存安装](runtime-paths.md) 已做局部隔离验证。长稳、完整兼容和交付仍待验收。原版 73 包进图退出码 100 原因未明。
- HK416 在两端均缺少两个代理类型，另有法线路径多一层目录。枪身色差尚未归因。
- **暂缓** 74 项挂载的两次刷新分析。训练图首开曾测得单图 7.90 秒、只读 74 项 15.74 秒，未清系统缓存，也未实施刷新合并。

## 下一步

优先对照骨骼开关下动态姿态、附件和 LOD 切换，覆盖换图与重 Mod，观察队列长稳。发现姿态或稳定性回退时以 `cl_threaded_bone_setup 0` 对照。寻路暂停扩展，跨图路径和随机调用顺序未验证前保持隔离。正式基线需恢复显示事件采集后再更新。

### 后续专项复验

- HK416 固定光照与反射后区分法线路径与代理缺失。复验重复换图、重 Mod 资源归属和显存压力。

- 追踪仍有的 `running out of space: block size 16`，复测时保留相同挂载顺序和清场计数。gpu_level 与 mat_specular 的实际读回留到原版兼容专项。
- Workshop 发布前仍需验证真实断网、退订、大包中途断流和数百真实订阅，确认旧包可用、重连恢复和无脚本等待的菜单可操作时间稳定在 7 秒内。UI 另待 4K 回归。
- 对照剩余 Infected 高位的材质选择、采样器和灯光行为，排查 SpriteCard 的 TEXCOORD5 冲突并补充粒子像素对照。以原生 HLSL、原版编号及离屏画面对照通过为准。
- 继续验证单批顶点自然超限、连续模型贴花跨 LOD 回收、显存预算触发和重复解码次数。眼球及曲面细分专用路径仍单独验收。
- 在隔离目录重跑相同菜单和旅馆场景，核对双端物理打开差异和实际显示。正式分发前核实 FFmpeg 对应源码及依赖提供方式。
- 后续隔离联机测试仍显式指定 `-insecure`，仅连接指定自建非 VAC 服，核对直启时有无超时。
- 核对 Windows 构建及下载包，再比较同一镜像上首次构建和后续缓存命中耗时。下次正式打标签时比对 Release 附件和构建产物摘要。
- 确认重复进图的资源增长及实际游玩影响。特感阵列和团灭探针保留失败证据，复现时记录实际角色状态。无可见退化证据时暂停逐像素追踪，保留[动态对照](render-lab.md#动态对照)工具。
- 共存版需补测 Steam 启动与双端切换，确认共享按键和 Mod 状态。冻结前用同一构建和着色器包验收全战役、旧 Mod 和隔离 ZIP。补测实际存档、插件选择、禁用恢复和天气变化。离线样包不覆盖 Workshop 同步或真实联机。

## 开发记录

### 2026-12-18 · 默认开启普通感染者骨骼并行

- `xmake build -j 12 client` 后同步隔离目录，运行 `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 8 -Uncapped -PresentOnly -Trace -OutputDir build/perf/phase16/enabled`。无强制模式参数，1502 帧均为模式 1，215718 次候选中 194762 次符合条件，报告失败 0，游戏正常退出。
- 开详细追踪、平均存活 162 的本局提交间隔折算 187.18 FPS、1% Low 41.01，无法与下方无追踪局直接比较。下方历史记录的默认值为 0。重 Mod、长期换图和远端联机仍待验证。

### 2026-12-18 · 第一阶段候选复验

- 骨骼预处理移到实体模拟后，使用真实消费者的请求历史，排除有依赖的模型。寻路复核出口索引与 ID、父链和成本。线程池先计数再发布任务，队列写入与唤醒同步。
- `xmake build -j 12 vstdlib server client foundation_tests` 通过。设置 `L4D2_POSE_CASES` 指向本地 `build/perf/phase16/actors.pose` 后，foundation_tests 40/40 通过，覆盖 197 个原版模型。追加 `--gtest_filter=Vstdlib.*Queue*:Vstdlib.ParallelJobsVisitEachItemOnce --gtest_repeat=40`，每轮 4 项通过。
- `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 8 -Uncapped -PresentOnly -OutputDir build/perf/phase16/final -Trace -ExtraArgs '-perfpose 1 -perfnavgeometry -perfchasecheck'`。1751 帧中 246404 次候选、213732 次符合条件、0 次报告失败。96 次提前结束候选与完整搜索路径一致，游戏退出码 0。此局不用于计算提速。

- 同一命令去掉 `-Trace` 与额外参数，输出到 default。pose 只加 `-ExtraArgs '-perfpose 1'`。三局 hashes.csv 的 SHA256 均为 `CAF85DE729B4C232F045CD7C9A03ACD2580AE9752B82366F17779CF67E1C8BD3`。i5-12400、RX 9070 GRE、1440p、8× MSAA，默认与单开骨骼分别为 193.14 / 232.92 FPS，1% Low 51.46 / 61.61，P99 16.05 / 12.43 ms。两局平均存活 150.5、各开火 8 次，移动 546 / 780 单位。各一次，仅记录提交间隔，不能推断固定收益。

- `./scripts/check-analysis.ps1 -RenderLab` 通过，含上述 foundation 在内共 237 项 GoogleTest、47 项 Python、62 项 Node 和 Render Lab WARP。

### 2026-12-18 · 修复队列后的开关对照

- `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 12 -Uncapped -PresentOnly -OutputDir build/perf/compare15/default`。bones 追加 `-ExtraArgs '-perfpose 1'`，all 追加 `-ExtraArgs '-perfpose 1 -perfnavgeometry -perfchasecut'`。三份模块哈希一致，未开详细追踪。
- 默认、仅骨骼、三项合开分别为平均 180.59 / 236.31 / 240.45 FPS，1% Low 40.71 / 64.92 / 84.30。平均存活 151 / 151 / 144，移动 644 / 520 / 757 单位。每项仅一局，提交间隔不代表显示结果。优先验证骨骼并行的姿态和兼容性，不据此改变默认值或正式基线。

### 2026-12-18 · Win64 任务队列崩溃

- 两份转储 114814、183634 都在 vstdlib.dll+0xa1a2 读取空队尾。链接映射指向 CTSQueue<CJob*>::Push。旧 Win64 用 64 位比较指针时漏掉序号，且读链与写链分开加锁。改用已有队列锁覆盖完整入队和出队，不改 x86。
- `xmake build -j 12 tier0 vstdlib engine materialsystem server client shaderapidx11 foundation_tests` 通过。基础测试 36 通过，模型样本缺失 1 项跳过。`foundation_tests.exe --gtest_filter=Vstdlib.*Queue*:Vstdlib.ParallelJobsVisitEachItemOnce --gtest_repeat=40` 通过。
- `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 12 -Uncapped -Trace -PresentOnly -ExtraArgs '-perfnavgeometry -perfchasecheck' -OutputDir build/perf/crash14/verify` 正常退出，799 次路径差分一致。未验证长期稳定性或锁竞争对帧率的影响。

### 2026-12-18 · 普通感染者重复追击搜索

- 预测点可能在导航区外，部分路径终点随目标而变。只复用上次耗尽搜索的区域集合，重新检查出口、跳跃高度、梯子、电梯、候选终点和开放表成本。不能证明结果不变时继续搜索。
- `xmake build -j 12 server` 和 `xmake build -j 10 foundation_tests` 通过，基础测试 34 通过、1 缺样本跳过，`python -m unittest discover -s tests/performance` 47 通过。
- `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 8 -Uncapped -Trace -PresentOnly -ExtraArgs '-perfnavgeometry' -OutputDir build/perf/nav13/base`。在 ExtraArgs 中追加 `-perfchasecheck` 时继续跑完整 A*，checked 目录下 137 次路径节点、连接类型、成本匹配。改用 `-perfchasecut` 时 cut 目录记录 69 次提前结束。关闭与开启平均 177.07 / 176.58 FPS、1% Low 36.43 / 63.17，移动距离 829 / 462，A* 次数差异大，不作性能结论。一次较早的差分验证中途崩溃，转储 left4dead2_crash_20261218183634_1.mdmp 与 114814 转储同一异常偏移，原因未确认，不能据此排除候选风险。

### 2026-12-18 · 街道导航搜索范围

- `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 12 -Uncapped -Trace -PresentOnly -ExtraArgs '-perfnavgeometry' -OutputDir build/perf/nav12/queue`。临时在清理开放表时汇总入队次数，708053 次中仅 3847 次入队后长度至少 64。第二次输出到 search，138 次入队至少 5000 的搜索都以 221965 起步，清理时队列为空。记录覆盖共享开放表，未区分调用者和返回值，不能推断目标相同或缓存失败结果。
- 两次提交间隔诊断均完整，分别为 189.07 / 59.07 和 186.20 / 57.82 FPS（平均 / 1% Low），没有版本对照。已撤掉临时采样并重新构建、同步和核对隔离 DLL。`xmake build -j 10 server client foundation_tests`、`xmake build -j 10 server` 通过，基础测试 34 通过、1 缺样本跳过，`python -m unittest discover -s tests/performance` 46 通过。

### 2026-12-18 · 开放列表与四路旋转解码

- A* 降价时一次重连节点，保留同价次序，修正原队尾前移后的尾指针。普通感染者非流向查询直接读取实时阻挡位。四路解码覆盖单帧和常量旋转。上述代码进入候选默认路径，几何预计算仍限隔离开关。
- `xmake build -j 12 server client`、`xmake build -j 8 foundation_tests` 通过，`build/windows/x64/release/foundation_tests.exe` 通过 34 项，提取模型样本缺失跳过 1 项。
- 沿用下节候选命令，输出至 `build/perf/nav11/candidate`。临时加上 PresentMon 的 `--no_track_gpu --no_track_input` 仍无 CSV。引擎平均 185.21 FPS，1% Low 56.38，较上一候选分别 +1.38% 和 -3.82%。动画混合每次 8.98→8.67 微秒。感染者最慢 10 个 Tick 平均每 Tick 搜索 9.0→11.2 次，搜索总耗时 8.97→9.79 ms。负载不同，仍无慢帧改善结论，不更新正式基线。

### 2026-12-18 · 寻路与动画候选

- `path_ms` 保留路径跟随口径，`repath_ms` 包含追击重算检查，`astar_ms` 统计 NextBot 两种 Path::Compute 内的搜索。计时有嵌套，不能相加。街道预计算 23088 条有向边的高度差。索引堆仅在 256 张合成图比较节点、成本位、同价顺序和模拟随机调用，未改运行时开放表。
- `xmake build -j 10 client server foundation_tests` 通过，`build/windows/x64/release/foundation_tests.exe` 通过 32 项，ModPose.ExtractedModels 缺样本跳过。`python -m unittest discover -s tests/performance` 通过 45 项。
- 隔离目录运行 `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 12 -Uncapped -Trace -OutputDir build/perf/nav10/control`。候选改用 candidate 目录并追加 `-ExtraArgs '-perfnavgeometry'`。两次 PresentMon 都没有输出 CSV，正式验收失败。仅以 cpu.csv 相邻 qpc 间隔计算主机平均与最慢 1% 平均耗时的倒数，控制组 170.26 / 52.86，候选 182.69 / 58.62。仅一对，存活数和命中数有差异，未分离单项收益，未验证联机。候选感染者耗时最高的 10 个 Tick 平均 10.95 ms，其中 A* 8.97 ms。

### 性能冻结与实验清理

- 撤回异步模拟、感染者移动过滤、导航和单格扫掠改动，保留模拟计时。移除普通启动骨骼并行参数，隔离试验继续使用独立感染者筛选。移除与撤回候选绑定的合成回放和专用开关。
- 感染者 GPU 实例化每帧少约 159 次提交，平均帧率仅增加 0.8%，1% Low 下降 5.6%。状态与常量优化同局平均增加 1.6%，姿态、复制和状态三组同时开启仅增加 0.5%。这些方案已撤回，不再列入近期计划。
- 历史实验以街道本地战斗为主，未证明公共服收益。后续以实际画面问题和可复现回归为依据。
- Release 构建通过，命令为 `xmake build -j 10 engine client server launcher filesystem_stdio materialsystem vscript shaderapidx11 foundation_tests render_tests`。`./scripts/check-analysis.ps1 -RenderLab` 中 GoogleTest 221 项、Python 45 项、Node 62 项通过，`ModPose.ExtractedModels` 缺样本跳过，Render Lab 通过。
- 隔离目录执行 `./scripts/measure-perf.ps1 -Scene horde -Crowd -CrowdRoute combat -Warmup 8 -Seconds 8 -OutputDir build/perf/freeze9/street`。1440p、上限 300 FPS、无实验开关，存活 164～177，移动约 901 单位，开火 8 次，平均 153.64 FPS，1% Low 38.55 FPS。无失焦或丢帧记录，游戏与 PresentMon 正常退出。仅验证短时运行，未做性能对照、联机或长稳验收。

### 2026-12-18 · M1～M4 与 DX11 基线冻结

- `./scripts/check-analysis.ps1 -RenderLab -Capture build/perf/20261217-231441-417-horde` 通过。219 项 C++、45 项 Python、62 项 Node，缺提取模型跳过 1 项。调整只读基准解限后 `xmake build -j 6 engine` 与 `python -B -m unittest discover -s tests/performance` 通过。
- 隔离 Tracy 构建 `xmake build -j 9 game_runtime`，街道 -ClientProbe 战斗从启动录到退出。两条线程 2,525,195 区间，ETW 零丢失，命令行导出与覆盖检查通过。见 build/perf/tracy-final-20261217-234334。慢 Tick 的 Sim.Infected 约 15.93 ms，战斗 Mat.Replay 平均 4.18 ms/帧。不同口径不可相加。
- 解限调整前，关闭诊断的 room 预热 8 秒、测 12 秒，归档开发 DLL 与候选交替三对，`measure-perf.ps1 -Baseline $A -Candidate $B` 全部通过。中位平均 FPS 542.63 → 538.10，1% Low 202.59 → 208.33。旧 DLL 取自 trace-backup-224847 和 m4-backup-230819，无法分离单项探针开销。
- [战斗基线](performance.md#正式基准与回归)按同一最终构建重跑九轮，主链数据复算通过。预跑超时、未挂载、未解限均排除。freeze-single4 游戏退出码 100，PresentMon 正常，原因待查，保留原目录并补跑 single5。尚未验收整场战役和全程无阻移动。


### 2026-12-17 · 精简开发文档

合并工具入口与专题，清理旧计划、已撤回实现和重复实验记录。核对脚本参数、本地链接与标题锚点，运行 `git diff --check`。仅调整文档，未重新构建或跑游戏。


### 2026-12-17 · M1～M4 统一事件流与回归

- 接入 Tier0 异步事件、线程任务与等待、逐帧队列、CPU/GPU、游戏负载、资源登记与设备故障历史。移除主机重复 CSV 写入及旧块汇总，改由统一事件派生。首次回放发现缓冲上传延迟写出导致 6424 条无法关联，按已释放 ID 保留索引后未匹配归零。
- Xmake Release x64 编译受影响的引擎、启动器、文件系统、材质、游戏及脚本模块。`./scripts/check-analysis.ps1 -RenderLab` 通过 219 项 GoogleTest、43 项 Python 和 62 项 Node 测试及 Render Lab。外部模型样本缺失跳过 1 项，3 项渲染测试禁用。独立 Tracy 探针通过本机连接，导出 32 个区间。设备移除以模拟故障验证。
- `./scripts/measure-perf.ps1 -Scene horde -ClientProbe -Crowd -CrowdRoute combat -Warmup 8 -Seconds 8 -Width 1280 -Height 720`，末轮 build/perf/20261217-231441-417-horde。625954 条事件，丢失 0，3715 次 Present 全部关联，慢帧 195，存活观测 150～174，射击 8，位移约 703。11689 个资源创建，退出时追踪存活与未匹配均为零，1628 项匹配到文件路径。仅诊断链路验收，未验收正式性能、完整行为等价、长稳或真实设备故障。

## 后续记录模板

按日期倒序合并同一任务的变更、实际命令、结果和未验证范围。当前状态只留最新结论，待办及通过条件只写在“下一步”。旧记录从 Git 查阅。
