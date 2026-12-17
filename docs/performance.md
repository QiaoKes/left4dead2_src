# DX11 性能记录与测量工具

本页的测量结果保留为历史参考。当前 opttex1 恢复版不含此后加入的只读挂载计时、帧末扩展字段和实验开关。新版本以实际移动和战斗分段验收。当前工作见[下一步](progress.md#下一步)，综合性能验收见[技术路线](roadmap.md)。

## 参考机与目标

参考机为 i5-12400、RX 9070 GRE、32 GB、2560×1440 144 Hz。使用 Release x64、原生分辨率、最高画质，记录抗锯齿档位。官方无 Mod、仅训练图、实际重 Mod 清单分别报告。普通游戏保留 `fps_max 300` 和默认输入、模拟时序。以下测量仅在隔离基准临时解限。

## 原版与项目三组对照

| 组别 | 运行版本 | 用途 |
|---|---|---|
| A | 同补丁 Steam 原版 x86 DX9，隔离副本 | 玩家升级前的性能基线 |
| B | 项目 x64，手动指定 `-shaderapi shaderapidx9.dll` | B 对 A 反映移植和共享引擎改动的合计差异，无法单独归因于位宽 |
| C | 同一项目构建 x64，默认 DX11 | C 对 B 评估后端差异，C 对 A 报告整体升级收益 |

每组核对入口、实际加载的引擎和 ShaderAPI 模块路径、位宽与哈希。第三方启动器和附加注入模块单列。原版缺样时仅报告 B、C 的差距，保留 A 空缺。原版无法承载同一重 Mod 清单时保留失败记录，另取三组都能运行的清单对比。

同机同图、相同本地服务端负载和路线，核对实际分辨率、画质档位、抗锯齿、垂直同步、限帧和挂载顺序。每组预热后交错重复采集，按阶段报告各轮结果和中位数。统一用外部 PresentMon 按 PID 和主交换链统计，标记失焦和掉帧。以相对帧率变化和帧时间差列出各段得失，另判定 300 FPS 目标。项目专用诊断只用于归因，避免单侧开销影响比较。

## 训练图室外空地

先按[导演与游戏行为对照](official-compatibility.md#导演与游戏行为对照)建立正常游玩基线。固定尸潮路线单独统计，核对实际位移、射击、弹药、存活数和模拟 Tick。仅有生成成功或脚本正常退出不能证明负载有效。

2026-12-16 玩家实测反馈，室外空地跑动时约 200 多 FPS，召唤僵尸后边跑边打偶尔掉到 100 多 FPS。这是玩家观察的瞬时读数，不能当作平均帧或 1% Low。已核对本机 Workshop 3780462090 为《终极特感训练 2.3》，含 tgxl_day 和 tgxl_night。先用昼图，实际昼夜、路线、敌人数和当时设置待核对。旧室内截图和旅馆尸潮不计入此项。

1. 隔离副本固定构建、画质、武器、出生点、视角和路线，记录 Mod 清单、实际限帧与同步。先用实际 Mod 组合复现，再只挂训练图对照。保留日常限帧体验记录，性能验收另用临时解限样本。
2. 在同一空地依次记录静止、未召唤时持续跑动转向、召唤瞬间、持续移动射击。保留位置、朝向、实际存活和可见敌人数、开火记录，核实移动贯穿测量段。固定压力样本开场生成 150 只感染者，记录后续存活变化。
3. 按阶段保存 PresentMon 帧间隔，分别报告平均 FPS、1% Low、P99 帧时间、低于 300 FPS 的最长连续时段和掉到 100 多帧的时间点。对齐主线程、服务端模拟、GPU 和资源加载记录，区分生成尖峰与持续战斗开销。诊断开关关闭后按原路线复验。

### 2026-12-17 首轮室外对照

隔离 ui-x86-16 与 opttex1，tgxl_day 草地起点 (-2580, -870, 1290)，朝向 (2, 0, 0)，单人本地监听服。确认 2560×1440、8× MSAA，启动请求关闭垂直同步并解限。静止 4 秒、横移 8 秒、转向 4 秒，在同一进程按 150、100、50 只依次生成，每波等 1 秒再横移射击 8 秒。波间清活体并复位，不重载地图，残留物及缓存状态不同。以下为平均 FPS / 1% Low。

| 样本 | 静止 | 横移 | 转向 | 150 只 | 100 只 | 50 只 |
|---|---:|---:|---:|---:|---:|---:|
| A08 原版 DX9 单图 | 366 / 173 | 369 / 197 | 419 / 170 | 108 / 63 | 109 / 47 | 133 / 70 |
| B07 x64 DX9 单图 | 298 / 162 | 298 / 157 | 298 / 148 | 123 / 42 | 139 / 44 | 171 / 96 |
| C07 x64 DX11 单图 | 291 / 176 | 290 / 153 | 291 / 127 | 99 / 60 | 102 / 41 | 119 / 69 |
| BM7 x64 DX9 73 包 | 297 / 163 | 298 / 156 | 293 / 95 | 130 / 73 | 132 / 54 | 154 / 83 |
| CM7 x64 DX11 73 包 | 287 / 155 | 287 / 149 | 289 / 95 | 95 / 56 | 91 / 44 | 108 / 71 |

73 个有效 VPK 来自本机启用列表，按顺序统一改名装入隔离目录，未含散装目录及两个 ZIP。原版 AM7、AM8 在测量前退出 100，AM8 禁用额外订阅，清单启用 73 项。未取得重包原版 FPS，原因待查。150 只段结束时上述五组分别存活 112、111、111、111、108 只，画面内数量和动作有差异。

早期实时采集丢事件，改用 logman 记录 D3D9 或 DXGI，PresentMon 离线按进程及主交换链读出提交间隔。控制台标记轮询计时，跨边界首个间隔不计，生成尖峰需另核。每格仅一个短样本。原版有 VTF 版本警告，DX9 同步间隔上报 -1，x64 启动记录 fps_max=0 但未确认运行中是否重新限帧。未独立记录焦点、CPU/GPU 用量与内存。暂作诊断，不能归因于位宽或单一渲染阶段。

### 2026-12-17 训练图限帧与渲染队列

首轮 x64 结果受两项配置影响。opttex1 的 config.cfg 强制 mat_queue_mode 0，同机 Steam 配置为 -1。BP01、CP01 启动 fps_max 为 0，本地开图后恢复到 300。SV_SpawnServer 过去在非独立服无条件 Revert。本次在启动和本地开图时复用显式 `-fps_max 0`，普通客户端仍默认 300，独立服保持原逻辑。普通参数测试不用 `-perfuncapped`，以免其逐帧覆盖掩盖问题。

隔离 yardp0，单图、同一空地路线，2560×1440，分段各 8 秒，战斗开始生成 150 只。下表为平均帧 / 1% Low。采样时 PERF_FOCUS 均为前台、未最小化、无后台等待。DX11 SyncInterval 为 0，DX9 记录为 -1。每项为短时单次诊断。

| 样本 | 后端 | 限帧 | 实际线程模式 | MSAA | 横移 | 移动射击 |
|---|---|---:|---:|---:|---:|---:|
| B03p | DX9 | 0 | 2 | 8× | 358.8 / 157.2 | 214.3 / 88.5 |
| C03p | DX11 | 0 | 2 | 8× | 448.5 / 214.6 | 171.9 / 87.3 |
| CD02 | DX11 | 300 | 2 | 8× | 297.8 / 130.4 | 175.8 / 92.5 |
| CZ04 | DX11 | 0 | 2 | 关 | 497.0 / 216.8 | 172.4 / 91.9 |
| CS04 | DX11 | 0 | 0 | 8× | 296.9 / 160.1 | 96.3 / 51.4 |

详细计时另用 BP02、CP04，不计入上表。自动排队下 DX9 / DX11 的战斗段主线程 render_ms 分别为 4.02 / 5.25 ms，server_ms 为 0.31 / 0.39 ms。按屏幕阶段 QPC，Setup 到 View 为 1.44 / 1.47 ms，View 到 Swap 为 1.96 / 1.96 ms，Finish 到 End 为 0.54 / 1.71 ms。后者包含 FRAME_RENDER_END、渲染器收尾与 materials->EndFrame，不能全部归为等待。DX11 GPU 时间戳均值 5.53 ms，Present 调用 0.27 ms，Map 调用合计 0.21 ms，常量缓冲映射约 2340 次/帧。CPU、工作线程和 GPU 重叠，不相加。CP02 首次启动实际同步 1 且未开 MSAA，排除。

### 2026-12-17 训练图帧末拆分

隔离目录 yardBP06 / yardCP06，沿用上方单图路线、2K 8×、解限、前台、实际线程模式 2。BP05 / CP05 沿用了此前单线程测试写回的模式 0，排除。以下为开探针的战斗段诊断，逐帧日志在派发后写出，会影响主线程耗时与重叠比例。

| 指标 | x64 DX9 | x64 DX11 |
|---|---:|---:|
| 平均 FPS / 1% Low | 203.8 / 92.0 | 163.0 / 92.5 |
| 帧末样本数 | 1637 | 1307 |
| Finish 到 End，ms | 0.735 | 1.843 |
| 客户端通知 / 渲染器等收尾，ms | 0.101 / 0.002 | 0.095 / 0.002 |
| EndFrame 内等待 / 其余，ms | 0.190 / 0.442 | 1.177 / 0.569 |
| 等待中与 Present / 其余回放重叠，ms | 0.182 / 0.004 | 0.180 / 0.989 |
| 工作线程派发延迟 / 回放，ms | 0.015 / 4.024 | 0.010 / 5.879 |
| 每次回放百万线程周期 | 9.76 | 14.42 |

按 QPC 将 EndFrame 与其回收的上一帧任务配对，已完成任务等待记零。等待分区仅取完整任务，无临时 Lock。帧末差 1.108 ms 中等待差 0.987 ms，主要重叠于 Present 之外的回放。按回放内 Present 的前一帧间隔取最慢 1%，DX9 / DX11 对应回放均值 5.18 / 8.43 ms，回收时等待 0.22 / 2.24 ms。回收发生在 Present 之后，不能将等待直接算作该间隔的成因。

开战首秒等待 0.340 / 1.208 ms。开战、4 秒、8 秒存活数分别为 150/130/107 与 150/137/114，未逐帧匹配可见模型。DX11 同战斗窗口完整 120 帧组 GPU 时间均值 5.49 ms，Map 合计 0.208 ms/帧。尚不能区分应用提交、驱动和 GPU 反压。两组正常退出，DX11 提交失败和拒绝批次均为零。

### 2026-12-17 训练图提交优化复测

沿用 2560×1440、8× MSAA、自动队列实际模式 2、前台解限、单图与 73 包只读挂载。每格为平均 FPS / 1% Low。每轮横移和移动射击各约 8 秒，开场 150 只。诊断另跑。样本在 `build/perf/yard编号`。

| 编号 | x64 DX11 版本 | 横移 | 战斗 |
|---|---|---:|---:|
| C101 | 基线 | 440.8 / 180.6 | 171.5 / 90.8 |
| C103 | 合并常量上传 | 453.7 / 224.2 | 175.3 / 96.0 |
| C104 | 再加状态缓存 | 443.8 / 183.4 | 178.9 / 93.2 |
| C105 | 仅骨骼解码 | 449.7 / 222.8 | 174.5 / 88.2 |
| C102 | 三项集成 | 442.3 / 187.3 | 180.6 / 91.0 |
| C106 | 再加批内静态几何绑定复用 | 445.2 / 197.0 | 181.9 / 91.5 |
| CM101 | 73 包基线 | 386.8 / 195.6 | 162.4 / 92.9 |
| CM102 | 73 包三项集成 | 387.7 / 200.1 | 167.1 / 96.5 |
| CM106 | 73 包候选 | 396.2 / 190.8 | 168.2 / 86.1 |
| CM107 | 73 包候选复测 | 396.4 / 194.1 | 164.7 / 91.0 |
| CM108 | 73 包基线复测 | 385.6 / 201.6 | 163.7 / 89.2 |

另跑 C109 尝试 `cl_threaded_bone_setup 1`，当前发行构建将该变量标为开发专用，控制台两次报告未知命令，排除该样本。未启用骨骼并行预处理。

单图 C101 / C106 结束存活 108 / 113，未逐帧匹配可见量。73 包两轮候选平均帧均略高，1% Low 变化方向不一致。各项独立收益仍有噪声，尤其静态绑定复用与骨骼解码。战斗截图抽查未见明显异常，未做逐像素等价验证。候选无失败提交或拒绝批次。战斗未通过 300 / 120。

诊断 CP06 / CP106 的战斗回放 5.879 / 5.350 ms，主线程回收等待 1.177 / 0.819 ms，常量 Map 2313 / 1387 次每帧，所有 Map 合计 0.208 / 0.159 ms，GPU 时间戳 5.489 / 5.102 ms。CP106 最慢 1% 对应回放仍达 7.079 ms。CP102 缺队列日志，未用于归因。GPU 时间可能含命令空隙。以上不能推断仅靠减少 Map 足以追平 DX9。

### 2026-12-17 快照动画与实例化

本节保留历史对照。C301 和此后的运行时改造均已撤回，感染者实例化开关及本轮骨骼分区已撤回。函数采样 CPK307、CMPK307 也在回滚之前完成。

隔离 tgxl_day 室外，2K 8× MSAA、前台、解限、线程模式 2。每段 8 秒。表内为平均 FPS / 1% Low。301 和反序 305 使用本轮开始前的 x64 DX11 构建，302 和 304 是默认路径的两次短测。304 另含实验路径消除重复上传的改动。M 表示 73 包。每轮 `scripts/behavior_audit.py --yard` 检查两次横移、开火前存活 150、持续开火及命中。实测均开火 92 次，命中事件 86 至 101 次，训练图无限弹药，弹匣保持 50。

| 场景 | 编号 | 移动 | 战斗 |
|---|---|---|---|
| 单图基线 | C301、C305 | 463.1 / 181.0、487.9 / 206.0 | 195.9 / 101.5、191.8 / 96.7 |
| 单图默认 | C302、C304 | 487.4 / 182.8、497.2 / 235.1 | 195.7 / 104.9、191.3 / 94.1 |
| 重 Mod 基线 | CM301、CM305 | 430.0 / 207.0、429.5 / 208.1 | 177.0 / 89.4、176.1 / 109.7 |
| 重 Mod 默认 | CM302、CM304 | 429.1 / 215.3、427.9 / 235.0 | 178.2 / 94.9、177.9 / 101.7 |
| 实例化 | CI304 | 492.5 / 197.6 | 187.2 / 91.4 |
| 骨骼并行 | CT304 | 492.7 / 223.4 | 190.3 / 105.7 |

`-dx11infectedinstancing` 仅合并同 Pass、相同几何范围、环境贴图与模板匹配的连续感染者，每组最多 8 个。CI304 整轮 949306 个实例合成 267159 次调用，少 682147 次，零提交失败和拒绝。WARP 双实例雾色和位移与分次绘制逐像素一致，其他材质组合未逐一比对。消除重复上传前，CI303、CIT303、CMI303 战斗分别为 181.9 / 71.1、183.5 / 95.7、171.0 / 92.7。T 表示隔离测试启用 `-perfparallelbones`。两项默认关闭。短测不能证明稳定收益，也未分离驱动和 GPU 反压。

### 2026-12-17 实例提交与模拟慢帧

同一训练路线，开场 150 只，2K、8×、队列 2、前台解限。下表关闭逐绘制计时，每格为平均 FPS / 1% Low。各一轮，击杀进度有差异，尚不能确认小幅提升。

| 样本 | 改动 | 移动 | 战斗 | 结束存活 |
|---|---|---:|---:|---:|
| C203 | 上轮候选基线 | 444.9 / 195.8 | 183.4 / 93.2 | 113 |
| C204 | 组批描述复用和骨骼写入 | 451.8 / 227.8 | 184.5 / 91.3 | 121 |
| CT205 | 另开骨骼并行诊断 | 440.7 / 179.3 | 181.8 / 90.8 | 112 |
| CM206 | 组批与写入，73 包 | 398.5 / 217.2 | 168.9 / 91.4 | 107 |

**平均帧受回放制约。** CP201 开启逐绘制计时，战斗每帧约 474 批、1515 次实例或单次绘制，627 次复用静态几何绑定。RenderPass 仍逐实例调用 DrawIndexed。批内共 3.764 ms，其中准备 1.005 ms（含实例命令 0.371 ms）、绑定 0.935 ms、提交 1.070 ms。该探针增加耗时。Windows GPU Engine 按进程每 250 ms 采样，战斗段 30 个样本中最忙 3D 引擎平均 52%，GPU 时间戳均值 5.47 ms。未见持续饱和，仍不能排除局部反压。

**骨骼并行转移等待。** CPT202 三个池线程承担约 78% 骨骼处理，计数窗口无失败和争锁。对照 CP201，View 到 Swap 从 1.929 降到 1.360 ms，回收任务等待从 1.402 升到 1.851 ms，回放 6.133 / 6.181 ms。保留隔离开关，默认关闭。

**慢帧集中在模拟 Tick。** queue-audit.py 通过派发 QPC 找到生成任务的主机帧，取回放内唯一的主交换链 Present，按间隔排序。CP201 中 1252 帧有 240 帧跨 Tick，最慢 13 帧全部跨 Tick，服务端均值 3.31 ms，前次回放结束到本次派发的空档从总体 0.25 增至 5.34 ms。CP106 复核为 14/15，空档从 0.32 增至 4.25 ms。CPT202 为 10/13。空档包含主线程其他工作，不能全归因于服务端，也不能与模拟耗时相加。

临时启用引擎原有异步服务端路径，CH207、CH208、CMH209、CHT210 战斗段横移跨度仅 7～9 单位，正常为 367～373，结束全部存活。即使 CH207 达 216.4 FPS 也排除。已撤回实验入口。输入发送、服务端消费与预测之间的异常尚未定位。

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

2026-12-17 单图 CPK307 和 73 包 CMPK307，`--yard` 按 marks.json 从 detail.csv 取移动和战斗窗口，核对 console.log、meta.txt、hashes.csv，frequency.txt 为 QPC 频率。两组分别有 5117 / 5137 条战斗回放栈。DrawMeshBatch 包含子调用的样本占比 61.4% / 60.8%，RenderPass 47.6% / 46.3%，PreparePass 16.2% / 16.9%，BindConstants 14.2% / 12.1%，SubmitValidated 12.3% / 11.2%。主线程 SetupBones 15.7% / 14.6%，SV_Frame 6.0% / 6.6%。各层重叠，不能相加或直接换算耗时。

本机 build/p0queue.py 对齐回放与 Present。战斗回放 5.36 / 6.02 ms，主线程等待 0.95 / 1.11 ms，其中与 Present 重合 0.17 / 0.19 ms。按 Present 间隔选最慢 1% 时回放 7.45 / 9.80 ms。诊断日志 EndFrame → Msg 占主线程约 8% 样本，结果仅定位。两轮各有一次采样失败。GPU 时间包含可能的供给空隙，尚不能断定 GPU 饱和。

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
