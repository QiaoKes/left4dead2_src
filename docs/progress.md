# 开发进度

## 当前状态

- 性能开发冻结。保留统一事件、Tracy、DX11 分阶段计时、资源与故障记录、离线回归测试及历史基线。常规启动使用按需骨骼和原版模拟路径。仅保留[隔离骨骼对照](performance.md#日常快速验证)。
- 移除异步服务器试验入口与输入 Tick 修改，恢复原有碰撞、导航、空间查询、动画混合、模型 LOD 和 DX11 提交行为。历史实验成绩不代表冻结版本。正式性能基线未更新。
- [重 Mod](mod-stability.md) 和 [共存安装](runtime-paths.md) 已做局部隔离验证。长稳、完整兼容和交付仍待验收。原版 73 包进图退出码 100 原因未明。
- HK416 在两端均缺少两个代理类型，另有法线路径多一层目录。枪身色差尚未归因。
- **暂缓** 74 项挂载的两次刷新分析。训练图首开曾测得单图 7.90 秒、只读 74 项 15.74 秒，未清系统缓存，也未实施刷新合并。

## 下一步

优先处理 DX11 原版材质与画面兼容性。骨骼并行在完成姿态、附件、IK 与像素对照前不进入日常启动。暂停低收益性能实验。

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
