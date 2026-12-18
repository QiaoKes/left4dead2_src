# 开发进度

## 当前状态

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
