# 跨引擎分支架构审查与重构计划

2026-12-18 · Windows x64 / DX11 · 核对 d4613815 加本地工作树。以下为设计审查，未引入外部代码。项目保留原生玩法、协议、资源与 DX11 后端。优先拆出可并行的只读工作，同时缩短感染者更新长尾。暂缓整套引擎迁移、重写线程池、全量并行 AI 和更换图形 API。

## 证据边界

| 范围 | 本次可核对的内容 | 不能据此推断 |
|---|---|---|
| CS:GO 后期分支 | [730](https://api.steamcmd.net/v1/info/730) 的 csgo 与 csgo_legacy 均为 12426195。[4465480](https://api.steamcmd.net/v1/info/4465480) public 为 22100934，731～738 八个 depot 的清单 GID 与 csgo_legacy 一致，Windows 732 为 6314304446937576250。下文 CS 指社区 SDK 9cf2f325 | 未确认名为 CS:GO LTS 的完整公开引擎源树。清单号、社区接口和头文件不能证明零售版实际调度方式或帧率 |
| [Valve SDK 2013 / TF2](https://github.com/ValveSoftware/source-sdk-2013/tree/20709ee115380dea9bdab5da70243262d25ae1dd) | 下文 TF 指 20709ee1 的客户端、服务器游戏代码和公开接口 | 缺完整宿主循环、底层线程池与驱动实现 |
| [Strata](https://stratasource.org/) | 官网说明未公开 SDK，[Engine 仓库](https://github.com/StrataSource/Engine)用于问题跟踪 | 未取得源码与构建，无法给整棵移植估价，不列入实施依赖 |
| [Valve 的 Source 2 技术演讲](https://media.steampowered.com/apps/valve/2016/Dan_Ginsburg_Source2_Vulkan_Perf_Lessons.pdf) | 2016 年 Dota 2 Vulkan，第 22–24 页每线程命令池及回收，第 29 页渲染线程批量提交，第 34–35 页管线创建与缓存 | 演讲仅支持设计类比。DX11 即时上下文、驱动缓存和延迟行为需独立测量，不能沿用演讲中的收益 |

整体替换还会跨越 ABI 与命令校验边界。[本地服务器接口](../src/public/eiface.h#L75) 为 022，[CS 接口](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/eiface.h#L90) 为 023。[CS 命令校验](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/game/shared/usercmd.h#L143-L153) 含 aimdirection，[本地](../src/game/shared/usercmd.h#L119)不同。保留本地生成、序列化、解析与校验。接口差异本身不能证明线上包格式。

## 哪些工作挡住下一帧

三份历史街道诊断，均为 150 只感染者移动射击，单位为毫秒。前两份为首批改动前后，第三份为 Tracy 构建。它们均早于第二批候选。诊断用于归因，关闭诊断的[正式基线](performance.md#正式基准与回归)用于验收。

| build/perf 下的目录 | 无服务器段均值 | 含服务器段均值 | 最慢 14 帧均值 | 其中服务器 | 其中感染者 | 两段重叠上限均值 |
|---|---:|---:|---:|---:|---:|---:|
| m567/diag-base | 4.73 | 11.47 | 24.24 | 16.69 | 14.75 | 0.604 |
| m567/all-diag | 4.63 | 12.20 | 23.98 | 16.62 | 14.59 | 0.607 |
| tracy-final-20261217-234334 | 4.84 | 11.72 | 24.39 | 16.58 | 14.21 | 0.635 |

复算方法：取 host-detail.csv 的 phase=2，去掉首行，用相邻 qpc 差除以 frequency 得到主机帧间隔。按 server_ms 是否大于零分组。按间隔取最慢 1% 向上取整，以前开后闭区间匹配 sim.csv 的 event_qpc。42 帧各有一个模拟事件。感染者耗时包含在服务器内。主机帧间隔与 PresentMon 的 1% Low 分开统计。

- **只重叠服务器与渲染不够。** 假设两段时长不变、零调度成本，逐帧可隐藏的时长至多为 min(server_ms, render_ms)。表中最后一列对所有主机帧求均值。最慢组的服务器自身约 16.6 ms，已高于 120 FPS 对应的 8.33 ms。无服务器段的平均间隔也超过 300 FPS 对应的 3.33 ms。优先处理模拟长尾，同时查渲染吞吐。该模型不能预测改造后的 FPS。
- **修正此前的线程判断。** 对齐 thread-spans.csv 中 TASK 的 tid 与 trace-frames.csv 的 draw_tid，三次累计任务耗时最高的线程分别是 35784、4628、36272，均负责绘制。[PC 材质池](../src/materialsystem/cmaterialsystem.cpp#L3384)单独创建一个工作线程，禁止主线程代跑。累计任务跨度包含等待及嵌套。仅凭这组分布无法认定全局池失衡，需另看各池的就绪、在核运行、阻塞、抢占与汇合。
- **尚未定位到感染者内部的独占热点。** [Infected::Update](../src/game/server/terror/zombiebot/infected/infected.cpp#L854)包住基类行为等多项工作。Tracy 的 horde 最慢三个 Tick 中 Sim.Neighbors 均值仅 0.009 ms，Sim.Infected 为 15.93 ms。不能把差值直接记给寻路。三次战斗 GPU 均值约 3.29～3.64 ms，材质等待均值 0.024～0.046 ms，绘制同步约 0.003 ms。当前证据不支持先重写同步或邻居索引。

## 架构差异与移植代价

以下按熟悉本库的一名工程师估算人日，包含局部验证，不含完整发行回归。区间表示独立选项，公共依赖与并行工作有重叠，不能直接相加。下列外部链接均固定到上表源码快照。成本、目标和停止条件是工程建议。

### 主循环与工作队列

| 技术与源码证据 | 本地缺口和投入 | 风险、验证及停止条件 |
|---|---|---|
| 整服异步。[默认值](../src/engine/host.cpp#L533)为 0。[串行](../src/engine/host.cpp#L3515)先执行服务器，[异步](../src/engine/host.cpp#L3596)取上帧客户端 Tick 数及余量，3699 投递，3761 汇合。[单人和多人等待方式](../src/engine/host.cpp#L2847)不同。公开 SDK 未给出新版宿主实现 | 已有两种时序。仅用隔离开发构建验证 0 与 1，2～4 人日。确认开关实际生效，记录服务线程 ID、起止与等待 | 高。按命令序号对齐输入到展示、模拟 Tick、预测和网络快照。含暂停、回放、读档、换图。若时序、首个生效 Tick 或延迟回退，保持 0，停止整服切换 |
| [CS 按帧登记](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/vstdlib/jobthread.h#L206-L210)和[按帧等待](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/vstdlib/jobthread.h#L415)。[本地](../src/public/vstdlib/jobthread.h#L181)支持指定集合等待 | 缺统一的帧内所有权。复用现有池，由内部任务组带帧号、输入寿命、输出槽和取消状态。只等当前消费者需要的组，不扩展公共虚表。5～10 人日 | 中高。零工作线程走串行，测嵌套任务、卸载、取消、异常早退和迟到写。禁止持模型锁等待可重入任务 |
| [CS 连续块](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/vstdlib/jobthread.h#L965-L996)通过 AtomicAdd 抢领，普通包装仍传 1。[TF](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/public/vstdlib/jobthread.h#L866-L948)与[本地](../src/public/vstdlib/jobthread.h#L941)通常逐项领取 | 先在一个无副作用数组上对照块长 1/4/8/16，保持原索引输出。1～3 人日。只有出现能独立重叠的任务才做上行任务组 | 中。记录最后完成分块、排队、屏障和调用者墙钟。块太大将拉长尾部。若只降低原子次数而墙钟不降，停止推广 |
| [全局池启动](../src/engine/host.cpp#L4395)、[外层参数](../src/vstdlib/jobthread.cpp#L320)、[实际默认计算](../src/vstdlib/jobthread.cpp#L968)。PC 常规自动路径最多 3 个工作线程，外层上限 4，显式 -threads N 请求 N−1。另有独立材质池 | [已有私有和共享队列](../src/vstdlib/jobthread.cpp#L646)及[调用者内联路径](../src/vstdlib/jobthread.cpp#L771)。先分池记录，默认与请求 4、5 个工作线程单变量对照，1～2 人日 | 中。用 ETW 调度事件核对实际线程数、就绪时间、切换和抢占。没有积压或加线程未缩短屏障就保留默认。调度提示不等于绑核 |

### 模拟、导航与动画

| 技术与源码证据 | 本地缺口和投入 | 风险、验证及停止条件 |
|---|---|---|
| [TF NextBot](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/server/NextBot/NextBotManager.cpp#L416-L487)与[本地](../src/game/server/nextbot/nextbotmanager.cpp#L625)都用实际耗时约束后续更新。[本地默认](../src/game/server/nextbot/nextbotmanager.cpp#L23)为 15 ms、maxslide 2。[TF 视觉缓存](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/server/tf/bot/tf_bot_vision.cpp#L64-L143)区分玩家和其他对象，本地[邻居更新](../src/game/server/terror/zombiebot/infected/infected.cpp#L1064)已有随机节流 | 尚不清楚基类行为、追击、碰撞各占多少独占时间。先对慢 Tick 的相同调用栈分组，1～3 人日。若只读候选筛选占主要成本，做 5～10 人日影子计算，15～30 人日含失效处理及行为验证 | 极高。提速本身也会改变谁赶上预算。逐 Tick 比较实体 ID、顺序、预算触发、攻击、生成、随机调用及导演事件。15 ms 附近的耗时不能证明耗尽预算。禁止搬用 TF 缓存时长或并行决策 |
| [CS 导航](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/game/server/nav_mesh.cpp#L739-L838)、[TF 导航](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/server/nav_mesh.cpp#L848-L1008)与[本地最近区域](../src/game/server/nav_mesh.cpp#L823)有共享标记。本地 864 行首次调用 RandomInt，随后写区域标记。[寻路](../src/game/server/nav_pathfind.h#L123)还改开放列表、父节点和成本 | const 查询也有写入。仅当追击路径经采样确认占主要成本时做每任务访问戳、开放表、父节点和成本数组，10～20 人日。原线程保留随机初始化、动态障碍和射线确认 | 高。严格比较等距顺序、路径节点、阻挡、门、电梯及 LOS 调用。状态变化时丢弃过期结果。任何首次分歧先恢复原路径 |
| [CS 骨骼任务](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/game/client/c_baseanimating.cpp#L2628-L2704)已有父子组织。[TF](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/client/c_baseanimating.cpp#L2741-L2794)筛掉有移动父实体的对象，另一个[渲染预处理分支](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/client/viewrender.cpp#L4181-L4185)被常量 0 禁用。本地[入口](../src/game/client/cdll_client_int.cpp#L2954)与[依赖处理](../src/game/client/c_baseanimating.cpp#L2809)已有父子链和额外依赖 | 先用同一非空池验证 cl_threaded_bone_setup **0 → 2 → 1**。0 按需，2 串行预处理，1 默认并行预处理。0 对 2 看额外预计算，2 对 1 看并行收益。2～4 人日。若有效，再隔离只读姿态输入和有序发布，10～20 人日 | 高。核对模式实际执行、候选数、SetupBones 重算、模型锁、汇合及主线程时间。父子模型、武器、附件、IK、布娃娃、影子和修改模型逐矩阵及像素对照。锁等待抵消收益即停止 |

### 渲染与资源

| 技术与源码证据 | 本地缺口和投入 | 风险、验证及停止条件 |
|---|---|---|
| [CS 模型数组](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/istudiorender.h#L408-L420)与[本地](../src/public/istudiorender.h#L411)已有同类入口。[客户端](../src/game/client/modelrendersystem.cpp#L654)已有满足阈值的矩阵拼接并行，SetupBones 仍逐个请求。[StudioRender](../src/studiorender/studiorender.cpp#L1579)聚合后，[DX11](../src/materialsystem/shaderapidx11/native_draw.cpp#L257)仍逐实例，[网格路径](../src/materialsystem/shaderapidx11/native_mesh.cpp#L100)要求单实例 | 先用同一帧按连续几何、LOD、材质、常量与 pass 统计可合并组和 CPU 成本，2～4 人日。每帧约 350～389 次感染者相关绘制，不能视为全部可合并。若覆盖足够，先做不透明静态模型 10～20 人日，蒙皮实例另 20～40 人日 | 高。贴花、透明、闪光、材质代理及不兼容实例保留原顺序与原路径。比对像素、深度、阴影、实际 Draw 调用、GPU 模型段和 CPU 回放。收益被分组或上传抵消就停 |
| [CS 材质线程模式](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/public/materialsystem/imaterialsystem.h#L634-L635)与[本地](../src/public/materialsystem/imaterialsystem.h#L593)均有接口。[本地回放](../src/materialsystem/cmaterialsystem.cpp#L3575)等待上一批后投递。Source 2 演讲可参考分线程准备及集中提交 | 复用任务组。主线程固定视图、材质和资源句柄，工作线程填独占连续数组，合并后只由原回放线程操作立即上下文。10～20 人日 | 高。保持代理求值、资源引用寿命、排序与屏障。以相同输入对比记录、回放、GPU、输入延迟和最长等待。禁止靠多排一帧隐藏等待 |
| [TF 异步纹理接口](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/public/materialsystem/imaterialsystem.h#L1151-L1170)给出主线程回调与流式控制。[本地纹理路径](../src/materialsystem/ctexture.cpp#L3183)仍有同步读，[模型缓存](../src/datacache/mdlcache.cpp#L3446)已有异步读取。[DX11 管线](../src/materialsystem/shaderapidx11/native_pipeline.cpp#L130)按需建程序 | 仅遇可复现首用阻塞时做显式地图加载期预热 5～10 人日，或只读预取与主线程发布 10～20 人日。稳定战斗期管线未命中极少 | 中高。请求携带挂载版本与关卡代数，取消过期回调。冷热开图分测首次可交互、首次出现 P99、显存和换图残留。不得转换材质或改写源包。启动回退则撤销 |

## 重构顺序与决策

1. **第一阶段，先验证瓶颈。** 从冻结模块或可重建的同一父版本出发，单独保存第二批候选。并行审查三件事：慢 Tick 独占栈，骨骼 0/2/1 的依赖和成本，连续绘制可合并比例。实机串行。优先复用现有 [调用栈与逐帧工具](performance.md) 和 Render Lab。现有记录缺具体调用栈时才用同一街道触发一次针对性采样，检查对应构建及符号。首批验证约 5～11 人日，三项可并行准备。
2. **第二阶段，先落一个完整的并行任务。** 若骨骼或绘制准备确为关键路径，选实测等待最少且节省时间最多的一条做分块对照。以隔离开关保留旧路径。先验证原线程结果，再让工作线程算同一输入，比较后仍用原结果。只有依赖、安全和收益过关后切换消费者。若现有集合等待够用，就不引入新任务层。
3. **第三阶段，按证据分流。** 服务器仅拆已确认昂贵、可冻结输入的纯计算。顺序执行预算判断、随机、碰撞确认、AI 决策、事件和网络写入。渲染优先降低实际提交成本。只在就绪工作积压时调整池大小。整服异步独立试验，禁止与其他改造捆绑计分。
4. **第四阶段，验收并决定是否推广。** 每个候选先通过[快速验证](performance.md#日常快速验证)与[行为对照](official-compatibility.md#导演与游戏行为对照)。渲染加 [Render Lab](render-lab.md)。局部耗时不能换算成整帧收益。单场景筛查时对齐 Tick、活跃与可见感染者、输入、路线、脚本和画质，负载异常样本不用于归因。仅里程碑跑三场景交替 A/B。报告平均 FPS、1% Low、P95/P99、输入延迟和慢 Tick 分布，任一受控帧指标退化超过 5% 则不推广。无可重复收益也不替换旧路径。

目标数据流：原线程确定输入和依赖 → 帧内只读任务并行写独占结果 → 按原索引校验、提交或回退 → 单一材质回放线程 → GPU。所有跨帧工作必须有资源寿命依据。关闭实验时走原调度，禁止改 Tick、生成量、AI 更新间隔或画质换取提升。
