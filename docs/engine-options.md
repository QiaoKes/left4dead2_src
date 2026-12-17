# 引擎路线评估

2026-12-17。决策范围为 Windows x64、原生 DX11、保留旧 Mod 和现有协议、2K 高画质 150 只感染者移动射击 300 FPS / 1% Low 120 FPS。按[项目架构](architecture.md)评估，沿用[现有路线](roadmap.md)，本次没有更换引擎或引入外部代码。

## 结论与反转条件

保留 L4D2 的玩法、协议、资源和平台层。以渲染提交和模拟调度为边界改造引擎，按模块参考更新的实现。继续逐函数微调的收益已很小。整体迁移会先增加一轮兼容工作，当前看不到它消除这两个瓶颈的直接证据。

如果出现有明确授权、可复现构建的候选分支，同时有 Windows x64、原生 DX11、可工作的 L4D2 接口适配和同负载性能记录，重新估价。建议只给该分支一个隔离的可行性验证周期，先过下文的同场景检查。若目标改变为允许重制地图、离线转换全部 Mod、放弃旧协议，再单独评估 Source 2。

## CS:GO LTS 指什么

本次未确认 Valve 提供名为 CS:GO LTS 的公开长期维护引擎源码分支。以下分别评估可核对的对象。如果指私有或第三方版本，下面的构建编号和工程假设不能直接套用。

