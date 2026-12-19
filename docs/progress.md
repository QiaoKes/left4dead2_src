# 开发进度

## 当前状态

- 已记录[武器外观与资源归属](architecture.md#武器外观与资源归属)的设计边界。自定义武器只作架构预留，未实现或排期。

- [增强版 Steam 云配置](runtime-paths.md#增强版云配置)已启用。独立文件上传和同机空配置恢复通过。

- APEX 乌兹「探路宝宝」检视层已接入双手 IK。Dev 对照确认 T1、T2 握住弹匣，配套 L4N 音频包三条检视机械音返回音源编号，待试听。

- [武器与视野](weapon-presentation.md)已接入 Dev 源码。增强设置把准星页改名为“武器与视野”，分为武器设置和准星设置。新增世界 FOV 60–120（默认 106）、手模 FOV 45–100（默认 51）和机瞄方式。持枪手菜单项暂时隐藏，保留已有偏好。战斗反馈分为视觉反馈、音效设置和战斗统计三页。视觉页点击切换，单项循环。22 项保留，按页重置，音效页可分事件试听，统计页静态预览位置。

- 默认选择 COD MW3，缺包时使用 GVHBOX。默认准星改为蓝色倒 T 形，带中心点和描边。

- 增强设置改成四个同级标签，完成或 Esc 回到来源菜单。连杀提示高度开放 0–100%，不再避让统计。

- 连杀提示默认位于视口高度 65%，图标和数字缩至 90%，短暂高亮后降到设置不透明度的 75%。「战斗统计」可调高度。

- [战斗反馈预设](combat-presentation.md#击杀反馈预设)默认完整，三页反馈全开。Dev 已部署并带原 Mod 启动，配置回读为完整档。

- 战斗提示音提交已移到 FRAME_RENDER_START，移除跨批次固定冷却，密集命中保留叠音余量。已撤销低缓冲试验和菜单特殊分支，菜单与对局均恢复原生 100 毫秒默认值。带 Mod 短测见下方记录，未验收实际听感。

- 仓库首页默认[英文](../README.md)，顶部可切换到[中文](../README.zh.md)。两份说明包含字体和击杀音效目录。标签工作流已接入[双语发布稿](../.github/release-notes.md)，未发布新版本。

- 命中和击杀叉已改为亚像素抗锯齿，连杀和统计图标已统一抗锯齿并移除深色底板和偏移投影。默认逐击飘字、3 秒连杀。源码内置的 GVHBOX 已按通用音效包规范装入 gvhbox/，启动时扫描同级音效包，按目录名保存选择，支持 name.txt。[自定义音效规范](combat-presentation.md#自定义音效)包含离线转换方式。Dev 已部署，未启动游戏。

- “选项 → 增强设置”已接入自定义准星、击杀预设、三色统计和音效设置。击杀页恢复尺寸、持续时间、不透明度、动画、图标、连杀窗口和特感血环等可理解的 DIY 项，底层兼容参数仍由预设管理。本机支持逐击、飘字和血环，远端按原版数据降级。Dev 已部署，[实现与短测结果](combat-presentation.md#实现与短测结果)含音效缓存修复。

- [统一构建入口](build.md#日常增量)已验证 Dev 增量部署、启动模块检查、tests 离线回归与本地 Release 打包。本地 Release 基础清单 53 项，合并音效后 ZIP 共 183 项。游戏标签 CI 仍待下次版本发布验证。

- 教区第一关已完成进图后 5 分钟深度实玩，37,455 个有效 Present 间隔，平均 124.72 FPS、1% Low 51.53。持续低帧优先复查模型渲染与批次提交，单次 151 毫秒尖峰另查模拟和客户端。深度探针有额外开销。

- 此前低帧样本中，隔离副本的 `video.txt` 持久化为 `setting.mat_queue_mode 0`，这是本次低帧样本的主要可疑开关。相同 `c5m1_waterfront` 固定视角交替三轮，单线程平均 130.1～133.0 FPS、1% Low 68.6～72.6、P99 10.8～11.3 ms，队列模式平均 232.3～246.5 FPS、1% Low 123.9～134.2、P99 6.1～6.4 ms，实际线程模式稳定为 0 与 2。尸潮固定负载使用默认 `-1` 时平均 415.2 FPS、1% Low 156.8、P99 4.93 ms，存活 30～32。引擎和新建视频配置默认均为 `-1`，实玩入口不会覆盖该设置。新构建入口保留已有视频配置，发布 ZIP 不带视频设置。

- [自由实玩](performance.md#自由实玩)已支持保留认证的轻量和深度采集，诊断版使用优化 Release 和匹配符号。街道开关灯短测 2,693 个前台游戏帧均关联 GPU、绘制量和 Present，8 个慢帧能查看 Tracy 嵌套区间和源码。固定房间两对短测轻量平均 FPS 低 1.38%，样本波动大。

- 优化版 1440p 无 Mod 实玩前台 446 秒，平均 125.86 FPS，1% 低帧 36.20。主线程平均占用单核 93%，慢帧 GPU 忙碌时间较短，优先排查主线程。未定位具体函数或手电筒的独立影响。

- MSVC Release 默认开启跨模块优化。诊断版与正式版分目录构建，发布入口检查实际选项并拒绝诊断版。

- 战役下拉菜单按父面板可见范围上移，保留原行距和按钮位置。定位前先应用隐藏菜单的布局。隔离版 1440p 连续两次展开均为 y=525、高 915。关闭 Mod 仍能在 c14m1_junkyard 复现普通感染者白模，尚未修改渲染。

- [小地图](architecture.md#原生小地图)默认开启，入口已并入增强设置。底图采用分层渐变、双层轮廓和缓存门户路线，M 全图保持正交并避开血条。[统一字体](architecture.md#统一字体)支持本地 TTF 和 OTF。已按字族替换、逐字检查宽度。隔离版同时包含战役下拉修复，1440p 实机确认萝莉体在主菜单、子菜单、暂停菜单和预览中生效。[GPLv3 署名条款](../NOTICE)仅适用于明确标注且权利人授权的项目贡献。第三方材料沿用各自条款。

- Windows x64 仅在推送新标签时打包发布。V4 后的标签构建通过 Actions 独立存档复用编译缓存，主线不再重复构建。

- 已冻结 v0.4.0 开发里程碑，覆盖 x64 联机兼容和重 Mod 加载提速。冻结前复跑 79 项测试全部通过。真实跨图、长稳和共存 ZIP 仍待验收。

- 重 Mod 加载已消除同一次相对路径查找中的重复 VPK 扫描和路径拆分。隔离 c14m1_junkyard 首次进图 31.04 → 14.91 秒，重进 27.12 → 13.81 秒。各一轮顺序样本，未清系统缓存。按用户要求后续仅优化耗时，暂停窗口无响应专项。

- 补齐用户消息 64 `SavedConvar` 后，两次真实进服成功，但本轮商场地图没有收到该消息。隔离回环重放街道日志的 25 条消息全部登记，后续文本正常，断开时恢复 25 项。真实跨图仍待复验。

- 网络类表已对齐本机官方 2.2.4.3。两端离线复算的 SendTable CRC 均为 `0x7FEFF16D`。隔离版两次回环进入 c14m1_junkyard，另按用户本次授权加入公开非 VAC 服的 c14m2_lighthouse，随后换到四人合作服 c1m2_streets。加载仍出现可自行恢复的无响应，与此前 XInput 1.3 枚举等待分开追踪。

- 训练图金属墙蓝棕分界与地图内两张 HDR 环境贴图的切换吻合。两端保存的画质档不同，尚未验证同档表现。

- 第一阶段改动以 `8c50f3d6` 为对照。Win64 队尾竞争和任务计数已修，短时压力及街道审计通过。动画库共用通道映射和四路 Quaternion48 解码，客户端与服务器均受影响。
- PC 默认并行预处理独立普通感染者的渲染骨骼，可[手动回退](performance.md#日常快速验证)。导航高度差缓存和搜索提前结束限隔离验证，已删除索引堆原型，保留原开放表顺序测试。
- 移除异步服务器试验入口与输入 Tick 修改，恢复原有碰撞、导航、空间查询、动画混合、模型 LOD 和 DX11 提交行为。历史实验成绩不代表冻结版本。正式性能基线未更新。
- [重 Mod](mod-stability.md) 和 [共存安装](runtime-paths.md) 已做局部隔离验证。长稳、完整兼容和交付仍待验收。原版 73 包进图退出码 100 原因未明。
- HK416 在两端均缺少两个代理类型，另有法线路径多一层目录。枪身色差尚未归因。
- **暂缓** 74 项挂载的两次刷新分析。训练图首开曾测得单图 7.90 秒、只读 74 项 15.74 秒，未清系统缓存，也未实施刷新合并。

## 下一步

共存验收补测第二台电脑下载、离线编辑冲突及原版云文件保持不变。

自动测试暂停，等用户实玩反馈。后续核对准星与音效页恢复默认、缺少 MW3 时回退 GVHBOX。复核完整档密集命中时的音量、均衡档只播特感和首领击杀音、极简档仅显示击杀标记，以及三页独立恢复默认。重点核对乌兹抽匣、回位、检视切机瞄与三条机械音的时机和打断。后续扩展音频时先验证同名事件和同路径 WAV 的来源隔离。其他 L4N 扩展暂缓。

带 Mod 在“选项 → 增强设置 → 武器与视野”检查三个武器设置的即时保存和预览，再核对键盘页只显示一个机瞄键。带 Mod 复核 MP5 检视遮屏、乌兹静止瞄点和手模 FOV 45/100 的穿模。保留原生射击、分屏与指定自建非 VAC 服分列。

下次发布游戏标签时核对已认证下载、跨标签缓存、构建摘要以及安装后的音效识别。

带 Mod 复核视觉页单项循环、手柄导航、六个试听按钮的听感、菜单切换、Esc 退出与连杀高度自由调整，再确认关闭普通感染者击杀音后特感与首领仍有提示、恢复 100 毫秒后带 Mod 对局杂音是否消失，再核对连射听感、切图断音和帧时间，再核对音效包切换与命中和击杀去重，再核对带 Mod 战斗中 75% 反馈音量的可听性、最终峰值、连射回弹和特感红金分段叉和明暗场景里的透明底图标、短叉和爆头断口。如转向突快再现，核对焦点变化、鼠标位移和 HUD 灵敏度覆盖值。实玩另查霰弹枪扩散、特感血环、跨关统计和 Mod 布局。后续单独验收分屏、指定自建非 VAC 服降级、回本地和同负载帧时间。

分别验证 Debug、性能版、深度版和 tests-debug 的独立构建。检查各自的构建清单和实测模块，切回 Dev 时复用原目录。

用同视角、相似战斗负载在教区复验模型绘制批次、投射光与客户端慢帧，区分主线程工作、等待和 GPU 区间。普通版与深度版分开对照，不因单次尖峰改变导演逻辑。

用 C14 农村感染者核对 $disablevariation 和直接采样分支，比较手电开关、受伤与普通二代感染者的着色。单人战役下拉已复验展开位置，末两项的鼠标命中仍待单独核对。

复验字体切换、最小字号、保存重启、恢复默认与救援和保护提示中的 Tag mig hånden，再复验 1440p 菜单首项、恢复默认与街道全图朝向，确认终点位于左上、血条无遮挡。在相同前台视角交替测小地图开关的帧时间。再查首次显示开销、跨图清理、第三方战役多层导航与合并客户端的分发权限。后续引入第三方代码时对照 [NOTICE](../NOTICE) 核对来源、许可和原署名。

下次推送新标签前同步双语发布稿，发布后核对英文在上、中文在下，中间仅用横线分隔，两处配置链接均指向标签提交。确认仅运行一次打包，检查缓存存档及发布页的 ZIP 和 SHA-256 校验文件。再下次同工具链发版时核对跨标签命中和编译耗时。

优先对照骨骼开关下动态姿态、附件和 LOD 切换，覆盖换图与重 Mod，观察队列长稳。发现姿态或稳定性回退时以 `cl_threaded_bone_setup 0` 对照。寻路暂停扩展，跨图路径和随机调用顺序未验证前保持隔离。正式基线需恢复显示事件采集后再更新。

### 后续专项复验

- 在能发送 `SavedConvar` 的指定自建非 VAC 服打开 `-trace_savedconvar`，核对分发、后续消息与跨图恢复。验证同步变量回到默认值、本地设置不变。

- 仅在指定自建非 VAC 服复验跨端连续加入、换图、武器切换和实体同步，确认无类表拒绝或解码错误。加载速度复测保持相同挂载顺序，交错运行优化前后构建，记录首次与重进耗时及资源归属。

- 对齐两端画质和视角后，核对训练图墙面实际绑定的环境贴图、HDR 与反射开关。若同档差异仍在，再检查法线 Alpha 遮罩。

- HK416 固定光照与反射后区分法线路径与代理缺失。复验重复换图、重 Mod 资源归属和显存压力。

- 追踪仍有的 `running out of space: block size 16`，复测时保留相同挂载顺序和清场计数。gpu_level 与 mat_specular 的实际读回留到原版兼容专项。
- Workshop 发布前仍需验证真实断网、退订、大包中途断流和数百真实订阅，确认旧包可用、重连恢复和无脚本等待的菜单可操作时间稳定在 7 秒内。UI 另待 4K 回归。
- 对照剩余 Infected 高位的材质选择、采样器和灯光行为，排查 SpriteCard 的 TEXCOORD5 冲突并补充粒子像素对照。以原生 HLSL、原版编号及离屏画面对照通过为准。
- 继续验证单批顶点自然超限、连续模型贴花跨 LOD 回收、显存预算触发和重复解码次数。眼球及曲面细分专用路径仍单独验收。
- 在隔离目录重跑相同菜单和旅馆场景，核对双端物理打开差异和实际显示。正式分发前核实 FFmpeg 对应源码及依赖提供方式。
- 后续隔离联机测试保留认证与安全检查，不添加 `-insecure`，仅连接指定自建非 VAC 服，核对直启时有无超时。
- 核对 Windows 构建及下载包，再比较同一镜像上首次构建和后续缓存命中耗时。下次正式打标签时比对 Release 附件和构建产物摘要。
- 确认重复进图的资源增长及实际游玩影响。特感阵列和团灭探针保留失败证据，复现时记录实际角色状态。无可见退化证据时暂停逐像素追踪，保留[动态对照](render-lab.md#动态对照)工具。
- 共存版需补测 Steam 启动与双端切换，确认共享按键和 Mod 状态。冻结前用同一构建和着色器包验收全战役、旧 Mod 和隔离 ZIP。补测实际存档、插件选择、禁用恢复和天气变化。离线样包不覆盖 Workshop 同步或真实联机。

## 开发记录

### 2026-12-20 默认倒 T 准星与 COD MW3

- 按 Dev 配置设置准星形状 2、中心点开启、RGB 65/186/255，保留描边、线长 8、间距 5 和粗细 2。音效目录默认 HKS_CODMW3，旧存档保留原选择。
- tests 配置下 xmake build -j 6 engine 和 client、./build.ps1 dev engine 通过。核对 Dev 模块摘要，沿用 mods-no-20hud 和 DX11 启动。未运行自动场景。

### 2026-12-20 战斗反馈默认完整

- 新配置默认开启总开关，三页参数对齐完整预设。均衡保留底部统计，击杀音只播特感与首领，音量 60%。切换预设保留总开关、音效包和布局。同步 check-visual.ps1 的按页重置断言。
- tests 配置下 xmake build -j 6 client 和 gameui、./build.ps1 dev client 通过。核对 Dev 的 left4dead2/bin/client.dll 与 bin/gameui.dll 哈希。备份 build/before-full-20261220-010936.cfg 后，以 -readonlyaddons build/mods-no-20hud 和 DX11 启动，命令行补齐本机完整档。已核对实际加载模块和 config_x64.cfg。未恢复自动场景或试听。

### 2026-12-20 暂时隐藏持枪手菜单项

- 仅注释 enhancement_settings.h 武器设置数组中的持枪手一行，保留控制台和存档值。AK 适配暂缓。用 rg 核对数组计数、预设与当前配置，git diff --check 通过。游戏运行中，未部署或恢复测试。后续核对机瞄方式紧随武器视野，恢复默认不重置持枪手。

### 2026-12-20 武器定义与外观解耦

- 在[武器外观与资源归属](architecture.md#武器外观与资源归属)补充 Mermaid 架构图，区分原生路径、同模共存和自定义武器预留入口。

- 用 rg 核对武器姿态、模型、材质和声音查找入口，记录外观绑定、配套包解析、缓存失效和双实例验收条件。仅更新设计文档，未运行构建或游戏测试。下一次音频扩展用原生武器验证资源归属，无需实现自定义武器。

### 2026-12-20 启用增强版云配置

- 仅使用 Steam RemoteStorage 的 cfg/config_x64.cfg。早期读取前比较两端与上次同步内容，退出时等待本地写入并复核账号及云副本。冲突时保留本地并另存云副本。独立视频、启动脚本和原版云文件不参与。
- `./build.ps1 dev engine -Jobs 10` 通过。tests 配置下 `xmake build -j 10 render_tests` 和 `xmake run render_tests --gtest_filter=ConfigSync.*` 通过 3 项，覆盖首次同步、离线更改、冲突、隐私变量过滤和文件基本检查。
- Dev 使用 `-readonlyaddons` 只读挂载 mods-no-20hud，`+quit` 正常退出。Steam 日志 00:30:14 确认 AppID 550 上传 cfg/config_x64.cfg 成功。build/config-isolation-game 移开本地配置后使用同一引擎和挂载启动，恢复后与 Dev 同步前配置 SHA-256 完全一致，未触发重复上传。云开关读数保持 3。仅同机验证，尚未验证跨机下载、真实离线冲突和发行 ZIP。


### 2026-12-20 隔离增强版配置与独立云文件试验

- Dev 和安装版统一使用 config_x64.cfg、autoexec_x64.cfg、video_x64.txt。默认设置、早期读取、菜单和分屏写入使用同一规则。移除原版配置和喷漆的 RemoteStorage 读写、同步开关注册表回调和菜单入口。仅本机 Dev 手动复制此前恢复的个人配置，产品无迁移逻辑。
- `./build.ps1 dev -Jobs 10` 部署通过。独立副本 `build/config-isolation-game` 两次运行 `-localbaseline -testscript isolation.txt`，原版配置和启动脚本标记未执行，原版三个文件摘要不变，命名导出正常，重启读到 137。`./scripts/check-visual.ps1 -Scene weapon_menu -Width 2560 -Height 1440` 通过，见 `build/perf/weapon_menu-vis_603941751f`。运行 `node --test tests/runtime/build-profiles.test.cjs tests/runtime/check-runtime-layout.test.cjs tests/runtime/campaign-visual.test.cjs` 通过 29 项。
- 经授权在 AppID 550 用独立探针和随机文件名执行 write、read、delete、absent。Steam 日志显示上传和删除成功，跨进程内容一致，清理后不存在，见 `build/cloud-config-probe/verified.log`。未访问原版配置内容，未修改云开关。单机读回可能来自缓存，尚未验证跨机、离线冲突及官方客户端处理。未接入产品云同步，未复验安装 ZIP 和真实联机。


### 2026-12-20 乌兹双手 IK 与检视机械音

- 检视和机瞄使用原生 IK 上下文，混合时按前后姿态权重登记规则。相机附件读取失败时角度归零。独立音频脚本只补充本地允许的固定机械音。
- `./scripts/check-renderlab.ps1 -WithTests` 在 IK 改动后通过，含 244 项渲染测试。`./build.ps1 dev client` 部署后，`./scripts/check-visual.ps1 -Scene weapon_pose -SmgAddon $addon -UziSoundAddon $audio` 通过（20ac0e5d15、a58db81274），后者追加检视转机瞄与左手采样。MP5 用 -Mp5 通过（da47754e73）。修前 e8b4c2e8ce 的 T2 中断，首轮修后 023ba71b17 的 T2 超出取样窗口，两轮 T1 同周期可见悬空与握持差异。未试听、未复核最后一轮截图，按用户要求暂停。

### 2026-12-20 视觉反馈单项循环

- 点击预览切换特效，停留时只重复所选动画。关闭区分爆头、击中反馈后跳过对应类型。修改滑块保留选择。按用户要求恢复测试前含自定义字体的 Dev 配置，另存退出时配置。
- `./build.ps1 dev gameui -Jobs 10` 和 `./scripts/check-visual.ps1 -Scene weapon_menu -Width 2560 -Height 1440` 通过。核对 `build/perf/weapon_menu-vis_2d6b677f5e/feedback.jpg` 与日志，模拟点击序列 0、1、2、3，等待 1.18 秒仍为 3，随后点击到 4、0。测试结束配置摘要与备份一致。待带 Mod 手动检查。


### 2026-12-19 乌兹检视与手部 IK 排查

- 用 Node 调用 scripts/vpk-index.cjs 只读解析隔离 full-mods-20261219145857 中的 v_smg.mdl（CRC32 fda0036c）。三组 19/20、43/44、45/46 的主序列与层逐对比对，骨骼动画数据相同，主序列为 IK_RELEASE，层为相对 def_c_base 的双手 IK_SELF。
- 解码压缩 IK 位置及 def_magazine 轨迹。30 fps 下 T1 层 44 第 123 帧左手目标距待机约 17.4 单位，T2 层 20 第 277 帧右手约 11.7 单位。T1 第 118、123、128、133 帧左手目标与弹匣骨原点间距均约 4.24 单位。
- 用 rg 核对 terrorviewmodel.cpp、c_baseanimating.cpp 和 bone_ik.cpp。原生姿态先登记 IK，额外采样向 AccumulatePose 传 nullptr，未用检视层规则替换待机约束。本次只排查，未改客户端，未构建或做游戏内对照。

### 2026-12-19 战斗反馈三页与试听

- 沿用 Multiplayer.res 相邻行距，视觉、音效和统计分别保留 11、5、6 项。关联控件置灰保留数值，恢复默认只改当前页。主动切换预设仍跨页。右侧按页显示特效、六种事件试听、静态图标和统计位置。
- 运行 `./scripts/check-renderlab.ps1`、`xmake build -j 10 render_tests`、`xmake run render_tests '--gtest_filter=Combat*:FlyoutLayout.*'`，WARP 与 26 项定向测试通过。随后使用 `./build.ps1 dev client -Jobs 10` 和 `./build.ps1 dev gameui -Jobs 10` 部署试听和静态预览。
- `./scripts/check-visual.ps1 -Scene weapon_menu -Width 2560 -Height 1440` 通过。核对 `build/perf/weapon_menu-vis_7491f3899d` 的截图、六组控件状态和六次 66% 音量播放日志。COD MW3 的特感和首领缺音沿用回退。配置文件测试前后摘要相同。后续带 Mod 检查手柄导航、独立试听和对局听感。


### 2026-12-19 武器页行距修复

- 短列表曾将首行至完成按钮等分为五段。改用当前 Multiplayer.res 的相邻下拉框行距，恢复默认与完成跟随排列。其他子页保留原行距。
- `./build.ps1 dev gameui -Jobs 10` 已部署。`./scripts/check-visual.ps1 -Scene weapon_menu -Width 2560 -Height 1440` 通过，原版资源离线截图见 build/perf/weapon_menu-vis_d57211330c。武器页行距约 60 像素，准星与击杀页约 58 像素，音效统计页约 74 像素。四页均已查看，未复测 Mod 覆盖。

### 2026-12-19 武器与视野界面第二轮排版

- 子页签与内容列统一垂直节奏，恢复上一版视野预览。击杀反馈和音效统计合并为“战斗反馈”主标签下的两个子页，保留旧 `BtnDetails` 测试命令兼容。
- `./build.ps1 dev gameui -Jobs 10` 部署成功，gameui 校验摘要为 `997bf08ae313419eca46173b66230463b42f9015f713ff1c648676d8bba3dbac`。未重新截图验收。

### 2026-12-19 武器与视野设置

- 并行完成世界 FOV、手模 FOV、左右手镜像和增强设置。FOV 使用 16:9 水平角度 60–120，106 映射回原生 90，未改 GetFOV、散布、灵敏度或网络字段。手模沿用原生 `cl_viewmodelfovsurvivor`，每帧读取，暂停可实时预览。
- 左右手沿用 `BuiltRightHanded`、`AllowFlipping` 和原生附件反射，仅本地生还者单持枪启用。切换时清除手模与附加模型缓存，并补偿 `attach_camera`。机瞄保持一个键，方式设置移到武器与视野页。
- 运行 `xmake build -j 10 client`、`xmake build -j 10 gameui` 和测试配置 `xmake build -j 10 render_tests`，`xmake run render_tests '--gtest_filter=WeaponPose*:WeaponViewFov*:WeaponHand*:Combat*:FlyoutLayout.*'` 通过 48 项。尚未部署本轮 Dev，未实测左右手 Mod。

### 2026-12-19 机瞄按住与单按切换

- 保留一个机瞄键，在键盘/鼠标页增加机瞄方式，默认按住。核对原版和 3752206250 的编辑按键布局。未覆盖资源文件。
- Dev 配置分别运行 `xmake build -j 5 client` 和 `xmake build -j 5 gameui` 成功。tests 配置 `xmake build -j 10 render_tests`、`xmake run render_tests '--gtest_filter=WeaponPose*:Combat*:FlyoutLayout.*'` 通过 43 项。新增单按保持、再次退出、受阻清除、换弹取消测试。游戏运行中，未部署，菜单与按键待实测。

### 2026-12-19 检视与机瞄原生衔接

- 参考 ARC9 与 ARC9-COD2019 的动作组织。首次预测的实际开火和成功换弹交给画面时钟处理，修正预测时间领先导致的退瞄。加入反向过渡、连射混合、分枪型检视和机械音筛选。只改本地表现。
- 运行 `./scripts/check-renderlab.ps1`、`xmake build -j 10 render_tests`、`xmake run render_tests '--gtest_filter=WeaponPose*:Combat*:FlyoutLayout.*'` 和 `./build.ps1 dev client -Jobs 10`。WARP 清单 20261219-221916-664，41 项通过，Dev 校验 53 个文件。[街道短测及限制](weapon-presentation.md#隔离验收记录)分模型记录。末发和空仓换弹仅有规则测试。

### 2026-12-19 客户端检视与 Mod 机瞄首版

- 三项并行开发后统一审查键位、动画目录与骨骼混合，接入客户端状态控制、焦点清理、准星淡出和短场景。修正长检视淡入过慢、L4N 在 extend 上标记循环区间的解析。无新增网络字段或服务端动作。
- ./build.ps1 dev client -Jobs 10 部署并核验 53 项。在 tests 配置运行 ./scripts/check-renderlab.ps1 和 xmake build -j 10 render_tests，xmake run render_tests --gtest_filter=WeaponPose.*:Combat*:FlyoutLayout.* 通过 34 项，其中新增 8 项。
- ./scripts/check-visual.ps1 -Scene weapon_pose -SmgAddon $addon 两次通过，最终记录 weapon_pose-vis_883b4fb205，核对 client.dll 摘要、8 个动作状态与截图。未做全部 Mod、瞄线精度和真实联机验收。

### 2026-12-19 客户端检视和机瞄适配分析

- 核对 optionssubkeyboard.cpp 的追加键位入口。方案改用原键位列表，检视只由独立按键（默认 I）触发，五类动作与八项行为见[检视兼容范围](weapon-presentation.md#检视兼容范围)。机瞄独立绑定，不新增武器标签。仅更新设计，未改本地绑定。

- 追加读取 MDL 序列活动名，23 份中 8 份匹配四类候选 ADS 活动。更正 3716295002 的分类。复查 L4N 的 itempickup、helpinghand、fidget，取消无专用动作机瞄和校准编辑器计划。未验证动作实效。

- 用 git rev-parse、rg 和 ZipFile 核对 Skeeto、GVHBOX 与 L4N。用 Node 调用 scripts/vpk-index.cjs 逐包读取隔离 addons，检查 23 份 MDL 的本地序列、事件、附件与骨骼。乌兹和 MP5 有专用动作，六份模型共用相近瞄具骨骼坐标，尚未验证游戏内瞄线。
- 复查手模相机、投影时序、准星及击杀 HUD。纯文档变更，检查链接、锚点与 git diff --check，未构建或联机。

### 2026-12-19 独立音效资源预发布

- 已核对试听目录、回下载摘要与构建清单。资源更新未触发游戏工作流，Latest 仍为 v0.5.0-minimap-fonts。
- ./build.ps1 release -Package -SoundPacks <本地资源包路径> 通过 183 项 ZIP 回读校验，扩展条目逐文件与试听目录比对一致。node --test tests/runtime/build-profiles.test.cjs tests/runtime/check-runtime-layout.test.cjs tests/runtime/prepare-feedback.test.cjs 通过 20 项，actionlint .github/workflows/windows-release.yml 与 git diff --check 通过。未执行线上游戏发布、实际缓存复用或安装实测。

### 2026-12-19 增强设置标签与退出清理

- 共用同级标签和返回目标。关闭时同步释放 Esc 限制，隐藏 GameUI 时清理增强页面。预设保留自定义音效包与普通感染者击杀音开关。连杀高度开放 0–100%，仅防止边缘裁切。
- ./scripts/check-renderlab.ps1 通过，tests 配置 xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.* 通过 26 项。隔离副本 -localbaseline -testscript tabs.txt 验证五页、完成、Esc 及强制隐藏再打开，退出后注册页数均为零。首次测试副本残留 35 毫秒配置，后续同步至 100 毫秒并静音。./build.ps1 dev gameui 部署 53 项，tabs_final.txt 验证完整预设、100% 高度及退出。日志见 build/mix20check/game/left4dead2/console.log。未实测手柄和带 Mod 的菜单交互。


### 2026-12-19 连杀提示下移

- 新增 cl_killmarker_streak_y，范围 57–75%，默认 65%。预览和 HUD 共用高度计算与淡出。保留原准星、击杀叉、细倒计时线和底部统计，连杀提示自动避让调高的统计。
- ./scripts/check-renderlab.ps1 通过 WARP 基础检查，tests 配置 xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.* 通过 26 项，覆盖 720p、1080p、1440p、2160p 的位置、避让和亮度曲线。./build.ps1 dev client 部署 53 项，核对两份 DLL 后带 Mod 重开，保持 20HUD 和普通感染者击杀音关闭。未做多分辨率实机截图对照。

### 2026-12-19 普通感染者击杀音效开关

- cl_killmarker_common_sound 默认 1，仅过滤普通感染者击杀与爆头击杀提示音。独立非致死命中、特感、首领、视觉反馈和统计沿用原规则。两份 README 与战斗反馈文档已同步。
- tests 配置 xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.* 通过 24 项。./build.ps1 dev client 部署 53 项，已核对 client 和 gameui 的 DLL 哈希。Dev 使用 +cl_killmarker_common_sound 0 带 Mod 重开，保持 20HUD 关闭。菜单实际操作与尸潮听感交由玩家验证。

### 2026-12-19 恢复原生混音缓冲

- 玩家反馈 35 毫秒对局杂音多。撤销 snd_dma.cpp 的缓冲调整，Dev 的 cfg/config.cfg 恢复 snd_mixahead 0.1，启动不再指定缓冲。保留反馈提前提交和连续命中处理。
- ./build.ps1 dev engine 完成 53 项部署，已核对引擎 DLL 哈希、原生混音源码和 Dev 配置。带 Mod 重开并保持 20HUD 关闭。由玩家验证听感，尚不能确定杂音是否完全由欠载造成。

### 2026-12-19 菜单混音缓冲

- 35 毫秒旧记录在进入地图前多次欠载。Windows 常规与额外补混改用主菜单 100 毫秒下限，对局沿用归档值。Dev 的 snd_mixahead 已设为 0.035。
- build/mix20check/game 隔离副本使用临时探针。带 Mod 的 -testscript menu100.txt 在 5 秒菜单观察段没有欠载，首次混音有欠载记录。-localbaseline -testscript active35.txt 显示 100 → 35 → 100 毫秒，进图瞬间仍记录欠载。见该副本 left4dead2/console.log。移除探针后 ./build.ps1 dev engine 部署 53 项，git diff --check 通过。带 Mod 重开，保持 20HUD 关闭。实际听感由玩家验收，未做同负载帧时间对照。

### 2026-12-19 战斗反馈提交与混音缓冲

- 原 HudUpdate 在 Host 声音更新之后。改为 FRAME_RENDER_START 分屏合并确认信息，击杀优先，跨批次不再按时间丢弃。保留持续燃烧与同目标死亡去重。密集命中调整增益见[战斗反馈](combat-presentation.md)。
- 隔离副本 build/mix20check/game 使用 -readonlyaddons 和 -testscript mix20.txt、mix35.txt，街道脚本对同一目标连续 8 次非致死伤害后击杀，另有开枪。MW3 音量 75%，两次均提交 8 次命中和 1 次击杀。战斗标记区间内，20 毫秒有一次 254 帧音频欠载、前置左右声道合计 31 个采样帧越界，35 毫秒加重叠增益调整后无欠载、29 个采样帧越界。两次加载阶段均有欠载。日志为 build/mix20check/20ms.log 与 game/left4dead2/console.log。统计的是总混音，两个变量同时改变，不能据此归因或保证无爆音。
- 已移除临时探针。tests 配置 xmake run render_tests --gtest_filter=Combat* 通过 21 项，./build.ps1 dev client 部署 53 项。Dev 带原 Mod 清单副本关闭 20HUD，以 +snd_mixahead 0.035 重开。未测端到端声延迟、远端、分屏及同负载帧时间。

### 2026-12-19 动态音效包目录

- 引擎在客户端初始化时发现音效包，客户端与 GameUI 使用同一份只读列表。旧槽位迁移到文件夹名，每页 8 项，选中后按需缓存。已更新两份 README、发布稿和[规范](combat-presentation.md#自定义音效)。
- `./build.ps1 dev client` 通过，清单 53 项。tests 配置下 `xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.*` 通过 22 项。隔离副本 `-localbaseline -testscript packcheck.txt` 退出码 0，见 build/pack-smoke/game/left4dead2/console.log。内置包及十个自定义包被识别，缺少或损坏 hit1 的两个包被跳过。中文标签、旧槽位 2、无效包回退及第 2 页的 Set7 均通过控制台验证，保存配置记录 Set7。
- 修正翻页后焦点可能落到隐藏行的问题，`./build.ps1 dev gameui` 通过。重启隔离副本后恢复 Set7，通过 Test_MinimapMenu 打开详情页并连续翻页，试听仍为 Set7，选择后变为 Test Pack，进程退出码 0。仅验证提交样本和播放 GUID，未实听或实战。

### 2026-12-19 双语首页与发布说明

- README.md 为英文入口，README.zh.md 为中文入口。补充安装、字体、击杀音效及菜单路径。工作流从版本库读取发布稿并随构建产物传给发布任务。
- 本地用 actionlint、PowerShell 发布稿转换、Markdown 链接与锚点检查和 git diff --check 验证。未推送标签或更改线上 Release。

### 2026-12-19 统一内置和第三方音效包

- 内置 gvhbox/ 与 custom1/ 至 custom4/ 共用事件文件名、name.txt、预缓存和回退逻辑。缺少 kill.wav 时普通击杀轮换命中音。核对哈希后将旧 Dev 平铺文件移到 build/gvhbox-flat-backup，未触碰用户槽位。
- `./build.ps1 dev client` 和 `node scripts/check-runtime-layout.cjs dev` 验证 53 项，PowerShell 目标路径检查通过。tests 配置 `xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.*` 通过 20 项。Node 的 prepare-feedback、check-runtime-layout、build-profiles 通过 19 项，含内置包导入后逐文件比对。尚未实机试听和复验发行 ZIP。

### 2026-12-19 恢复 GVHBOX 默认音效

- 已撤下两套原创样本并移出 Dev 和源素材目录。保留自定义包编号，菜单支持读取 UTF-8 的 name.txt。更新导入工具和模板。未装配 Hit_Kill_Sounds 中的商业游戏音效。
- `./build.ps1 dev client` 验证 50 项，`Get-FileHash` 核对 10 个原声 WAV 与 GVHBOX 仓库一致。tests 配置 `xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.*` 通过 20 项，Node 的 prepare-feedback、check-runtime-layout 和 build-profiles 通过 18 项。未启动游戏，下一步检查菜单显示名、试听和持久化。

### 2026-12-19 独立音效预设与个人音效包

- 退出旧音效装配，保留图标许可。内置两套原创音频，四个自定义目录不参与打包。修正上一版依赖两类服务端本地 hurt 事件造成的漏读，改为客户端更新时读取本机队列，和原版死亡事件合并。
- `./build.ps1 dev client` 部署 64 项。tests 配置下 `xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.*` 通过 20 项，`./scripts/check-renderlab.ps1` 通过。Node 运行 check-runtime-layout、build-profiles 共 16 项通过。修正测试构造的立体声样本帧长后，`node --test tests/runtime/prepare-feedback.test.cjs` 两项通过。尚未实机试听、联机或复验 Release ZIP。

### 2026-12-19 按 GVHBOX 做配置减法

- 击杀页只保留总开关、三档预设、爆头区分、击杀音效和底部统计。命中详情只保留击中反馈、伤害数字、击中音效和音量。尺寸、透明度、动画、连杀窗口、血环和统计布局由预设管理，连杀窗口固定 3 秒。
- 预设逻辑沿用 GVHBOX 的稳定组合，音量默认 50%。client 与 gameui 增量编译通过，./build.ps1 dev 部署完成。使用 +snd_mixahead 0.05 重开，未替用户实战测试。

### 2026-12-19 恢复详细 DIY 菜单

- 按用户要求恢复击杀反馈的详细配置。增加反馈大小、持续时间、不透明度、动画、击杀图标、连续击杀、连杀时间和特感血环。命中详情增加底部统计高度与大小。保留音频素材、内部兼容缩放和会破坏整体比例的底层参数由预设统一管理。
- `./build.ps1 dev gameui` 通过，耗时 8.265 秒，部署清单 50 项。未启动游戏做界面实测，待用户短测菜单布局。

### 2026-12-19 反馈事件驱动与音效分层

- 参考 GVHBOX 保留普通命中 8 个变体、爆头专用音和特感击杀专用音，不增加普感额外击杀音。将本地伤害桥接从 HUD `ShouldDraw` 轮询改为监听 `infected_hurt`、`player_hurt` 和击杀事件后即时消费，跨线程数据仍由引擎桥接缓冲保护。
- `xmake build -j 8 game_runtime` 通过，随后 `./build.ps1 dev client` 通过，清单 50 项，客户端已部署。未进行长时间实战测试，待用户短测命中时序和声音清晰度。

### 2026-12-19 反馈音频时序排查

- 用户反馈命中音有沉顿感。原始 WAV 起音约 2.5 ms，未发现素材前置静音。当前配置 snd_mixahead 为 0.1 秒，这是已确认的输出缓冲来源。未改配置文件，本次启动临时使用 +snd_mixahead 0.05，代码和音色保持不变，待实战比较。



### 2026-12-19 恢复 GVHBOX 原始音频链路

- 用户反馈声音发闷、发糊。定位为上一版离线压限和自定义双声缓冲改变了 WAV 瞬态。已撤回 src/engine/audio/private/snd_dma.cpp、snd_mix.cpp 和 snd_sfx.h 的自定义改动。
- 音效恢复为 GVHBOX 原始 44.1 kHz WAV，路径使用 sound/reborn/loud 以匹配原版 LOUD 混音组，客户端使用单次 EmitSound，音量直接取 cl_killmarker_volume，不改音高。部署前后 hm_body_3 和 hm_head SHA-256 一致。./build.ps1 dev 通过，已带原 Mod 重开。未自行实战听音。

### 2026-12-19 五档平切标记与音量保护

- 菜单和 HUD 按 1440p、大小 14 的设计比例绘制，命中用细短叉，特感恢复上下金条。GVHBOX 的普通、爆头、特感音沿用原轮换，75% 和 100% 同帧播两份，按声道剩余余量只限制提示音。见[战斗反馈](combat-presentation.md#实现与短测结果)。
- ./build.ps1 dev 通过，build/combat-five.log 记录 50 项部署。tests 配置 ./scripts/check-renderlab.ps1 通过。按斜臂投影修正旧的 1080p 长度断言后，xmake run render_tests --gtest_filter=CombatHud.* 通过 12 项，含音量档位、正负峰值与五档尺寸。按用户要求直接带原 Mod 重开，未自行实战测试。下一步核对实战中同帧双声、峰值及反馈手感。

### 2026-12-19 命中节奏与 GVHBOX 音效处理

- 中心标记独立于连杀条，普通、爆头、特感分开限频，高等级保护 50 毫秒。特感双叉沿用同一张抗锯齿纹理。离线处理原 WAV，运行时使用 LOUD 组，详见[专题](combat-presentation.md#实现与短测结果)。
- tests 配置 ./scripts/check-renderlab.ps1 通过，xmake run render_tests --gtest_filter=CombatHud.* 通过 10 项。node --test tests/runtime/build-profiles.test.cjs 通过 6 项，node scripts/master-combat-sounds.cjs ../l4d2-combat-refs/L4D2-Damage-Kill-HUD-Hitmarkers/src/hitmarker/assets/sfx --check 核对 10 个样本。
- -readonlyaddons -testscript cuecheck.txt 隔离街道短测通过，build/soundcheck_1797672459002/game/left4dead2/console.log 记录输出前信号。发现少量峰值后降低输入增益，./build.ps1 dev 编译部署。未复测最终峰值、实战听感、远端与帧时间。

### 2026-12-19 恢复 GVHBOX 原声与默认值

- 默认值及均衡、完整预设用逐击，极简隐藏数字。三档均为 3 秒，保留已有配置。混合飘字后续再做。
- 隔离副本 -readonlyaddons -testscript cuecheck.txt 验证带 Mod 的命中、击杀有最终混音差值，测试使用的合成音已撤销，移除临时诊断。最终版按 GVHBOX 的 NextSoundPath 和 BuildPlayCmd 轮换并在 75% 同帧播两份，不再变调。保留原生本地音效通道与 60 毫秒合并。未实听最终版本。
- ./build.ps1 dev 成功，build/combat-original.log 含 50 项清单。Get-FileHash 核对部署的 10 条 WAV 与参考仓库 src/hitmarker/assets/sfx 一致。带原 Mod 重启，后续核对实战可听性。

### 2026-12-19 本地反馈音效与转向排查

- Dev 下 xmake build -j 8 engine 和 client 通过。隔离副本用 -localbaseline -testscript cuecheck.txt 跑街道短测，临时混音探针结果见[专题](combat-presentation.md#实现与短测结果)。撤掉探针并重新链接，./build.ps1 dev gameui 完成部署。核对三份 DLL 哈希及进程模块路径，恢复原只读 Mod、2560×1440 和 fps_max 300。
- 用户反馈转向突快。退出前保存配置为 sensitivity 3、m_yaw 和 m_pitch 均 0.022、m_customaccel 与 m_rawinput 均为 0。副本使用 -nomouse，未记录异常当时的焦点和输入，不能确定原因。未调整鼠标设置。

### 2026-12-19 命中和击杀标记抗锯齿

- 命中叉、击杀叉和爆头分段按像素覆盖率渲染，保持中心留空和原有颜色。四向复用一条斜臂的四个亚像素位置，动画只移动斜臂和调整透明度。
- Dev 配置 xmake build -j 8 gameui、xmake build -j 8 client 通过。tests 配置 ./scripts/check-renderlab.ps1 和 xmake run render_tests --gtest_filter=CombatHud.* 通过 8 项。build/hit-aa/preview.png 用软件绘图接口调用实际标记代码，对照 1440p 两种背景、五种标记。沿用已安排的退出部署，未重启游戏，GPU 实机观感待验收。

### 2026-12-19 连杀与统计图标抗锯齿

- 统一使用透明图集，替换连杀骷髅和倍率的实色扫描线。保留倒计时细线及淡暗边，取消底板和厚投影。按尺寸缓存，图标动效不再触发缩放。
- Dev 的 xmake build -j 8 gameui 和 xmake build -j 8 client 通过。MSVC 编译 build/hud-aa/preview.cpp，用软件绘图接口调用两组实际图标代码，检查 1440p 明暗背景下 ×4 和 85/2/0 的边缘。当前游戏未重启，实际 GPU 画面待验收。

### 2026-12-19 本地逐击、三色统计和音效缓存

- ./build.ps1 dev 完成隔离部署。tests 配置 ./scripts/check-renderlab.ps1 和 xmake run render_tests --gtest_filter=Combat*:FlyoutLayout.* 通过，16 项覆盖扩散、击杀、分类和布局。
- 720p -localbaseline -testscript 使用 tests/runtime/combat_feedback.txt。首轮 build/feedback_165621 复现 WAV 缓存缺项和诊断开关被隐藏。修正后 build/feedback_170004 一次复核，试听、命中、击杀 GUID 为 13、87、93。脚本伤害 1 和 49，累计 50，计数一次。两轮正常退出，隔离 config.cfg、video.txt、videodefaults.txt 已恢复并核对哈希。
- 未实听、未重现偶发吞弹，未跑长基准或真实联机。按用户要求暂停吞弹排查，诊断默认关闭。

### 2026-12-19 战斗反馈复核

- Get-Content build/feedback-deploy.log 确认预设版已部署。用 git diff 和 rg 核对客户端、武器和原生报告；Node 读取 Dev 的 modevents.res 和十个 WAV。两类受伤事件均为服务端本地事件。实际击杀静音和疑似吞弹尚无逐枪证据，未运行游戏或测试。
- 本次只更新报告。下一步以能分别识别结算、事件、HUD 和播放环节为准，原版联机保持缺事件降级。

### 2026-12-19 击杀反馈预设

- 标记样式替换为三套反馈预设，统一收尖造型。总开关独立，关闭时保留静音预览。合并大小和缩放，保留旧尺寸换算，更新几何测试源码。
- Dev 下 xmake build -j 8 gameui 和 xmake build -j 8 client 通过。已安排运行中的 Dev 退出后执行 ./build.ps1 dev gameui。按用户要求未运行测试或启动游戏，部署及菜单联动待确认。

### 2026-12-19 准星预设与绘制开销

- 保留原九色并补齐七个预设，菜单支持悬停预览和一键恢复原版色。非圆环准星跳过 HUD 圆环查找，矩形批次缩至每层五个。动态圆环仅在有效边带计算距离，复用纹理时按当前范围更新。
- Dev 配置下 xmake build -j 8 gameui 和 xmake build -j 8 client 通过。沿用已安排的退出后部署。按用户要求未运行测试或启动游戏，尚无帧率对照数据。

### 2026-12-19 圆环准星抗锯齿

- 预览和实战共用按像素距离生成的透明遮罩。内外侧和描边共同计算覆盖率，动态半径保留到 1/16 像素，缓存归各视口和预览面板所有。
- Dev 配置下 xmake build -j 8 gameui 和 xmake build -j 8 client 通过。沿用当前游戏退出后的统一部署任务，未启动游戏或运行测试。已同步圆环覆盖率测试源码。

### 2026-12-19 准星取色盘和增强首页布局

- 复用原生 HSV 转换、VGUI 渐变与鼠标捕获，新增九色预设和当前色值。首页行距改为 24 个布局单位，列宽从 360 缩至 260，完成按钮跟随列表。修正滑块头文件防重复包含宏。
- Dev 配置下 xmake build -j 8 gameui 通过。保留用户运行中的游戏，单次等待进程 28396 退出后运行 ./build.ps1 dev gameui，不启动游戏。未做实机验收。

### 2026-12-19 分级击杀反馈与视口缩放

- 并行开发标记绘制、事件和菜单，整合骷髅与连杀条、原生批量绘制和准星自适应。参考 GVHBOX 的图标与音效分级，参考 Skeeto 的连杀时间窗和连续反馈。未引入外部执行模块。装配新增十条 WAV 及 MIT 许可。
- ./build.ps1 dev 成功，清单 50 项，已部署隔离 client 和 GameUI。按用户要求未运行游戏、GoogleTest 或 Render Lab。已更新连杀和多分辨率单测源码，未验证视觉效果、音频、帧时间、安装包与联机。

### 2026-12-19 统一增强设置、准星与击杀反馈

- 主菜单和暂停菜单的选项只加一个入口。新增两页实时预览，复用小地图和字体原有页面。准星支持原版、十字、T 形、点和圆环。本人确认击杀按视口显示，爆头可区分，声音可关。后续将矩形按颜色批量绘制，增强首页显示当前设置摘要。
- 已运行 ./build.ps1 dev client、./build.ps1 dev gameui 和 ./build.ps1 dev。早期版本 ./build.ps1 tests 通过 11 组 Xmake 测试、分析与 Render Lab，含 4 个 CombatHud 用例。隔离 Dev 用[菜单脚本](../tests/runtime/combat_menu.txt)和[街道脚本](../tests/runtime/combat_feedback.txt)在 720p 打开四页、调整圆环与时长、恢复击杀默认值，确认脚本归属本人的普感死亡出现短叉。保留认证，测试后恢复隔离配置。
- 最后批量绘制与首页摘要已编译部署。1440p 自动菜单脚本进入单人游戏，未验证目标页面。用户接手实机验收。不将早期结果视为最终版全量验证。暂停菜单、重启持久化、特感与爆头音效、分屏、性能和真实联机未验收。未实现非致死命中或伤害数字。

### 2026-12-19 战斗反馈与第一人称武器调研

- 在仓库外用 `git clone` 获取 GVHBOX 和 Skeeto，分别核对 61d43bb 与 ff295f8。用 `Copy-Item` 和 `Get-FileHash` 留存本机工坊 3558049615，按 ZIP 只读检查 L4N 文档和模型标注。未安装或运行参考包。
- 用 `rg` 追踪事件、准星和武器姿态，用 Node 调用 `scripts/vpk-index.cjs` 读取 Dev 的 modevents.res 和五份 MDL。确认两类 hurt 事件不走网络，infected_death 发送端未写 infected_id，五个样本未见专用检视序列或明确瞄线附件。结果、样本校验值和工期估算见[报告](combat-presentation.md)。
- 按最新要求保留纯客户端基础功能，新增可选本地服务端只读伤害通道设计。用 `rg` 与 `Get-Content` 核对回环状态、普感与 Witch 受伤、特感伤害字段及临时生命值衰减。用 Node 读取 modevents.res 并用 `rg` 核对 player_hurt_concise、bullet_impact 与 zombie_death 的适用范围，均无法提供通用逐击确认。加入其他服务器时无需对方安装组件，另验离服后恢复本地增强。
- 纯文档变更，检查新增链接、锚点和 `git diff --check`。未构建、启动游戏或验证实机事件、动画、性能与联机。

### 2026-12-19 统一编译、部署和发布

- 先将原有改动分四次提交并推送至 `cb3d3d47`。根目录脚本统一配置、依赖、增量部署和标签 CI，保留旧 Win64 入口转发。正式版保留 LTCG，Dev 使用增量链接。SM5 复用前核对输入和归档摘要。
- `./build.ps1 dev client -PrepareGame` 生成 39 项及 30 个增量链接文件。损坏隔离 client.dll 后检查失败，再构建只修复该文件。临时改动小地图帮助文本后重编 14.94 秒，恢复源码重编 14.81 秒，只更新客户端。空构建由 29.62 秒降至 13.82 秒，同期还有发布构建，耗时仅供参考。
- `./build.ps1 play client` 在 PID 26120 核对 31 个加载文件。运行中重复部署被拒绝。新视频配置为 -1。正常关闭未退出，已单独结束此测试进程。
- 早期构建缺少新版完成记录，预检拒绝打包。用 `./build.ps1 release -Package -Jobs 8` 重跑通过 16 项发布前测试和 39 项 ZIP 复核。标签工作流 YAML 解析通过。
- `./build.ps1 tests -Jobs 8` 配合 Dev 隔离目录的 `L4D2_CONTENT` 和 `L4D2_TEST_MEDIA`，11 个目标共通过 346 项 GoogleTest，缺 Mod 姿态和字体样本跳过 2 项，另有 3 项禁用。WARP 离屏通过。Python unittest 的 performance 61 项、renderlab 121 项和 Node runtime、resources 69 项通过。未推送标签，未验证远端缓存命中及全部配置的实编与实机。

### 2026-12-19 教区五分钟深度采集

- 用户指定 5 分钟。深度模式上限改为 300 秒，执行 `python -B scripts/play_capture.py --mode deep --seconds 300 --output build/perf/play-audit/five-min`。进图开始计时，游戏继续运行。修复 Windows 隐藏控制台附加问题，本次用独立辅助进程发送 Tracy 保存信号，修改后完整停机流程未另起一局复测。`python -B -m unittest discover -s tests/performance -p "test_play*.py"` 11 项通过。
- c5m1_waterfront 前台游戏 37,482 帧，37,456 帧匹配 Present，37,475 帧有 GPU 查询，主日志 3,352,780 条无丢失。128 MiB 慢帧副本达到上限，报告使用完整 events.log。292 个间隔超过 16.67 毫秒，4 个超过 33.33 毫秒。第 11072 帧 Studio.Meshes2 区间自身累计 14.87 毫秒，第 24237 帧 Sim.Director 66.14 毫秒，第 29105 帧 Host.Client 56.45 毫秒。不同帧不相加，区间含未细分调用与等待。自由跑图开关灯时视角与敌群不同，不能推算独立成本。未做跨图或长稳验收。

### 2026-12-19 材质队列模式复验

- `./scripts/measure-perf.ps1 -Scene waterfront -WaterfrontQueue 0/-1 -Warmup 24 -Seconds 15 -Uncapped` 在同一固定视角交替运行三轮。单线程三次平均 130.553、133.014、130.065 FPS，队列线程三次平均 238.680、232.262、246.485 FPS。所有样本相机、画质和线程模式校验通过。
- `./scripts/measure-perf.ps1 -Scene horde -Warmup 24 -Seconds 15 -Uncapped` 使用默认 `mat_queue_mode -1`，平均 415.188 FPS、1% Low 156.796、P99 4.9291 ms，尸潮存活 30～32，线程模式为 2。该样本用于确认真实负载路径，不能替代跨地图长稳和联机验收。
- 核对 `CMaterialSystem`、`CreateDefaultVideoKeyValues()` 和 `play_capture.py`。源码默认与新建配置均为 `-1`，采集入口不改值。隔离副本的 `0` 来自持久化配置。新增 queue 配置回归检查，`python -m unittest tests/performance/test_play_capture.py` 通过。Release staging 脚本会保留其他视频设置并将 `setting.mat_queue_mode` 写为 `-1`，当前 Release 输出目录已同步修正。

### 2026-12-19 NAV 小地图通用视觉调整

- 明确小地图只依赖 NAV 时不把无 NAV 区域解释成建筑。调整 `Tile::Update()` 的通用配色，使背景保持安静的蓝黑色、上下楼层降低对比度、当前楼层使用更清晰的蓝灰色，并保留当前楼层边界高光。未引入 BSP 解析或地图专用 overview 资源，第三方地图仍只需有效 NAV。
- 使用 `C:\Users\admin\AppData\Local\l4d2-build\xmake\xmake\xmake.exe build -j 6 render_tests` 完成重编。`build/windows/x64/release/render_tests.exe --gtest_filter='Minimap*'` 的 9 项测试全部通过。尚未实机复看不同楼层、室外大地图和无 overview 第三方地图。
- 小地图纹理的 NAV 层改为自带低透明度，背景保持不透明，恢复冷灰蓝配色。按 M 展开时不再强制 100% 不透明度，改为与 `cl_minimap_opacity` 共用设置。对应 Minimap 9 项回归测试通过，尚未重编客户端进行实机确认。

### 2026-12-19 实玩追踪重构与验证

- 统一隔离脚本与实玩诊断的计时入口，保留认证。轻量采集复用 Tier0 事件、DX11 异步计时和 PresentMon，深度另加 Tracy 与符号校验。保留旧日志回放、VProf 和专项脚本，暂停线程采样不用于实玩。常规包拒绝 Tracy DLL 和带旧栈采样器的引擎。战斗标记仅按普通感染者攻击状态估算。
- `xmake f -y -p windows -a x64 -m release -o build --game=y --tests=y --sdk_checks=y --perf_symbols=y --client_trace=y --simulation_trace=y --release_ltcg=y` 后执行 `xmake build -j 8 game_runtime`。首轮编译过程中新增导出，启动器链接失败，重编 Tier0 后成功。`./scripts/check-analysis.ps1 -RenderLab` 通过 255 项 GoogleTest、59 项 Python、63 项 Node 和 Render Lab。外部模型样本及本地宽字体测试跳过，3 项禁用。
- 在 `build/perf/play-audit` 保存本机结果。`python -B scripts/play_capture.py --mode deep --verify --seconds 100 --output build/perf/play-audit/deep1` 街道两次切灯，事件 261,552 条无丢失。加载期有未标记提交，实玩 2,692 个连续间隔。关灯和开灯绘制次数中位数 297 和 396，CPU 渲染阶段 5.15 和 6.35 毫秒。深度采集与测试构建有重叠，不作为正式性能对照。
- `./scripts/measure-perf.ps1 -Scene room -Warmup 8 -Seconds 12 -Uncapped` 按关闭、开启、开启、关闭顺序切换 `-PlayOverhead`，1440p 8× MSAA，平均 FPS 529.91、553.99、513.26、552.25，1% Low 235.84、251.22、230.81、236.82。四轮无失焦，轻量两轮事件无丢失。仅测引擎探针，未包含外部实时窗口处理，不能据此断言所有场景满足 2% 目标。

### 2026-12-19 采集系统重构交接

- 用 `git status --short --branch`、`git log -3 --oneline` 和 `rg` 核对入口、历史 Tracy 实验与当前限制。整理八项验收，检查新增链接、锚点和 `git diff --check`。仅规划，未构建或重新采集。

### 2026-12-19 优化版实玩低帧诊断

- D 盘独立优化版使用 `-localbaseline -windowed -noborder -w 2560 -h 1440 -novid +fps_max 300`。DX11，配置为 8× MSAA、mat_queue_mode 0。用 `build/tools/PresentMon.exe --process_id 13316 --session_name Play13316 --qpc_time --no_console_stats --terminate_on_proc_exit --timed 900 --terminate_after_timed --output_file frames.csv` 采样，第二段会话 PlayNext13316 输出 next.csv。另按约 500 毫秒间隔记录线程 CPU 时间。
- 本地 `build/play-13316-104036` 中执行 `python summary.py`，按 QPC 去重并排除后台与焦点切换前后各 0.5 秒。56,186 帧中 99 帧超过 33.33 毫秒，这些帧 GPU 忙碌中位数 3.24 毫秒。第 85–100 秒平均 63.08 FPS，平均帧时 15.85 毫秒，GPU 忙碌 3.45 毫秒。未区分菜单、加载与战斗，未采集调用栈，未做同场景版本对照，不计入正式基准。

### 2026-12-19 默认开启 Release 链接时代码生成

- 用 `xmake f -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y` 分别追加 `-o build --ccache=y --release_ltcg=n` 和 `-o D:/L4D2Reborn-opt-2f3c8110/build --ccache=n --release_ltcg=y`，均通过 `xmake build -j 6 game_runtime`。优化版 render、foundation、runtime、vphysics 合计 298 项通过，1 项跳过、3 项禁用。最后本地 build 配置切回开启。
- 前台基准脚本移除关闭认证的参数，解限条件改查 `+sv_lan 1` 并保留本地测试脚本等限制。用 `python -m unittest discover -s tests/performance -p 'test_crowd_routes.py'` 和同目录 `test_perf_compare.py` 验证，7 项通过。后台诊断仍有旧参数要求，本次未用。
- 关闭 Mod，DX11 1440p 8× MSAA，运行 `./scripts/measure-perf.ps1 -Stage D:/L4D2Reborn-opt-2f3c8110/game -Scene room -Seconds 15 -Uncapped`。每版两轮均值 521.10 → 533.86 FPS，1% Low 189.11 → 204.18。固定尸群各一轮 233.63 → 239.78 FPS，1% Low 71.94 → 71.39。移动战斗路程和正面敌人数不同，排除。仅短测，未验证长期稳定性。

### 2026-12-19 精简项目首页

- README 增加功能、徽章和下载入口。许可范围及 GPLv3 第 7(b) 条署名要求移至根目录 NOTICE，更新 16 个源文件和测试文件的注释、导航致谢和文档链接。LICENSE 及既有标签保持不变。
- 用 Python 对照 Git 中的文件核对条款、源码正文和本地链接，运行 `git diff --check`。本次只调整文档和注释，未重新构建游戏。

### 2026-12-19 GPLv3 署名范围

- README 说明本地开发和测试用途、原游戏与第三方权属，保留 GPL-3.0-only。第 7(b) 条列明项目集体署名和导航改编署名。16 个小地图、字体、下拉布局相关源码和测试文件增加条款指引。保留上游声明和 LICENSE 原文。
- 用 Python 对照 `git show HEAD:<path>` 检查代码正文、上游署名和许可证，核对 README 本地链接和章节锚点，运行 `git diff --check`。仅修改文档和注释，未重编客户端。未变更 v0.5.0 标签，未核定合并客户端的再分发权限。

### 2026-12-19 首次展开战役与 C14 白模排查

- 隐藏菜单首次定位时尚未按 PnlBackground 定尺寸。FlyoutMenu 在下拉按钮定位前调用 MakeReadyForUse。运行 `./scripts/check-renderlab.ps1`（指定本机 Python）、`xmake build -j 6 render_tests`、`xmake build -j 6 game_runtime`、`xmake run render_tests`，Render Lab 通过，指定本机萝莉体后 193 项通过、3 项禁用。
- 将 tests/runtime/campaign_flyout.txt 放到隔离版 left4dead2/testscripts，运行 `left4dead2.exe -game left4dead2 -localbaseline -windowed -noborder -w 2560 -h 1440 -novid -nojoy -testscript campaign_flyout.txt -condebug -perfbackground -nomouse`。首次模拟按钮未打开列表，改为调用行控件的 FlmMission 命令，首次和再次展开均记录 y=525 height=915 bottom=1440，campaign_first 和 campaign_second 截图均见末两项。旧客户端关闭期间出现 004155 转储，gameui.dll +0x127e78 访问冲突，原因未定，后续测试未新增转储。
- 同样启动参数加 `+sv_lan 1`，本机 c14close.txt 在 c14m1_junkyard 出生区复现灰白模型，附近模型为 common_female_rural01。核对 update 包共享材质含 $DISABLEVARIATION 1，上衣、下装、头部均有 DXT1 贴图。infected.cpp 未声明此参数，SM5 有 INFECTED_DIRECT 分支。尚未抓取该次绘制的实际组合或做修复对照，手电切换后目标离开视野。

### 2026-12-19 大字号替换与菜单合并验证

- 1440p、87% 下 MainBold 约 52 像素，DefaultMedium 约 37 像素。萝莉体 45 像素时 GDI 报最大宽度 279，旧逻辑超过 250 就放弃整个字号。改用实际字形宽度回退，统一首次测量和缓存命中的效果边距，按已知字族替换。设置页提供跟随原版、常规、加粗及随字号缩放的描边、最小字号和双字号预览。
- `./scripts/check-renderlab.ps1`（指定本机 Python）、`xmake build -j 6 render_tests`、`xmake build -j 6 game_runtime` 成功。设置 `L4D2_TEST_LOLITA_TTF` 指向隔离版字体后 `xmake run render_tests` 193 项通过，含字形回退、37–90 像素中文绘制和两项战役下拉布局，另 3 项禁用。
- 隔离目录直接运行 `left4dead2.exe -game left4dead2 -localbaseline -windowed -noborder -w 2560 -h 1440 -novid -nojoy -testscript fontmap_ui.txt -condebug -perfbackground -nomouse`，另用 `fontmap_pause.txt` 加 `+sv_lan 1` 进 c1m2_streets。截图见本机 screenshots/fontmap_*.jpg。核对 gameui、vgui2、vguimatsurface 均从隔离 bin 加载且 SHA-256 与产物一致。原选择保留 87%，115% 加粗细描边仅预览。未验证战役末行点击、第三方 HUD 和真实聊天事件。

### 2026-12-19 战役菜单底部越界

- 核对 update 包内 GameSettings.res 与 DropDownMission.res。PC 列表高 305 个布局单位，截图中从 675 像素处展开，高 915 像素。FlyoutMenu 打开下拉菜单时按父面板裁剪范围调整实际位置，左边框缺口跟随原按钮。1440p 样例上移 150 像素。
- ./scripts/check-renderlab.ps1、xmake build -j 6 gameui、xmake build -j 6 render_tests、xmake build -j 6 game_runtime 成功，隔离目录 gameui.dll 哈希与产物一致。xmake run render_tests 首轮 192 通过、1 跳过，指定 L4D2_TEST_LOLITA_TTF 后 193 通过，另有 3 项禁用。两项 FlyoutLayout 覆盖末行、扩展列表及裁剪边界。未启动游戏验证鼠标命中。

### 2026-12-18 字体接口与预览缓存收尾

- 为 CMatSystemSurface::QueryInterface 补上 IGameFonts001 转发，让 GameUI 通过应用系统工厂获取接口。合入预览缓存清理和测试脚本下拉命令调整。
- xmake build -j 6 vguimatsurface、xmake build -j 6 gameui 均成功。按用户要求未继续跑测试。需下次进游戏确认外部字体可选、预览及配置读回。

### 2026-12-18 地图美化与统一字体

- 地图加入按楼层分层渐变、双层轮廓、门户路线平滑和路线修订缓存。真实街道 NAV 底图重建中位数 176.4 微秒，全图 369.1 微秒，缓存命中和导航约 0.15 微秒。
- 外部字体支持 left4dead2/fonts 下的 TTF 和 OTF，使用 DirectWrite 读取字体族、私有注册和 VGUI 字形缓存。统一作用于菜单、HUD 和聊天，保留图标字体与缺字回退。已用萝莉体.ttf 确认字体族和 å 字形。
- 字体设置支持字体、80 到 150% 大小、字重、描边、预览和恢复默认。首轮实机能打开页面，但下拉和预览空白，配置未变化，不能据此认定保存和恢复默认通过。
- client、gameui、render_tests 构建成功，188 项渲染测试通过，3 项禁用，街道离线地图基准通过。



### 2026-12-18 VGUI 昵称重音字符

- 旧版 vguimatsurface.dll 导入 GetGlyphOutlineA，抗锯齿路径误将宽字符按系统代码页解释。改用 GetGlyphOutlineW 查询和读取字形，撤回无效的提示层转换改动。未改玩家名、配置或网络数据。
- xmake build -j 6 client 成功。render_tests.exe --gtest_filter=VGui.* 在旧版复现 å、é 像素差异，新版与 Windows Unicode 字形一致。scripts/check-renderlab.ps1 -WithTests 使用 Python 3.11，186 项通过、3 项禁用，Python 121 和 47 项通过。
- 运行中的隔离游戏未替换 DLL。需装配后复验实际中文 HUD。


### 2026-12-18 恢复纯色底图与正交全图

- 核查旧版仍为区域中心连线和单层描边，纠正此前门户路线和双层高光的记录。撤回渐变填充，全图按主轴选择四向之一，沿用同一正方形范围，给原生血条留空。
- 运行 xmake build -j 6 client 和 scripts/check-renderlab.ps1 -WithTests（Python 3.11），渲染 185 项通过、3 项禁用，Python 121 和 47 项通过。build/minimap-axis/axis.exe 离线验证街道朝向 180°，路线 275 区域。
- 旧进程切回后台，PresentMon 未完成开关对照，无法判断掉帧原因。未中断用户对局，待实机复验布局和帧时间。

### 2026-12-18 小地图默认值和全图朝向

- 客户端默认值采用用户截图，菜单恢复默认读取 ConVar。选项首行与导航焦点同步。M 全图锁定关卡轴，缺少可靠目标时回退朝北，独立于视角跟随。
- `xmake build -j 6 client`、`xmake build -j 6 gameui` 成功。系统 Python 不可用后用 Python 3.11 运行 `scripts/check-renderlab.ps1 -WithTests -Python <python.exe>`，WARP 通过，184 项渲染测试通过、3 项禁用，Python 套件 121 和 47 项通过。单独装配新 DLL 后 `build/minimap-axis/runtime/runtime_tests.exe` 60 项通过，`resource_tests.exe` 15 项通过。
- 用隔离版街道与旅馆 NAV 运行本地离线探针。街道无出生标记，按起始安全屋附近坐标识别，路线含 275 个区域，轴向约 −135.62°。旧版 2K 验收进程仍运行，未关闭或替换其模块。新增脚本截图检查待重启后执行，未复验新菜单及画面。

### 2026-12-18 原生小地图与全屏地图

- 参考 Skeeto d1be9474，移植增量 NAV 解析、空间索引和寻路，原生 HUD 独立缓存底图与边框。复用 OptionsFlyout 和 Multiplayer 布局。README 保留原作者署名和授权范围。
- Xmake 构建 game_runtime、render_tests、runtime_tests、resource_tests。渲染 182、资源 15 通过，渲染另有 3 项禁用。验收进程占用 EXE 后 xmake run 无法重复装配，直接运行已构建的 runtime_tests.exe，60 项通过。Render Lab WARP 通过。11 张第三方图离线解析通过，8 张生成候选路线，未核实通关。
- 隔离 -localbaseline -testscript 测试主菜单、切换形状、拖动、街道 HUD、M 与 P 开合、键位编辑。mini223109 记录改绑 P 后 M 仍为 chooseteam。关卡全图下方可能与原血条重叠。测试后还原隔离配置，另开 2560×1440 DX11 验收。
- 临时 CPU 计时已移除。mini222023 街道小地图转向阶段两个 300 帧窗口 Paint 中位数 16.2 和 16.0 微秒，首组峰值 67.56 毫秒。之后将启用时的首块读取提前到 LevelInit，峰值待复测。未测 GPU 帧时间、与原插件同场对照、联机及跨图。

### 2026-12-18 跨标签构建缓存

- 主线推送 `efcdd280` 未触发构建。新工作流从最近 20 次成功推送构建中选取工具链匹配且未过期的存档，分别校验依赖、C++ 和着色器缓存。未命中时尝试旧主线缓存，均不可用时正常编译。缓存不附加到 Release。
- `actionlint .github/workflows/windows-release.yml`、`git diff --check` 通过。临时目录运行 `scripts/package-cache.ps1 save` 和 `restore`，验证空缓存、完整恢复、依赖损坏和着色器键变化。已核对 GitHub API 的历史构建和存档查询，未额外打标签，实际提速待验证。

### 2026-12-18 调整 Windows 发布触发条件

- 取消与 V4 标签构建重复的主线任务，保留标签任务。移除主线和手动触发入口，用 PowerShell 核对触发条件并运行 `git diff --check`。V4 标签沿用冻结时的工作流，新规则待下次发版验证。

### 2026-12-18 冻结 v0.4.0 开发里程碑

- 保留 XInput、2.2.4.3 网络类表、用户消息和 VPK 查询改动。冻结前在 `build/windows/x64/release` 直接运行 `runtime_tests.exe`、`resource_tests.exe`、`inputsystem_tests.exe`，分别通过 60、15、4 项。资源测试设置 `L4D2_CONTENT` 指向只读内容目录，日志位于 `build/loading-check/freeze-*.log`。
- 后续按上方专项复验条件推进。真实进服与隔离消息回放分别计入验证记录，尚未完成正式分发验收。

### 2026-12-18 重 Mod 相对路径查找提速

- 同一次相对路径打开、存在性或大小查询只在原顺序中的首个适用位置查全局 VPK 列表，跨包复用拆分及转小写结果。不跨请求缓存结果。新增挂载、卸载、松散文件回退、大小写及绝对路径回归。
- build/loading-check 下合成 74 包和 8 个空目录，3000 次未命中 VMT 查询三轮中位耗时 687 → 313 ms。实际隔离版用只读挂载、2560×1440、`-testscript load_vpk_verify.txt -condebug -perfbackground +sv_lan 1`，同一组模块仅替换 filesystem_stdio.dll。按脚本 map 前标记至 FinishedMapLoad 后标记计时，日志采样间隔约 150 ms。original-run.txt 首次 31.04 秒、重进 27.12 秒，optimized-run.txt 首次 14.91 秒、重进 13.81 秒。两组进图均有活动玩家，正常退出。先旧后新，不作为正式性能基线。
- 另试仅处理重绘消息，仍有短暂无响应，已撤回该试验。按用户要求结束窗口响应排查。最终 `xmake build -j 6 runtime_tests` 重新装配，直接运行 release 下 runtime_tests.exe 60/60、resource_tests.exe 15/15、inputsystem_tests.exe 4/4，`git diff --check` 通过。最终重新链接后未另行联机。

### 2026-12-18 用户消息真实进服与隔离回放

- 用户本次另行授权复验之前的公开四人合作服。每次连接前通过 A2S_INFO 确认 2.2.4.3、VAC 0、3/4 人，隔离客户端使用 `-trace_savedconvar -condebug +connect 1.14.144.77:27015`，未添加不安全参数。两次 c1m3_mall 的 status 均显示 4 人、active、insecure，无类表拒绝或分发失败。第一轮未记录到有效载荷，第二轮新增分发入口日志，未见 64 号消息。首次断开后 z_exploding_speed、z_charge_duration、z_charge_interval 仍为 200、5、10。证据在 build/netcheck/verif64.log 和 verif64b.log。
- 从旧 coopjoin.log 按位提取 25 个连续的 64 号消息名称。隔离测试用临时 server.dll 在本地玩家激活时依次发出这些消息和 TextMsg，客户端使用第二轮构建，`-testscript verify64.txt -trace_savedconvar +sv_lan 1`。replay64.log 记录 25 次分发及登记、REPLAY_AFTER_64、断开后 restored=25，第二次清理为 0，退出码 0。已还原正常服务端并核对 SHA-256。回环不替代真实跨图验收。

### 2026-12-18 补齐 SavedConvar 与用户消息全表回归

- 按 SVC_UserMessage 的单字节编号，用 build/netcheck 下的 x86、x64 临时 all.exe 分别查询 0–255，逐项调用 GetUserMessageInfo，不遇空提前停止。官方 2.2.4.3 仅注册 0–64，增强版此前缺 64。旧日志中报错消息的载荷为以零结尾的 z_exploding_speed。
- 共享注册表追加可变长 SavedConvar。客户端只记录已注册且带 FCVAR_REPLICATED 的规范变量名，去重，关卡关闭时再查标志并恢复默认值。消息不指定变量值，不执行命令，未放宽未知编号检查。
- `xmake build -j 6 game_runtime`、`xmake build -j 6 runtime_tests` 成功。`build/windows/x64/release/runtime_tests.exe` 60/60 通过，含官方用户消息表快照对照、重复和未知变量处理及恢复前重新检查。装配后重新导出 65 条有效项，编号、名称和长度与原版一致。未重新联机。

### 2026-12-18 离线核对用户消息 64

- 在 build/netcheck/x86 与 x64 分别运行临时 `messages.exe`，通过 ServerGameDLL005 的 GetUserMessageInfo 枚举消息，执行 `git diff --no-index x64/messages.txt x86/messages.txt`。双方 0 至 63 的名称和长度相同，仅官方 2.2.4.3 多出 64 SavedConvar -1。增强版 DispatchUserMessage 遇到越界编号返回 false，与 coopjoin.log 一致。没有启动游戏或重新联机。

### 2026-12-18 切换到四人合作服

- 用户要求排除 RPG 服。通过 Steam 服务器列表选取标明纯净的四人合作服，A2S_INFO 确认 2.2.4.3、VAC 0、3/4 人。隔离版同一进程使用启动器 `-hijack +connect 1.14.144.77:27015`，本轮 build/netcheck/coopjoin.log 记录 c1m2_streets、4/4 人、Game_connected 和服务器状态更新，窗口恢复响应。未验证全程插件行为或同服换图。后续专项仍限指定自建非 VAC 服。

### 2026-12-18 网络类表修复后首次真实联机

- 用户仅本次授权选择一台公开非 VAC 服并保留游戏运行。用 `python build/netcheck/info.py 124.222.49.178:27015` 两次查询 A2S_INFO，均为 AppID 550、2.2.4.3、VAC 0、9/12 人。隔离客户端保留认证和安全检查，沿用只读挂载，使用 `+connect 124.222.49.178:27015`。
- 本轮日志 build/netcheck/join.log 记录 Connected、c14m2_lighthouse、Game_connected 和服内 HUD 消息，窗口恢复响应，未见此前类表拒绝。仅覆盖一次真实加入，未验证连续重连、换图或长稳。后续联机仍按自建服规则执行。

### 2026-12-18 对齐官方 2.2.4.3 网络类表

- 通过隔离副本的 ServerGameDLL005 接口导出注册表。补齐 CScriptBaseButton，模型索引改为 12 位，库存数组对齐 56 项，m_hLastWeapon 移至 DT_BasePlayer。补武器出生点辉光范围、水中减速字段，附件索引按有符号 5 位传输。未修改校验代码。新增字段仅对齐传输，未扩展脚本按钮逻辑、辉光或移动规则。
- `xmake build -j 8 server`、`client`、`engine` 和 `xmake build -j 6 runtime_tests` 成功。最初测试按大小写严格匹配，CEnvWeaponfire 与 CEnvWeaponFire 不同；按引擎 LinkClasses 的规则修正测试后，`build/windows/x64/release/runtime_tests.exe` 58/58 通过。
- 在 build/netcheck 的 x86 和 x64 隔离目录运行临时 dump.exe 和 crc.exe。278 个类、407 张表、5426 个属性的有序导出一致，按当前引擎初始化和 CRC 规则离线复算均为 0x7FEFF16D。未读取远端校验值。
- 隔离版直启 `-testscript netcheck2243.txt -condebug -perfbackground +sv_lan 1`，沿用只读挂载，未添加不安全启动参数。两次 status 均有活动回环玩家，断开后到达 NETCHECK_DONE，退出码 0，见 build/netcheck/smoke.log。加载期间仍短暂无响应，退出有临时 HTML 和混音器警告。未验证真实联机、旧存档或设备热插拔。

### 2026-12-18 更换 XInput 后用户再次报告无响应

- 用 `Get-Process -Id 10356`、MiniDumpWriteDump 和 StackWalk64 核对。20:16:37 主线程 2264 正在为模型加载材质并查找 VMT，20:16:44 已回到 SleepUntilInput，窗口恢复响应。单次采样不能证明某个文件或 Mod 导致长停顿。
- `rg -n -C 8 "different class tables" build/windows/x64/release/game/left4dead2/console.log` 显示断开原因。对照 src/engine/client.cpp 和 sv_client.cpp，客户端上报 SendTable CRC，服务器校验不同且不下发全表时会断开。未取得对端类表，未定位具体差异，未改协议或另行联机。

### 2026-12-18 调整 Windows XInput 加载顺序

- 仅从系统目录加载 1.4，缺失或三个必要导出不全时释放并尝试 9.1.0。两者均不可用时沿用原有普通摇杆初始化。未改变认证、联网和模拟。
- `xmake build -j 6 inputsystem`、`xmake build -j 6 inputsystem_tests`、`xmake run inputsystem_tests` 通过。运行 `build/windows/x64/release/inputsystem_tests.exe --gtest_repeat=100`，四项共 400 次通过，覆盖真实读状态、缺库、缺导出和全部不可用。
- 单独替换隔离 game/bin/inputsystem.dll 并同步 runtime-layout.json，旧件保留在 release/before-joy-27580。直启隔离版，`(Get-Process -Id 10356).Modules` 确认系统 XInput1_4.dll。启动加载期间短暂无响应后恢复。尚未验证重复加入或设备热插拔。

### 2026-12-18 连续尝试加入服务器后窗口无响应

- 用 `Get-Process -Id 27580` 和 `Get-Content build/windows/x64/release/game/left4dead2/console.log -Tail 35` 核对现场。20:06:36 和 20:07:59 用 MiniDumpWriteDump 留样，以 StackWalk64 结合现场进程展开主线程 27844。两次均从 PollXDevices 经 Steam 覆盖层、XInputGetState 进入 DevObjEnumDeviceInfo 等待。截图中的安全服拒绝提示不能解释该等待。
- 用户没有实体手柄。`Get-PnpDevice -PresentOnly` 显示 Xbox 360 兼容接口，独立进程调用 XInput 1.3 和 1.4 均报告槽 0 在线，查询四个槽均在 2 ms 内返回。接口来源未确定。
- 用 `python build/joyrefs.py` 只读核对本机官方 bin/inputsystem.dll 的加载分支，优先 XInput1_4.dll，失败再试 XInput9_1_0.dll。增强版只加载 XInput1_3.dll。尚未证实版本差异导致卡死，未改游戏代码，未另行联机。

### 2026-12-18 · 训练图金属墙

- 用 Python struct 和 zipfile 只读解析 3780462090.vpk 的 maps/tgxl_day.bsp。墙面 X=-3904，面 7896、7897 与 7898、8129、8133 在 Y=-992 切换环境贴图。共用 gasworks_metalwall01a，底色、法线和细节贴图均存在。
- 地图内 c-4397_131_1352 的 HDR 贴图偏蓝，c-4016_-2060_1355 偏暖，两张 LDR 贴图像素全黑。Steam 和隔离版 video.txt 的 gpu_level 分别为 0 和 3。当前客户端控制台无法直接读回 mat_specular 或 gpu_level，尚无同设置逐帧绑定对照。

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
