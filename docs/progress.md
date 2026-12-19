# 开发进度

## 当前状态

- [统一构建入口](build.md#日常增量)已验证 Dev 增量部署、启动模块检查、tests 离线回归与本地 Release 打包。各配置独立，发布包 39 项。标签 CI 和其余配置的完整构建尚未复验。

- 教区第一关已完成进图后 5 分钟深度实玩，37,455 个有效 Present 间隔，平均 124.72 FPS、1% Low 51.53。持续低帧优先复查模型渲染与批次提交，单次 151 毫秒尖峰另查模拟和客户端。深度探针有额外开销。

- 此前低帧样本中，隔离副本的 `video.txt` 持久化为 `setting.mat_queue_mode 0`，这是本次低帧样本的主要可疑开关。相同 `c5m1_waterfront` 固定视角交替三轮，单线程平均 130.1～133.0 FPS、1% Low 68.6～72.6、P99 10.8～11.3 ms，队列模式平均 232.3～246.5 FPS、1% Low 123.9～134.2、P99 6.1～6.4 ms，实际线程模式稳定为 0 与 2。尸潮固定负载使用默认 `-1` 时平均 415.2 FPS、1% Low 156.8、P99 4.93 ms，存活 30～32。引擎和新建视频配置默认均为 `-1`，实玩入口不会覆盖该设置。新构建入口保留已有视频配置，发布 ZIP 不带视频设置。

- [自由实玩](performance.md#自由实玩)已支持保留认证的轻量和深度采集，诊断版使用优化 Release 和匹配符号。街道开关灯短测 2,693 个前台游戏帧均关联 GPU、绘制量和 Present，8 个慢帧能查看 Tracy 嵌套区间和源码。固定房间两对短测轻量平均 FPS 低 1.38%，样本波动大。

- 优化版 1440p 无 Mod 实玩前台 446 秒，平均 125.86 FPS，1% 低帧 36.20。主线程平均占用单核 93%，慢帧 GPU 忙碌时间较短，优先排查主线程。未定位具体函数或手电筒的独立影响。

- MSVC Release 默认开启跨模块优化。诊断版与正式版分目录构建，发布入口检查实际选项并拒绝诊断版。

- 战役下拉菜单按父面板可见范围上移，保留原行距和按钮位置。定位前先应用隐藏菜单的布局。隔离版 1440p 连续两次展开均为 y=525、高 915。关闭 Mod 仍能在 c14m1_junkyard 复现普通感染者白模，尚未修改渲染。

- [小地图](architecture.md#原生小地图)已改为默认开启、选项首行。底图采用分层渐变、双层轮廓和缓存门户路线，M 全图保持正交并避开血条。[统一字体](architecture.md#统一字体)支持本地 TTF 和 OTF。已按字族替换、逐字检查宽度。隔离版同时包含战役下拉修复，1440p 实机确认萝莉体在主菜单、子菜单、暂停菜单和预览中生效。[GPLv3 署名条款](../NOTICE)仅适用于明确标注且权利人授权的项目贡献。第三方材料沿用各自条款。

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

分别验证 Debug、性能版、深度版和 tests-debug 的独立构建。检查各自的构建清单和实测模块，切回 Dev 时复用原目录。

用同视角、相似战斗负载在教区复验模型绘制批次、投射光与客户端慢帧，区分主线程工作、等待和 GPU 区间。普通版与深度版分开对照，不因单次尖峰改变导演逻辑。

用 C14 农村感染者核对 $disablevariation 和直接采样分支，比较手电开关、受伤与普通二代感染者的着色。单人战役下拉已复验展开位置，末两项的鼠标命中仍待单独核对。

复验字体切换、最小字号、保存重启、恢复默认与救援和保护提示中的 Tag mig hånden，再复验 1440p 菜单首项、恢复默认与街道全图朝向，确认终点位于左上、血条无遮挡。在相同前台视角交替测小地图开关的帧时间。再查首次显示开销、跨图清理、第三方战役多层导航与合并客户端的分发权限。后续引入第三方代码时对照 [NOTICE](../NOTICE) 核对来源、许可和原署名。

下次推送新标签时确认仅运行一次打包，检查缓存存档及发布页的 ZIP 和 SHA-256 校验文件。再下次同工具链发版时核对跨标签命中和编译耗时。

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