| 对象 | 查到的证据 | 可以借鉴的范围 |
|---|---|---|
| [CS:GO 独立应用 4465480](https://store.steampowered.com/app/4465480/) 与 App 730 的 csgo、csgo_legacy | 查询当日 [730](https://api.steamcmd.net/v1/info/730) 的两个分支均为 Build 12426195，[4465480](https://api.steamcmd.net/v1/info/4465480) 的 public 为 22100934。其 731～738 共八个 depot 的 public 清单 GID 与 730 的 csgo_legacy 逐一相同，Windows 732 均为 6314304446937576250 | SteamCMD 第三方元数据快照。构建号更新不能证明引擎代码更新。未比对所有安装选项、运行库或二进制，不能据此推断有可移植的 x64 DX11 后端 |
| [Valve Source SDK 2013](https://github.com/ValveSoftware/source-sdk-2013/tree/20709ee115380dea9bdab5da70243262d25ae1dd) | 2026-12-16 快照包含 HL2、HL2DM、TF2 游戏代码。核对[完整文件树](https://api.github.com/repos/ValveSoftware/source-sdk-2013/git/trees/20709ee115380dea9bdab5da70243262d25ae1dd?recursive=1)，src/engine 下无 cpp，缺宿主主循环和 StudioRender 实现 | 参考动画任务筛选、客户端和共享层。无法从此 SDK 直接取得新版 host.cpp 或整套驱动实现 |
| [Strata Source](https://stratasource.org/) | 官方说明面向已获许可的 Source 项目，不提供公开 SDK。[Engine 仓库](https://github.com/StrataSource/Engine) 是问题跟踪器 | 如取得分支与适用授权，再核查集成价值。不可把功能列表当成交付的源码 |
| [CS2](https://store.steampowered.com/app/730/) 与 Source 2 | 商店明确属于 Source 2。[独立资源解析器的类型表](https://github.com/ValveResourceFormat/ValveResourceFormat/blob/2715d0901065fb745f9468d356ce4d385d0a1b43/ValveResourceFormat/Resource/Enums/ResourceType.cs)列出 vmdl、vmat、vtex、vphys 等编译资源 | 可借鉴数据组织和工具分层思想。旧 MDL/VTX/VVD、VMT/VTF、BSP、脚本和物理兼容都需专门设计。工具的格式支持不证明运行时兼容 |

参考代码需逐项核对[Valve 的分发说明](https://partner.steamgames.com/doc/sdk/uploading/distributing_source_engine)及 [SDK 许可](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/LICENSE)。持有游戏、取得 SDK、获准使用完整引擎源码是三件不同的事。本评估没有假设已获得额外授权。

## 同属 Source 1 的兼容边界

| 头文件声明 | 本项目 | [AlliedModders CS:GO 头文件](https://github.com/alliedmodders/hl2sdk/tree/9cf2f325ea273559c7cae27b4f98518c18b8e322/public) | [Valve SDK 2013](https://github.com/ValveSoftware/source-sdk-2013/tree/20709ee115380dea9bdab5da70243262d25ae1dd/src/public) |
|---|---|---|---|
| BSPVERSION / STUDIO_VERSION | 21 / 49 | 21 / 49 | 20 / 48 |
| VEngineClient / VClient | 013 / 016 | 013 / 016 | 014 / 017 |
| VEngineServer | 022 | 023 | 023 |

CS:GO 是更接近的候选。相同的主版本给地图和模型复用提供了起点，仍需逐项核对 BSP 数据块、模型配套文件、碰撞、材质代理及挂载优先级。社区 SDK 是接口证据，无法证明零售 DLL 的完整 ABI。

一个具体边界是 [CS:GO usercmd.h](https://github.com/alliedmodders/hl2sdk/blob/9cf2f325ea273559c7cae27b4f98518c18b8e322/game/shared/usercmd.h#L143-L153) 的校验包含 aimdirection，[本项目命令结构](../src/game/shared/usercmd.h)没有该字段。即便两侧 WriteUsercmdDeltaToBuffer 签名一致，也要保留本项目的命令生成、校验、差量编码和服务端解析。此例本身不能证明某一线上包格式。整体迁移还会把 AI Director、NextBot、VScript、VPhysics、存档、Demo、Workshop 挂载和共存安装全部带入回归范围。

## 成本估算

以下为工程判断，以熟悉该分支的工程师人周计。统一比较到可在本机跑同一条训练路线、验证一张官方图和 73 包、检查输入及兼容回归的候选版。估算不含获取源码或许可的等待、不含全面联机和长期稳定性认证，也不承诺 300 FPS。各列按同一范围相加，不等于自然周。迁移行假定已获得完整可构建源树，不能满足时无法排定交付。

| 路线 | 构建、接口 | 模拟与游戏适配 | 渲染和资源 | 回归 | 合计 |
|---|---:|---:|---:|---:|---:|
| 当前分支，参考外部设计做两个定向改造 | 0.5～1 | 1～3 | 2～5 | 1～3 | 4.5～12 |
| 当前分支，大范围重写调度与绘制架构 | 1～3 | 4～9 | 5～12 | 3～6 | 13～30 |
| 整体迁入另一 CS:GO Source 1 分支 | 3～8 | 8～18 | 6～15 | 5～12 | 22～53 |
| Source 2 重建并保留旧内容入口 | 6～16 | 16～40 | 20～48 | 10～24 | 52～128，低置信度 |

第一行从现有可运行版本起步，复用现有脚本和离屏测试。第二行要重新确定多线程所有权、资源生命周期和所有 Pass 的提交顺序。第三行成本主要取决于是否已有可复用的 x64 DX11 和兼容接口。即使把第三行渲染和资源成本按零估算，其他三项仍有 16～38 人周。第四行最不确定，若无法提供旧资源直接加载能力，该方案与当前目标冲突。上述区间是工作包预算，缺乏同项目实际迁移样本，不能拿比例当作实测。

## 现有采样改变了哪些判断

[实测记录](performance.md#2026-12-17-实例提交与模拟慢帧)的无逐绘制计时 C204 为 184.5 / 91.3，CM206 为 168.9 / 91.4。单图平均间隔需从 5.42 降至 3.33 ms，减少 2.09 ms，约 38.5%。重 Mod 要减少 2.59 ms。单图最慢 1% 的平均间隔约 10.95 ms，需缩至 8.33 ms。按此前 x64 DX9 的 214.3 FPS 粗算，即使完全追平还有 1.33 ms 差距。

本次复用 CP201 和 CPT202 的原始 QPC 日志。将 PERF_DRAW 落在回放区间内的任务配到派发时所在的 EndFrame，仅保留战斗段每帧 1400～1599 次绘制，按派发帧的 tick 是否变化分组。空档指上次回放结束到本次派发。逐绘制计时有开销，不能与无探针间隔直接相减。

| 样本 | 跨 Tick | 帧数 | 平均绘制次数 | 批内 ms | 服务端 ms | 空档 ms | 回放 ms |
|---|---|---:|---:|---:|---:|---:|---:|
| CP201 | 是 | 71 | 1488 | 3.788 | 2.006 | 1.189 | 6.317 |
| CP201 | 否 | 303 | 1484 | 3.720 | 0 | 0.029 | 6.041 |
| CPT202 骨骼并行 | 是 | 127 | 1522 | 3.969 | 2.000 | 0.700 | 6.528 |
| CPT202 骨骼并行 | 否 | 520 | 1520 | 3.903 | 0 | 0.029 | 6.318 |

同一绘制区间内差异仍明显。仅按绘制次数筛选不能保证可见模型、三角形、伤口和 AI 行为完全相同。空档与服务端计时会重叠。CP201 总体平均空档仅 0.25 ms，即使理想消除，也难独自补上平均帧差距。GPU 3D 引擎约 52% 的低频采样不能排除短时间反压。两个瓶颈要分别验证。

## 优先借鉴和验证

1. **模型提交。** [当前 RenderPass](../src/materialsystem/shaderapidx11/native_draw.cpp)平均约 474 批仍有 1515 次绘制，约 627 次只复用了几何绑定。参照 [D3D11 实例绘制](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-drawindexedinstanced)，先统计相邻实例的索引范围、底顶点、纹理、常量、模板及裁剪状态。先选同几何、同状态、不透明、无变形的子集，独立保存骨骼、灯光、颜色和伤口参数。保留原路径处理透明、多 Pass、特殊 Mod。627 不能当作可合并次数。若命中少或上传抵消提交收益，结束该原型。
2. **模拟。** 从 [CL_Move 和 CL_SendMove](../src/engine/cl_main.cpp) 经 [服务端解析](../src/engine/sv_client.cpp) 对齐命令号、按键、角色位置、射击、弹药、击杀和预测修正。四次异步实验仅横移 7～9 单位，正常 367～373。先在串行路径测 AI、物理、脚本分项，再试只读准备任务并行，主线程按原顺序提交。输入、碰撞或脚本顺序发生偏移即停止该实验。
3. **动画。** [Valve SDK 的任务筛选](https://github.com/ValveSoftware/source-sdk-2013/blob/20709ee115380dea9bdab5da70243262d25ae1dd/src/game/client/c_baseanimating.cpp#L2777-L2904)排除有移动父对象和少于 16 根骨骼的部分候选。本地已有[父子链处理](../src/game/client/c_baseanimating.cpp)，只借鉴任务粒度和收益筛选。先统计提前生成但本帧没有消费的姿态数。保持附件、IK、命中和事件一致。
4. **GPU 与验收。** 用 [GPUView](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/using-gpuview) 对齐队列饥饿、驱动执行和 Present。每个原型建议基线和候选交替至少三组，记录帧时间、最慢 1%、真实移动与击杀。用同画质离屏和固定视角检查旧 Mod。只有可重复超出基线波动且无功能退化才合入。

建议先投入 3～5 人日做覆盖率计数、命令对齐与 GPU 队列采样，计入首行预算。若可合并比例很低，先处理状态提交与不可重叠的 CPU 工作。若仍缺大段预算，再评估重写渲染提交层。下一步以[进度页](progress.md#下一步)为准。
