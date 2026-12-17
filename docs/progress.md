# 开发进度

## 当前状态

**辅助贴图修复基线 · opttex1 恢复版。** 以[双后端验收](#2026-12-17--辅助贴图局部降级)为目标，保留 VTF 兼容、重 Mod 和材质修复。恢复原有导演实现，撤回此后引入的限帧、帧末探针、DX11 提交、动画及快照重构。独立分析工具和历史记录继续保留。

- [函数采样](performance.md#函数级采样)与[训练图复测](performance.md#2026-12-17-快照动画与实例化)属于后续实验，不能作为本基线的性能数据。
- [重 Mod](mod-stability.md)及[共存 ZIP](runtime-paths.md#zip-装配与验收)已有隔离验证，长稳、完整兼容与交付仍未通过。原版 73 包进图退出 100，原因未明。

## 下一步

1. 在本基线复测模型法线、高光和自发光遮罩缺失及完整重载。通过条件为基础材质正确、有效贴图保留、补齐后恢复。
2. 性能工作先用同场景对照测量 CPU、GPU 与慢帧，确认可节省的帧时间和行为一致性。

### 后续专项复验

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

### 2026-12-17 · 恢复并复验辅助贴图修复版

- 标签 `snapshot/opttex1-restored-20261217`。原验收无独立提交，按备份、差异及历史记录恢复。新旧 SM5 归档一致，部分 DLL 机器码不同，未证明源码或画面逐字节一致。后续实验记录仅供追溯。
- `xmake build -j 10 game_runtime` 和同配置 runtime_tests、foundation_tests、resource_tests 构建通过。运行 Release 测试程序分别通过 57、21、14 项，资源测试设置 L4D2_CONTENT。运行 `./scripts/check-renderlab.ps1 -Python $py -WithTests` 通过 WARP、渲染 170 项（另 3 项禁用）、Python 121 和 39 项。
- `./scripts/package-runtime.ps1 -Run opt309 -PrepareGame` 验证 39 个条目。隔离脚本 `./build/tg75.ps1 -Run opt309` 与 `./build/roof9.ps1 -Run opt309` 归档 tgxl_fd0c005ac4 和 tgxl_7ac9bfb71b，各只读接受 74 项，退出 0。按原阈值用 build/opt309/pixels.py 对照 tg75v1，DX11 顶棚粉紫像素由 14291 降至 0，DX9 由 14522 降至 0。DX11 提交 400903 次，失败和拒绝均为 0。未做长稳或全场景验收。

### 2026-12-17 · 训练图函数采样

- 打开 perf_symbols 后用 `xmake build -j 10 game_runtime` 构建，9 组符号核对通过。本机 `./build/yard307.ps1 ABC CPK307 CMPK307`，用 `scripts/stacks.py build/perf/yardCPK307 build/symbols307 --yard` 等解析，双场景动作通过。恢复普通构建配置。性能工具 39 项通过。
- 战斗主线程平均等回放约 0.95 / 1.11 ms，已定位渲染线程热点，驱动和 GPU 内部仍未分离。详见[函数级采样](performance.md#函数级采样)。

### 2026-12-17 · 快照、动画与实例化验收

- 未变化实体按最多七个一组领取任务，保留原打包判断，SSE2 按原顺序输出变化属性。骨骼预处理保留依赖链并限制工作线程。DX11 合并连续同范围感染者，修复离屏测试发现的实例编号寄存器错位，跳过重复 b0 上传。
- 分别用 `xmake build -j 8` 构建 game_runtime、runtime_tests、foundation_tests。直接运行 release 下两个测试程序，运行时 63 项、基础 24 项通过，姿态用 build/phase.pose。`./scripts/check-renderlab.ps1 -Python $py -WithTests` 通过，渲染 175 项、Render Lab Python 121 项、性能脚本 38 项，另有 3 项禁用。
- 本机隔离脚本 build/ref301.ps1 的 BASE 和 ABC 轮次见性能页。`./build/beh301.ps1 ABC C306` 和 `scripts/behavior_audit.py --combat build/perf/behaviorC306/console.log` 通过，官方开场 3 发、延伸 48 发，特感类别 6、3，未观察到玩家伤害或恐慌事件。未验证完整导演等价、联机或长稳。

### 2026-12-17 · 导演节奏回归和 DX11 批次重构

- 服务器 UpdateTempo 函数体原样移入共享文件，核对与 HEAD 一致。新增四项单测。DX11 在批次校验时区分换流、复用流和重复范围，多 Pass 共用分类，逐实例数据和 DrawIndexed 顺序保持不变。
- `xmake build -j 8 runtime_tests` 和 `xmake run runtime_tests` 61 项通过。`xmake build -j 8 game_runtime` 和 `./scripts/check-renderlab.ps1 -Python $py -WithTests` 通过，渲染 173 项、Render Lab Python 121 项、性能工具 37 项。未测实机性能，未合并绘制。

### 2026-12-17 · 连续射击与特感事件

- 本地运行 `./build/behavior.ps1 ABC A05 C05` 和 `./build/behavior.ps1 ABC C06 A06`。隔离模块和配置已还原。新增 `behavior_audit.py --combat` 检查，结果与剔除条件见[延伸路线](official-compatibility.md#2026-12-17-高速公路延伸路线)。`python -B -m unittest discover -s tests/performance` 37 项通过。未改游戏逻辑。

### 2026-12-17 · 开场行为采样与异常筛选

- 运行本地 `./build/behavior.ps1 ABC A03 C03`，两端输入和观察脚本哈希一致。隔离配置、附加包和模块已还原。结果见[官方路线对照](official-compatibility.md#2026-12-17-旅途开场动作对照)。
- `python scripts/behavior_audit.py --yard` 对 C204、CT205、CM206 仅确认移动，对 CH207、CH208、CMH209、CHT210 全部拒绝。`python -B -m unittest discover -s tests/performance` 36 项通过。未修改游戏逻辑。

### 2026-12-17 · 统一引擎改造路线

- 将原版导演和游戏行为验证放在引擎重构之前，区分正常游玩与固定负载压测。同步协作指南、架构、专项和文档索引，清理旧冻结顺序。仅更新文档，检查本地链接、标题锚点和 `git diff --check`，未新增实机结果。

### 2026-12-17 · 引擎选型调研

- 比对 Steam 应用清单、Valve SDK、社区接口头和本地命令结构，记录[移植成本与限制](engine-options.md)。运行本地 `python build/engine-review/ticks.py` 对 CP201、CPT202 分组。CP201 同绘制量区间内跨 Tick / 其他帧平均派发空档为 1.189 / 0.029 ms。未构建其他分支或新增实机样本，未验证跨引擎性能。

### 2026-12-17 · 模型组批、骨骼任务及模拟对齐

- 同模型数组内复用相邻等价网格描述，DX11 连续骨骼一次写入，重映射先验证再按顺序写入。新增隔离 `-perfparallelbones`、Xmake `--dx11_draw_profile=y` 及 queue-audit.py 的派发 Tick 统计。
- 运行本地 `./build/deep.ps1 TRACE CP201 CPT202`、`BASE C203`、`ABC C204 CT205 CM206`。用 build/deepstats.py、build/p0stats2.py 和 queue-audit.py 核对[结论与排除样本](performance.md#2026-12-17-实例提交与模拟慢帧)。未实现跨实例合并 Draw，未做整场逐像素或长稳验收。
- 恢复 `xmake f -y --game=y --tests=y --sdk_checks=y --dx11_draw_profile=n`。撤回异步实验后 `xmake build -j 8 game_runtime`、runtime_tests 57 项通过。另跑 `./scripts/check-renderlab.ps1 -Python $py -WithTests`，WARP、173 项渲染和 121 项 Render Lab Python 通过。补充派发对齐测试后 `python -B -m unittest discover -s tests/performance` 34 项通过。

### 2026-12-17 · DX11 状态、常量、骨骼和静态绑定

- 缓存 Shader 组合标记，减少采样器和渲染目标查询。D3D11.1 同时更新 VS/PS 时合并 Map，保留独立范围与旧路径。Quaternion48 使用 SSE2 解码，65536 组逐位核对。相邻同一 Pass 内相同静态三角列表复用绑定，保留各自 DrawIndexed。
- `xmake build -j 8 game_runtime`、`./scripts/check-renderlab.ps1 -Python $py -WithTests` 通过，WARP、172 项渲染、121 项 Render Lab Python 和 33 项性能测试通过，3 项禁用。构建运行 runtime_tests 57 项通过。用 `scripts/mod-pose.py build/yardpacks/real/addons/y036.vpk build/phase.pose` 提取两个模型，设置 L4D2_POSE_CASES 后 foundation_tests 22 项通过。
- 本地 `./build/phasebaseline.ps1 C101 CM101`、`./build/phaserun.ps1 ABC C102 CM102 CP102` 及 B、AB、C 分项，`./build/phasefinal.ps1 ABC C106 CM106 CP106`，再跑 CM107、基线 CM108。通过 build/p0stats2.py、build/p0queue.py 分析[实测与局限](performance.md#2026-12-17-训练图提交优化复测)。隔离 DLL 与配置已还原。未做重 Mod 长稳、官方路线或整场逐帧画质验收。

### 2026-12-17 · P0 帧末队列归因

- 材质队列探针支持只读 Mod 测试。主机 CSV 追加客户端通知结束和材质收尾开始时间，queue-audit.py 按 EndFrame 匹配上一任务。未改同步策略。
- `xmake build -j 8 game_runtime` 通过。隔离脚本 `./build/runqueue.ps1 BP06 CP06` 临时启用自动队列，结束恢复配置和 DLL，校验 DLL 哈希。以 `python build/p0stats2.py BP06 CP06`、`python build/p0queue.py BP06 CP06` 和 queue-audit.py 的 frame_end 核对，见[结果与限制](performance.md#2026-12-17-训练图帧末拆分)。本地脚本与原始采集保留在 build 下。
- 对 runtime_tests 和 render_tests 分别执行 `xmake build -j 8` 与 `xmake run`，57 和 170 项通过，3 项禁用。`python -B -m unittest discover -s tests/performance` 33 项通过。未做无探针提速验收。

### 2026-12-17 · P0 限帧修复与帧末诊断

- 启动与本地开图共同处理显式解限。允许已有 perf_detail_phase 和 DX11 详细计时在只读挂载测试下运行，保留 -insecure、-testscript、-perfmonitor 和 -perfdetail 条件。未更改默认画质、模拟和队列。
- 执行 `xmake build -j 8 game_runtime`、`./scripts/package-runtime.ps1 -Run yardp0 -PrepareGame`，分别构建运行 runtime_tests、render_tests，57 和 170 项通过，另有 3 项渲染测试禁用。本地脚本 `python build/p0.py CP01 BP01`、`python build/p0fix.py CP02 BP02 B03p C03p CD02`、`python build/p0controlled.py CP04 CZ04 CS04`，用 build/p0stats2.py 汇总 build/perf/yard 加编号的证据。未做重 Mod 复验和多轮统计。

### 2026-12-17 · 训练图移动战斗首次三组采样

- 本地脚本 `python build/yard7.py A07 B07 C07 CM7 BM7 AM7` 和 `python build/yard8.py A08 AM8`。A07 自动启用额外订阅，改用 A08。结果见[性能记录](performance.md#2026-12-17-首轮室外对照)。原始证据在 build/perf/yard 加样本编号的目录，汇总为 build/perf/yard-summary.csv。仅隔离测试，未改游戏实现。后续需复测同步、实际负载并定位耗时。

### 2026-12-17 · 恢复原版 DX9 对照入口

- 经用户授权，robocopy 备份游戏、安装清单与用户数据，SHA-256 核对 60153 个文件。通过 Steam 的 steam://validate/550 验证，BuildID 26770911 扫描 59193 个文件，修复 4 项，结果 No Error。Steam 目录中额外的第三方文件保留。
- 同步恢复的入口及相关文件至 build/perf/ui-x86-16，使用上次预检参数执行 left4dead2.exe，进程加载隔离 bin 下 shaderapidx9.dll 和系统 d3d9.dll，退出 0。记录见 repaired-modules.json。仅验证启动，下一步按同一训练图路线分段采样。

### 2026-12-17 · 原版性能基线预检

- 用 Get-FileHash 核对 build/perf/ui-x86-16 与 Steam 2.2.4.3 安装的入口、launcher、engine、client、steam_api 和 shaderapidx9，所查文件均一致。dumpbin /headers 确认为 x86。入口包含 left4neko.dll 字符串，隔离目录无此文件。隔离执行 `left4dead2.exe -game left4dead2 -insecure -novid -windowed -w 1280 -h 720 -nojoy -condebug -nobreakpad +quit` 出现 Launcher Error，关闭后退出 -1，无控制台日志。未取得 FPS。build/visual-1440/steam 中另一入口来源未核实，未用作原版。

### 2026-12-17 · 精简交付范围与移动战斗验收

- 路线合并为基础兼容、重 Mod 稳定性、移动战斗性能和最终交付。画质扩展暂缓。用 Python 只读核对 Workshop 包的 addoninfo.txt 和 BSP 名称，确认训练图有昼夜两个版本。用 rg 检查路线引用，校验本地链接、锚点及 git diff --check。未运行游戏或性能长测。下一项先取得室外两种挂载下的分段帧时间。

### 2026-12-17 · 辅助贴图局部降级

- LightmappedGeneric、WorldVertexTransition、VertexLitGeneric 和 Phong 在选择材质组合时排除失败的辅助纹理。反射遮罩缺失时关闭依赖它的反射，Phong 缺失法线使用平坦法线。保留动态 env_cubemap、底图错误标识和文件诊断。被清除的参数需完整重载 VMT 才能恢复。
- `./scripts/check-renderlab.ps1 -Run optionaltex01 -Python $py -WithTests` 通过 WARP 和两组 Python 测试（121、32 项）。模型改动合入后执行 `xmake build -j 8 game_runtime`、`xmake build -j 8 render_tests`、`xmake run render_tests`，170 项通过，3 项禁用。
- `./scripts/package-runtime.ps1 -Run opttex1 -PrepareGame` 后运行本地 `./build/tg75.ps1 -Run opttex1` 和 `./build/roof9.ps1 -Run opttex1`，分别归档 tgxl_afa0a3add5、tgxl_9f5a0596c3。只读接受 74 项，两端退出 0。DX11 提交 850969 次，失败和拒绝均为 0。nuke2 仍缺失，metal_generic_002 读取成功。build/optstats.py 对照 tg75v1 同机位左上 260×260，R、B 均大于 150 且 G 小于 80 的像素在 DX11 从 14291 降至 0，DX9 从 14522 降至 0。墙面与顶面存在亮度差，未证明有效反射逐像素一致。

### 2026-12-17 · 顶棚 DX9 对照

- 本地 `./build/roof9.ps1 -Run tg75v1` 档案 tgxl_3aaa53971d，进程加载 shaderapidx9.dll，退出 0，nuke2 缺失和粉紫均复现。build/findnuke.py 检查 Steam 散装纹理与 80 个 VPK 目录，未找到 nuke2。Steam video.txt 保存 setting.gpu_level 0，隔离 video_x64.txt 缺该项。`./build/rooflow.ps1 -Run tg75v1` 档案 tgxl_815ba25bf0，启动和控制台均报未知 gpu_level，不能计作低档对照。LightmappedGeneric 在禁用高光且有基础纹理时移除环境贴图，尚未证实原版此处实际走该分支。

### 2026-12-17 · tgxl_day 顶棚反射定位

- 本地脚本 `./build/roof.ps1 -Run tg75v1` 和 `./build/roof2.ps1 -Run tg75v1` 的 before.jpg 分别保存在 tgxl_b6c23fff7c 和 tgxl_9746e27e27。mat_specular 命令未识别，未用其结果判断。hr_metal_corrugated_001 的底色、法线均命中，反射 environment maps/nuke2.vtf 未命中并生成棋盘格。仅在隔离目录用 3780462090 包内 7.5 的 metal_generic_002.vtf 临时补该路径，粉紫消失，红色保留。已移除测试文件。BSP 对应红色面使用 custom/colors/glow/glow_red，VMT 为 UnlitGeneric 自发光。未修改引擎和源包。

### 2026-12-17 · 真实 Mod 高模与换图验收

- 分别对 game_runtime、resource_tests、render_tests、runtime_tests 执行 `xmake build -j 8 <目标>`，后三项执行 `xmake run <目标>`。设置 L4D2_CONTENT 后资源 14、渲染 167、运行时 57 项通过，另有 3 项渲染测试禁用。核对 tg75v1 入口、DLL 和 SM5 包哈希。以下为 build/perf/install-tg75v1 本地档案，脚本在 build 下，未随仓库分发。
- `./build/accept.ps1 -Run tg75v1` 首轮 tgxl_b6cdedae0b 真实列表接受 74 项，跳过 2 个签名不符的包和 1 项不支持的条目。自定义地图 3780462090 的 metal_generic_002.vtf 有打开记录。room.jpg 有粉紫及纯红区域，未定位对应材质。r_lod 命令无效，未强制 LOD。返回地图失败后终止等待进程，不计正常退出。
- `./build/accept-repro.ps1 -Run tg75v1` 复测 tgxl_e2d6553ea4。tgxl_day 转 c1m2_streets 后按 0、24、96、192 生成武器，来源 3270358085、3389512579、3410771582、3446341257、3641448202、3716295002。清零后另加 768 辆购物车，总实体 1798，脚本预留槽位后清零。模型表峰值 682/2048，声音 19090/20000。DX11 提交 5687912 次，失败和拒绝均为 0，退出 0。直接 changelevel 返回时 GAME 查找 BSP 未命中，status 仍在街道。[会话挂载逻辑](../src/engine/filesystem_engine.cpp) 在客户端移除非活动战役，保留该规则。
- `./build/accept-cycle.ps1 -Run tg75v1` 对照 tgxl_d436992ad4。同进程街道 24 辆购物车，地面贴花逐次 0 至 6 再清零。disconnect 后 map tgxl_day coop 成功。两次 ModelMesh 均为 367 项 218.88 MB，总缓存 312.52 至 314.72 MB。私有内存采样峰值 5620 MiB，本地显存采样峰值 2437 MiB。DX11 提交 1895691 次，失败和拒绝均为 0，退出 0。11 条不同的 RESOURCE_FAILURE 含动态纹理，另有 ssjj2 材质语法错误。单轮往返不能判定泄漏或重复解码，未测在线更新和联机。

### 2026-12-17 · 多包恢复及启动压力

- 隔离 ws19 在原有 74 个 VPK、1 个目录上添加 300 个独立小型测试包，最大现有文件 808375922 字节。Steam 枚举 42 项。python build/ws22.py 触发 5 项真实更新，原全量刷新 5430.80 毫秒。python build/ws23.py 在待安装状态进入旅馆并退出。上述脚本均为本地实验产物。
- python build/ws24.py 与 ws25.py 在立即发送回车时只观察到 5 个恢复标记，未安装。python build/ws26.py 延迟 0.35 秒发送回车，5 包合并刷新 47.48 毫秒，顺序保持，6 次 GAME 读取 CRC 与 5 包 SHA256 均通过，后续显式同步无变化。已还原清单与测试包。引擎开始挂载至就绪 6113.53～6936.18 毫秒，菜单命令含不同脚本等待为 6423.42～7928.59 毫秒，未证明稳定达标。联网下载时间另计。
- xmake build -j 12 engine、xmake build -j 12 runtime_tests、xmake run runtime_tests 通过 57 项。build/ugcmock/build.bat 双进程模拟拒绝半包、查询失败、版本改变、退订和取消。未改变 Steam 账号或网络状态。

### 2026-12-17 · 混合包更新、冲突定位及异常资源收尾

- xmake build -j 12 runtime_tests、xmake run runtime_tests 通过 57 项，git diff --check 通过。隔离 ws19 使用 build/ws21fixture.py 仅修改 2944274917 副本中 MDL、VTF、WAV 各一个字节并重算条目 CRC，用 build/ws19.ps1 -name ws21mixed -Map 触发真实 Steam 替换。更新前后 GAME 读取 6 次 CRC 全部匹配、整包 SHA256 恢复、顺序保持、到达 WORKSHOP_MAP。首次 2194.20 毫秒，按变动文件刷新后 28.79 毫秒，本地就绪 2980 毫秒。只验证引擎读取，没有逐帧或波形对照。
- scripts/test-workshop-ui.ps1 的 Hud 模式 2560×1440 通过。audit_fb56bff32a 中发现 10 个冲突包和 2 个 ZIP，冲突示例输出实际来源。confusedregret.txt 内存补尾后未再报 EOF。3470004819 清单 553 条缺失引用按来源汇总。另有第三方 bo7 武器 VMT 缺少左括号，未改写。

### 2026-12-17 · Workshop 更新与菜单验收

- 真实 Steam 枚举 42 项，按本地启用顺序挂载，合并启动刷新。ws19fast 从开始挂载到资源就绪 3190.90 毫秒，4090.27 毫秒发出开局命令并通过 FinishedMapLoad。进 c1m1_hotel 后另四个非当前战役包依会话规则移除。计时不含进程启动前段和读图。
- 完整 .ready 文件重启重验，失败退避重试。build/ugcmock/build.bat 离线双进程模拟恢复、损坏、版本变化与退订。隔离副本调旧 2901479678 时间后真实下载，ws20b 模型刷新 4.54 毫秒且顺序一致。ws20a 混合包 2944274917 全量刷新 2316.62 毫秒。未真实断网或更改订阅。
- 修复快速加入非法参数、密码回调时序和焦点恢复。20HUD 独立按钮按命令检查，约束右侧点击区域及溢出字体。xmake build -j 12 runtime_tests、xmake run runtime_tests 通过 56 项。脚本 scripts/test-workshop-ui.ps1 -GameRoot 'build/perf/ws19/Game Root' 分别使用 Direct 和 Official 2560×1440，Hud 2520×1080 通过，ws20b 1920×1080 通过。20 个独立按钮未见越界、重叠或文字超限。叠窗直接退出正常，历史卡死未复现。3440×1440 和 3840×2160 实际均为 2560×1440，脚本按失败处理。超宽窗口实测附件扫描 76 包，首次 4.59 毫秒，再开 3.03 毫秒，74 个命中、2 个 ZIP。未扫描散装目录内部冲突。

### 2026-12-17 · 资源布局与只读附件

- 完成[布局审查](official-compatibility.md#资源布局审查)中密码框、弹出菜单、视频、快速加入、游戏模式和附件页修改。修复 VPK 内缺少预览图时截断路径导致读取整个包的问题。
- xmake build -j 12 gameui、xmake build -j 12 filesystem_stdio、xmake build -j 12 runtime_tests 和 xmake run runtime_tests 通过，43 项通过。隔离 smfull3 简中 2560×1440，Test_Addons open/back 记录 accepted=74 skipped=3、rows=74。Steam 清单 SHA256 前后相同，缺图未再出现 VPK 头误读为 JPEG。
- Test_UILayout 验证视频折叠、展开、过滤菜单、密码框和取消返回。首轮视频上叠密码框直接退出未结束，手动结束测试进程。单独密码框直接退出和先关闭视频再打开密码框均正常退出。6 个模拟好友发现末行越界，增加边界限制后 u18estock_b.jpg 可见四行。未验证真实好友、手柄及自定义密码框。

### 2026-12-17 · 确认框资源布局

- 参考 Mac-Port f09f0c2，删除紧凑布局和强制字体，保留按钮命令和鼠标操作。首轮发现背景菜单与按钮叠字，退出时隐藏主菜单。扩大静态审查至 L4D360UI。
- xmake build -j 12 gameui、xmake build -j 12 runtime_tests、xmake run runtime_tests --gtest_filter=ConfirmationLayout.* 通过，两项布局测试通过。build/ui17test.ps1 b 在 smfull3 使用隔离官方资源和单独的 3752206250.vpk，简中 2560×1440 两轮 Test_Confirmation 控件边界、确认和取消回调通过，截图为 ui17bstock_dialog.jpg 和 ui17bhud_dialog.jpg。恢复测试包 DLL 并核对摘要。未测实际断线、手柄及其他皮肤。


### 2026-12-17 · 统一原生 DX11 着色器

- 移除转译兼容包、第二套查询路径和配套打包入口，保留离线分析与对照。原生 Infected 新增 112,560 键，SpriteCard 新增 10,454 键，engine_post_ps20b 新增 3,072 键。python -B scripts/shader_vcs_coverage.py --strict 仍因 58,246 个未覆盖编号等问题返回 1，未发现多登记编号。Infected 剩 24,592，SpriteCard VS 剩 3,072。未验证所有粒子输出和后处理组合。
- xmake build -j 14 render_tests、scripts/check-renderlab.ps1 -Run native17final -WithTests、xmake build -j 14 game_runtime 通过。渲染测试 165 项通过、3 项默认禁用，Render Lab Python 121 项和性能工具 32 项通过。python -B scripts/infected_replay.py --out build/native-infected-final17 单独执行原版对照，10 组最大通道误差 1/255，新增四组完全一致。
- build/native-run.ps1 在隔离包 smfull3 临时换入本次原生 DLL 和着色器包，native_9ef6690b41 挂载 6 个 Workshop 包，生成 144 只，镜头前方两次采样均为 144，6 对 Infected 组合提交，未见 DX11 绘制失败，退出码 0。测试后恢复隔离包并核对摘要。


### 2026-12-17 · 离线转译与实机尸群

- 按[工具步骤](shader-migration.md#离线转译与绘制验收)构建。python -B scripts/shader_translate.py --out build/vcs-verify --compiler build/vcs-final.exe --jobs 10 在骨骼输入修正前记录 12,417 / 12,420 份通过 WARP 创建，关联 184,326 个键，存在 6 键缺口，返回 1。全量结果只表示可编译。修正后重编 Infected VS30，未重新编译其他族。
- 新增 Infected PS30 和 PS20b 共 498 份非恒色通过。扩至 PS20、PS20b、PS30 全部缺失字节码后 1,094 / 1,122 非恒色，28 份纯色。4 个 VS30 分别与 722 份 PS30 链接，签名通过。蒙皮索引改用 DX9 D3DCOLOR 和 DX11 R8G8B8A8_UINT 后，b5cd294a 配 722 份有 718 份非恒色通过，4 份纯色。
- scripts/check-renderlab.ps1 -Run vcs17verify -WithTests 通过 Render Lab、165 项渲染测试、115 项 Render Lab Python 和 32 项性能工具测试，3 项渲染测试禁用。另跑 python -B -m unittest discover -s tests/renderlab -p 'test_shader*.py' 通过 30 项，python -B tests/renderlab/test_vcs_bindings.py 通过 3 项。
- build/ground.ps1 -Run smfull3 首次未挂载，排除该结果。补入六个本机 Workshop 包后 density_7b17247605 确认读取六包并生成 192 个模型。发现第三方 midori_original_halo.vmt 解析报错。build/vcs-crowd.ps1 -Run smfull3 复用 perf_crowd.nut，基线 vcs_66f7b7482a 命中 12 对。临时 build/vcs-game.py 和 build/vcs-pack.py 用原编号替换隔离包的 Infected 普通 VS30 和 PS30，保持深度专用 VS，build/vcs-live.ps1 -Run smfull3 首轮 vcs_eb77fb3f1f 姿态异常。修正骨骼索引后 vcs_15577837d3 创建 144 只，前方区域两次均为 144，命中 10 对，正常退出。复原原包并核对 SHA256。随机外观与动作不同，未进行逐像素实机对照。此实验只替换已登记编号，未验证高位选择，未增加生产覆盖。

### 2026-12-17 · 离线转译候选

- 在 build/translator-research 运行 compile.cmd，在仓库根目录运行 python -B build/translator-research/check.py。首次 582/598，修正 HLSL 别名后 598/598。仅编译和创建对象，未证明视觉一致性。未修改游戏源码和生产覆盖率。

### 2026-12-17 · 离线 SM5 组合扩展

- 生成 Phong、Generic、Bump、LightmappedGeneric 和部分 Infected 组合，支持 VS / PS 独立 b6 编号。原始注册 15,309 个，扩展至 1,047,921 个。隔离目录 hl2/shaders 的 341 个程序中 98 个编号完整、33 个部分、210 个未登记。6 个布局未确认，184,332 个编号仍缺失，其中 Infected 两套 PS 缺 135,648 个。其他目录第三方程序未计入分母。
- 运行 python -B scripts/shader_model_catalog.py build/windows/x64/release/game/hl2/shaders/fxc --check、xmake build -j 14 game_runtime、scripts/check-renderlab.ps1、xmake run render_tests 和 python -B -m unittest discover -s tests/renderlab -p 'test_shader*.py'。165 项渲染测试和 27 项 Python 测试通过，3 个禁用用例未运行。python -B scripts/shader_vcs_coverage.py --strict 按缺口返回 1。
- 隔离包 smfull3 验证 39 个条目。复跑 build/ground.ps1 -Run smfull3，density_41572a338d 读取同一批 6 个 Workshop 包，0、24、96、192 实例分档后清理，7,275 帧共 5,050,524 次提交，失败和拒绝均为 0。尚未与同版本原版逐像素验证全部雾效、光照和预览输出。


### 2026-12-16 · 本地 Workshop 实例和场景实体分档

- 隔离目录运行 build/ground.ps1 -Run modfour1，density_54e9445d5e。只读挂载 6 个已启用 VPK，opens.tsv 确认模型三件套来源。0、24、96、192 实例各采图，192 档 300 帧采样 p50 17.58 ms、p99 34.70 ms。整轮提交 5,449,473，失败 2,031,079，44 类均 missing PS，拒绝批次 0。不能将测量当作完整渲染性能。
- 移除高模后分批增加 768 个视野外普通道具，脚本计数 1,028→1,796→1,028。脚本预留余量，未触发 ED_Alloc 耗尽。计数不等于网络槽位占用。未改 Steam 源包。

### 2026-12-16 · 界面与视频提交验收

- 使用隔离包 modfour1 的 media 运行 xmake run video_tests，3 项通过。xmake run runtime_tests 按 ConfirmationLayout.* 和 GameSettingsLifetime.* 筛选，7 项通过。node --test tests/runtime/check-runtime-layout.test.cjs 通过 9 项。用户确认当前效果，结束确认框截图对照。

### 2026-12-16 · 分批、预热、内存与异常来源

- 交叉审查后补齐分批前的映射范围检查、显式缓存参数优先、缓存取整、模型错误重置及材质循环回退保护。保留 DX9 原有预热，DX11 只跳过旧托管纹理预热，正常上传和绑定错误检查继续执行。
- scripts/check-renderlab.ps1、xmake build -j 12 game_runtime 通过。xmake run render_tests、resource_tests、runtime_tests 分别通过 164、11、45 项。首次分批读回发现测试给整批写了同一标签，修正为按图元写入后通过。WARP 检查单组 65,536 顶点、65,538 索引的拆分及覆盖顺序。
- scripts/package-runtime.ps1 -Run modfour1 -PrepareGame 与 scripts/check-c1-highmesh.ps1 -Run modfour1 -ForceBatch 通过。density_4036f48be4 使用 512 测试上限，记录 6,564 顶点、10,138 三角形拆成 60 批。模型计数 0→96→96→0，4,178 帧提交 1,617,154 次，失败及拒绝均为零。未实测显存耗尽、真实损坏订阅包或跨挂载异步切换。

### 2026-12-16 · 高模与贴花边界压测

- scripts/check-c1-highmesh.ps1 -Run modstable17 运行 density_05414f2ec4。LOD0 原版模型 VVD 33,418 个源顶点，实例 0→96→96→0，退出码 0，拒绝批次 0，仍有 4 次预加载绘制失败。实例总量不等于单批提交量。
- xmake build -j 12 render_tests 后 xmake run render_tests --gtest_filter=NativeMesh.WarpFullDynamicGroupsRejectOverrunsAndRecover:StudioDecal.* 通过 4 项。WARP 首次读回图元编号不符，改为在顶点内直接写入唯一图元标签，8 批 65,535 顶点和索引逐像素通过，中途三种越界被拒并恢复。测试 DLL 使用合成几何走生产回收逻辑，双 LOD 的顶点和索引各超限 64 轮。未验证实际 Mod 的连续投射。

### 2026-12-16 · Mod 容量保护与资源回收

- 采用 [WOA 和 Mac-Port 通用修复](port-audit.md)，交叉审查后补充排队几何临时分配、跨 LOD 贴花回收、眼球条带范围、快照句柄复用和无效地图贴花隔离。保持协议、模型格式和 16 位索引。未引入自动分批、动态显存预算或扩大实体表。
- 执行 src/ivp/prepare-physics.ps1、scripts/check-renderlab.ps1 和 xmake build -j 12 game_runtime。xmake run 的 render_tests 159、resource_tests 9、runtime_tests 45、vphysics_tests 6 项通过。node --test tests/runtime/c1-density-evidence.test.cjs 通过 4 项。
- scripts/package-runtime.ps1 -Run modstable17 -PrepareGame 通过 39 项文件核对。scripts/check-c1-density.ps1 -Run modstable17 使用原版购物车和地面贴花，非高模极限。首轮 modstable16 重启视角偏移，测试加 -nomouse 保持镜位，保留原判定阈值。modstable17 的 density_659fdc1d75 换图和重启画面检查通过，两进程拒绝批次均为 0，仍有 16 和 4 次 DX11 失败，含 engine/preloadtexture。实际高模和模型贴花上限未覆盖。

### 2026-12-16 · 两分支逐提交移植清单

- 用 git ls-remote --heads、git rev-list --reverse、git diff --no-renames --numstat 和 --name-only -z 核对两仓库。共 1,678 个去重路径，逐提交文件列表匹配。详见[清单](port-audit.csv)。
- 只做静态审查，未改游戏代码或运行游戏。四项 P0 需通过模型修正表、贴花容量、顶点格式和材质回退测试。

### 2026-12-16 · 界面源码对照

- `node scripts/compare-ui-source.cjs` 与 `--offline` 输出哈希一致。以 c6e36f8 为共同基线，[WOA](https://github.com/stephen-cusi/left4dead2_src/tree/d7c62f7277297198c5dea3ac0491a4ac4436b1c2) 和 [Mac-Port](https://github.com/smounives/l4d2_mac-port/tree/b941ba4cf5d04adf58c1c705edb9eaa755062f77) 共筛出 64 个候选文件，其中本地 45 个未改动。WOA 的 PC 按钮高度直接取像素值，Mac-Port 更多依赖 GenericConfirmation.res。未移植社区实现，未启动游戏。

### 2026-12-16 · x64 视频、确认框和资源访问

- 新增 valve_avi 和 FFmpeg 共享库，保留原始 BIK。确认框根据实际文字计算按钮宽度并约束到可见区域，区分简中同名菜单，接入 Steam Input 配置入口。手柄变量不可用时禁用相应选择，未改变联网策略和玩法。文件系统按需记录跨线程读取结果及命中路径。
- `./scripts/check-renderlab.ps1 -Run ui-media16`、`xmake build -j 8 launcher_install`、`./scripts/package-runtime.ps1 -Run ui16c -PrepareGame` 通过，ZIP 校验 39 项。分别用 `xmake build -j 6` 和 `xmake run` 运行 render_tests、runtime_tests、resource_tests、video_tests，154、38、7、3 项通过，渲染另有 3 项禁用。`node --test tests/runtime/check-runtime-layout.test.cjs tests/resources/compare-resource-opens.test.cjs` 通过 13 项。
- 隔离启动用 `-localbaseline -profile -background 1 -insecure -testscript full.txt -traceresources full.tsv +fs_warning_level 3`。早期 ui16b 的 210 秒超时不足，ui16c 放宽到 340 秒后通过。中文 1280×720 完整播放 303 和 4175 帧，PCM 入队量等于解码量，未人工听音。背景 360 帧循环。三个动态菜单和两个按钮测试回调通过，随后本地加载 c1m1_hotel 并正常退出。英文 1440×810 带 `-novid` 复查菜单通过。未在联机中执行断开，未实测手柄、QuickMatchServer_any 或独立对照字体。
- `node scripts/compare-resource-opens.cjs --trace full.tsv` 归并 6807 个路径，6435 个至少打开一次。其余 372 个按 `audit-gameui.cjs --trace` 对照基础包，无同名 VPK 命中，散装命中 autoexec.cfg、game_instructor_counts.txt 和 whitelist.cfg。未复制个人文件。原版入口要求 left4neko.dll，临时 StockProbe 首次缺少 -game 参数，改用 -game left4dead2 后退出码 1，无可用对照日志。

### 2026-12-16 · 菜单与片头只读排查

- `node --check scripts/audit-gameui.cjs` 通过。运行 `node scripts/audit-gameui.cjs "D:/software/steam/steamapps/common/Left 4 Dead 2" "build/perf/install-optin16live/Game Root" -novid`，218 份布局、1 份清单和 7 个视频一致。模拟隐藏 valve.bik 可检出缺失。9 条命令字符串差异未确认功能缺失。
- 当前进程未传 `-nomenuvid`。x64 launcher 未登记 valve_avi，bin64 无该模块，engine 允许缺少 VBik001。未重启游戏或修改客户端，未验证实际播放、控件位置和交互。

### 2026-12-16 · 客户端启动选项

- 移除启动器在缺少 `-steam` 时自动追加 `-insecure` 的逻辑，保留手动选项、警告与连接检查。`xmake build -j 8 launcher_install`、`./scripts/package-runtime.ps1 -Run optin16live -PrepareGame` 通过，`xmake build -j 8 runtime_tests` 和 `xmake run runtime_tests` 通过 35 项。隔离版启动未传 `-insecure`，窗口实测 2560×1440，`-fps_max 0` 日志回读为 0。未测试 VAC 或联网。

### 2026-12-16 · Windows CI 缓存

- 拆分布局测试、编译和打包步骤。设置 L4D2_CI_CCACHE=1 与 L4D2_CI_SM5_HIT=true 后，本地重复执行 `xmake build -r -vD dx11_sm5`，复用着色器归档，第二次编译缓存命中 8/8。关闭这两个开关后的普通着色器构建路径保留。`actionlint .github/workflows/windows-release.yml` 通过。该小样本不代表全工程加速比。

### 2026-12-16 · 共存版自动打包

- 新增 Windows 构建与独立标签发布任务。`actionlint .github/workflows/windows-release.yml` 通过，`node --test tests/runtime/check-runtime-layout.test.cjs` 通过 8 项。`xmake build launcher_install` 和 `./scripts/package-runtime.ps1 -Run ci16verify` 在本地已有依赖下通过，ZIP 校验 32 项。用模拟 gh 验证新建、已有 Release 分支和损坏包阻断。未推送或创建标签。

### 2026-12-16 · 双入口共存

- 改造前基线 ae57127。安装包新增 left4dead2_x64.exe，安装版固定使用 left4dead2 内容目录，避免按 EXE 名查找不存在的目录。开发入口不变。安装版独立保存 video_x64.txt、videodefaults_x64.txt 和 video_x64.bak，其他用户数据路径保留。
- `xmake build -j 8 launcher_install`、`xmake build -j 8 runtime_tests`、`xmake run runtime_tests` 通过 35 项，`node --test tests/runtime/check-runtime-layout.test.cjs` 通过 8 项。
- `./scripts/package-runtime.ps1 -Run coexist17 -PrepareGame -ChineseRoot -LegacyRoot <原版根目录>` 生成 32 项，本机原安装同路径文件 0 项。运行 `./scripts/check-install-entry.ps1 -Run coexist17` 和 `./scripts/check-installed-runtime.ps1 -Run coexist17 -Persistence`。缺引擎、缺客户端及完整入口分别返回 126、126、0。无 -game 参数两次各观察 30 个模块，配置与 EMS 读回成功。原版 EXE 和隔离样板的三个原视频文件哈希保持不变。未修改 Steam 安装，未验证线上功能。

### 2026-12-16 · 单入口安装与社区资源

- `./scripts/check-local-stability.ps1 -Reloads 3`（stability_288459de6f）完成换图、任务失败后重开、三次退菜单重进和正常退出。首次街道私有内存 1435 MiB，三次重进 2004/2012/2014 MiB，显存 664/652/652 MiB，句柄 3005/3018/3018。首次重进占用抬升，之后两次合计增加 10 MiB，未证明持续泄漏。mission_lost 后采样仍为四人站立，严格团灭判定未通过。
- `xmake build -j 6 runtime_tests` 刷新 game_runtime，构建 launcher_install。运行时 35 项、渲染 154 项通过，3 项渲染用例默认禁用。`./scripts/check-renderlab.ps1 -Run deliver16warp` 通过。入口探针补入唯一允许的着色器包路径。
- `./scripts/package-runtime.ps1 -Run deliver16 -PrepareGame -ChineseRoot -LegacyRoot <本机原版根目录>` 生成 build/perf/install-deliver16/runtime.zip，32 项校验通过。原版 x86 DLL 共存，缺失或损坏的客户端被拒绝。`./scripts/check-install-entry.ps1 -Run deliver16` 返回 126、126、0。`./scripts/check-installed-runtime.ps1 -Run deliver16 -Persistence` 两次进程各核对 30 个模块，覆盖升级后配置和 EMS 读回通过。仅在中文路径隔离样板验证。
- `./scripts/check-campaign-visual.ps1 -Run realmods16fix -Smoke -High -Fixture build/test-results/realmods16/mount`。人物、第一人称模型、医疗包、粒子、天空、载入界面六个真实社区包使用隔离副本。realmods16 首轮缺 phong_ps30[215080,2]，补齐基础色 alpha 染色与环境反射组合并检查 s8。复测两图 824696 次提交零失败，未逐资产确认显示。另用 `-Run realmaps16 -Smoke -High -Fixture build/test-results/realmods16/campaign -AddonMaps confused_1,confused_2,confused_3` 验证《困惑3遗憾》三图，823618 次提交零失败。77 个原包及 addonlist.txt 哈希不变。
- `./scripts/check-visual.ps1 -Scene flashlight_occlusion` 复现 0xC0000409。等截图回调返回后再断开，复测进程退出 0，458474 次提交零失败。只修正脚本，无转储证明生产根因。specials_review 分批生成后退出正常，仍仅确认类型 1～3，保留未通过。

### 2026-12-16 · 战役、旧 Mod 与稳定性回归

- `./scripts/check-local-stability.ps1` 两轮证据在 build/test-results/stability_c86043b15d 与 stability_62bc1cea29。街道→酒店→街道、mission_lost 后重开、退离线主菜单和重进街道均完成，客户端退出 0。两次 DEAD 均报 4 人存活，改为最后一命和同帧采样后仍未确认全员死亡，保留严格失败。第二轮重开、菜单、重进显存 664/148/654 MiB，私有内存 1521/965/2005 MiB，重载较首进高 579 MiB，未确定是否持续增长。未验证在线大厅。
- `./scripts/run-campaign-review.ps1 -Run broad16 -Full -High`，第二战役后穿插独立测试，再加 `-Resume`。室内外、沼泽、暴雨战役均已加载，覆盖出生与移动转向，未全程通关或专门触发风暴。c12m5 有移动告警。水面、烟火沿用前轮实机证据，水纹候选、拖尾丢弃、爆炸尾段差异暂未确认玩家可见缺陷。
- c3m3 的 Witch 缺少 phong_ps30 静态 23680、动态 3/5/7，首轮第三战役共 1377 次失败。在原有细节混合模式 2 中覆盖 0～4 灯和水雾目标 alpha，测试检查纹理槽。`xmake build -j 8 render_tests`、`xmake run render_tests` 通过 153 项，3 项默认禁用。`xmake build -j 8 shaderapidx11` 和 `./scripts/check-renderlab.ps1 -Run broad16warp` 通过。备份旧包至 build/broad16-original.bin，仅同步新包至隔离 game/bin/shaders。`./scripts/check-campaign-visual.ps1 -Run witch16-c3 -High -Quick -Maps c3m1_plankcountry,c3m2_swamp,c3m3_shantytown,c3m4_plantation` 提交 5277290 次，零失败。随机生成未保证相同 Witch 在场。build/test-results 下 campaign-broad16 和 campaign-witch16 报告分别覆盖 53 和 4 图，均保留全套未通过状态。
- `./scripts/check-visual.ps1 -Scene flashlight_occlusion` 固定机位，售货机后地毯和柜脚光斑消失，与关灯接近。原阴影开关命令无效，已移除。手电和首次 `-Scene specials_review` 均在结束标记后异常退出 0xC0000409。特感脚本修正后正常退出，只确认类型 1～3，缺少阵列截图，未通过。证据在 build/perf 下 flashlight_occlusion-vis_bdbf4368d7、specials_review-vis_525a35ec92 和 specials_review-vis_a8947471c1。
- `./tests/runtime/new-legacy-mix.ps1 -Run mods16mix` 与 `./scripts/check-campaign-visual.ps1 -Run mods16mix -Smoke -Fixture build/test-results/legacy-mods16mix/mount -High` 通过。3 包刷新均复用，酒店到街道换图退出正常，源包摘要一致。材质贴图有替换，人物、武器、地图、导航、粒子、UI 使用原版资源重封，未证明各项命中或真实社区包兼容。离线 Node 14 项和运行时 GoogleTest 13 项通过。ZIP 预检发现 gameui.dll、materialsystem.dll、shaderapidx11.dll、dx11_sm5.bin 与装配清单不一致，未打包。

### 2026-12-16 · 转角和烟火连续帧

- 按[动态对照命令](render-lab.md#动态对照)采集 sweepwater1、sweeplight1、fx03，DX11 的 20 帧 RDC 均可回放。三组双端状态对照均报差异，固定步长未同步随机模拟。JPEG 统计见本机 build/dynamic-pairs.json。
- 水面 12 次绘制，反射和折射背景输入每帧更新。五次过渡中水面退出覆盖的像素仅 4 个未伴随更近深度。重投影后三帧亮度脉冲候选依次 77、112、94、95，约占有效点 0.05%～0.08%。全图 RGB 平均绝对差 1.46～1.90。未逐点确认水岸闪烁。
- water02 普通水花 8472/8878 在视锥外，8473/8748 超远裁剪面，8474/8748 被前景深度遮挡。后两帧各有一次绘制通过 167、173 个样本。移动场景 DX9 只有一次普通水花提交，DX11 有六次拖尾提交，均执行像素着色但通过样本为零。提交数不能替代粒子数，逐帧抽取首组六个索引投影中心，前两帧有深度失败，后四帧仅见着色器丢弃。首帧另一点 (591,260) 也仅见丢弃。详见 build/streak-pixels.json，不能外推全部片元。
- 手电地板阴影深度逐帧更新。四个窗口重投影脉冲 0、1、0、1，均在屏幕 (505,288)，周围 9×9 双端 RGB 均值差小于 0.13。地板区域 [350,600)×[210,360) 在 ±3 像素整数搜索中六帧均以零偏移最接近，平均绝对差 0.72～1.15。全图受角色、血迹和轮廓差异影响，不能据此排除局部漏光。
- fx01 爆发证据不足，fx02 出现未知粒子，均排除。fx03 使用 explosion_huge。爆发前双端 RGB 均值 25.89 / 25.86，第 4 帧峰值 179.82 / 181.04，第 7、8 帧平均绝对差 20.54、18.93。DX11 烟雾、火焰每帧分别改变 24983～25697、17938～20263 个 RGB 像素，均未改深度或模板。碎屑只在 7135～7140 出现，8 次提交中 6 次在视锥外，另 2 次未归因，全部零贡献。碎屑和拖尾报告保留退出码 2。
- 重建回放工具，恢复隔离目录两个普通 DLL 并核对 SHA256。关闭 render_capture 后 `xmake build -j 8 render_tests`、`xmake run render_tests` 通过 153 项，3 项默认禁用。`python -B -m unittest discover -s tests/renderlab` 通过 107 项。仅修改诊断和场景，未改生产渲染。

### 2026-12-16 · 材质复核与动态附件

- `capture-render-pair.ps1 -Run brick03 -Scene lighthouse_brick -Shot brick -Frames 1 -Material urban_a_brickwall_03a` 关闭颗粒并锁曝光。双端各 3 次绘制顺序一致，日志仍报告采样器、常量和裁剪变化。`python -B scripts/material_pair.py build/test-results/pair-brick03 --material models/lighthouse/props/urban_a_brickwall_03a --shot brick --roi 350 140 635 398 --out build/parity-draws/brick03.json` 测得墙体 RGB 平均绝对差 0.458，复拍 0.650，均低于同端复拍 0.970 和 1.275。裁剪差异未覆盖该区域，单级 cubemap 不涉及层间过滤。只适用于本机位。
- `shader_infected.py --table build/.gens/dx11_sm5/windows/x64/release/native_sm5_table.h --strict --out build/parity-shader/infected-full.json` 追加 history.txt 中 24 个 --log。624 个登记键的 DX9 重编与原版常量绑定一致，617 个声明一致，48 个指令摘要一致。另 7 个手电眼部发光组合的额外 TEXCOORD5 经常量条件选择 c6.x，保留严格退出码 1。未批量添加别名。字体 `font_reference.py` 逐字形分析确认硬件独立参考通过，WARP 1127～1129 帧双字形叠加峰值 2，1100、1153、1154 帧总误差高于 DX9。未调整阈值。
- 按[材质事件回放](render-lab.md#材质事件回放)运行。water01 首次只录到一个 RDC，调整诊断构建的命令列表捕获和截图时序后，water02、shadow03、light04 均录到并重放 3 帧。water01 的 DX9 与 water02 的 DX11 各有 6 次 water_ps20b[1272,1]。发布版不识别 r_waterforceexpensive，以实际输入为准。DX11 帧 8472～8474 的 t0、t1、t7 每帧内容均变化。水花 5 次提交中两次分别改变 71、76 个 RGB 像素，其余零贡献。DX9 另有 nodepth 粒子，跨次采集无法判断是否漏绘。
- 街道 light04 在 impulse 100 之前已开启手电，shadow03 切换后无手电 Pass。双端地面均有 3 次 flashlight_ps30[6912,1]，DX11 帧 6834～6836 的阴影 t7 内容逐帧变化，地面分别改变 48466、48452、48451 个 RGB 像素，深度模板不变。黑色路面另一个 Pass 三帧零贡献，保留作对照。双端全量日志仍有差异，附件变化只证明该次绘制的影响。
- `./scripts/check-renderlab.ps1` 通过。隔离测试后恢复两端原 DLL 并核对哈希，`xmake f -y --game=y --tests=y --perf_symbols=y --sdk_checks=n --render_capture=n`、`xmake build -j 8 render_tests`、`xmake run render_tests` 通过 153 项，另有 3 项默认禁用。`python -B -m unittest discover -s tests/renderlab` 通过 95 项。

### 2026-12-16 · 特殊感染者材质与逐绘制回放

- 按[组合审计](shader-migration.md#组合审计)对 `build/parity-shader/history.txt` 内 24 份历史日志逐个传 `--log`。原先 9 个缺失键有实际失败与原版 VCS 依据，补入 phong_ps30 的细节纹理、光照和手电组合。注册键 15267→15276，原有映射不变。237 个历史请求中 220 个同布局，17 个仅数值吻合。注册表中另需核实的 Infected 静态空间涉及 624 个键，严格审计仍未通过。
- 按材质来源复核流程扫描 57 张地图及 15 份非空采集的 2588 次绘制。23 项来源异常包括 15 项线框回退、3 项接口、3 项索引拒绝、2 项缺 VTF，含本地松散文件。仅灯塔破损墙体命中地图及采集。对 `pair-brick01` 的 DX9 与 `pair-brick02` 的 DX11 运行 `compare-render-captures.py --material brickwall --shader bump` 返回 2。三次绘制均有对应键，首个差异是 DX11 帧 1618 绘制 422，候选 DX9 帧 2013 绘制 312。跨次取样不能证明像素一致。碎玻璃仅复查注册和 VCS。
- `./scripts/check-renderlab.ps1` 通过。初次打包命中 WindowsApps 的 Python 占位程序，修正本机 Xmake 解释器缓存后 `xmake build -j 8 render_tests` 成功，`xmake run render_tests` 通过 153 项，另有 3 项默认禁用。`python -B -m unittest discover -s tests/renderlab` 通过 85 项。隔离目录使用新 DLL 和包执行临时 `./build/parity-special.ps1`，街道场景调用 perf_specials.nut，结果在 `build/test-results/special_64c27336`。新增 9 键实机命中 6 个，121 个请求无缺失，提交 726043 次，失败和拒批均为 0，退出码 0。未覆盖 23040 的动态 0、2、6，未重跑全战役。
- `python -B scripts/input_replay.py --out build/parity-input` 五个 Pass 通过。按[连续帧回放](render-lab.md#连续帧输入回放)使用 pair-iseq03 的感染者 60 帧，硬件容差 1 通过。pair-seq03 字体使用 `--frames 60 --require-motion --per-draw`，分别输出到 `build/parity-fonts` 和加 `--hardware` 的 `build/parity-fonts-hw`。534 次绘制，零容差均返回 2，首次超差分别为帧 1100 绘制 16 和帧 1101 绘制 12。两次 DX9 帧末颜色及两次 DX11 深度模板摘要分别一致。`font_reference.py` 独立 RGB 参考下硬件通过，WARP 在 1100、1127～1129、1153、1154 不通过。保留差异，未放宽阈值。

### 2026-12-16 · 统一提交记录

按 [Git 提交规范](../AGENTS.md#git-提交规范)重写上游基点之后的 177 条项目提交，保留上游 3 条原始记录。用 `git bundle verify` 检查本地备份，逐条核对文件树、父子关系、作者和时间。重建三个版本标签和两个本地快照，更新当前文档的提交引用。历史版本内的文件保留原文，代码未改变，未重新构建。下一步仍为材质审计。

### 2026-12-16 · 原生 DX11 移植里程碑

将性能优化、原生 MSAA 和交接文档分组提交，用 `git tag -a v0.3.0-dx11-native` 标记本地版本。保留下方测试记录，本次仅检查提交差异与标签指向。下一步继续材质审计。

### 2026-12-16 · 抗锯齿专项收尾

按用户决定保留当前实现，菜单手动操作未验、8× 额外开销未分项归因，均不单独续测。此次只调整交接顺序，检查文档链接、锚点与 `git diff --check`，未重新运行游戏。

### 2026-12-16 · 原生 DX11 MSAA

- 对照冻结 DX9 `e88acb5` 的 vvideo.cpp 和 shaderdevicedx8.cpp。保留 DX9 的 6× 和 CSAA 查询。DX11 对 BGRA8 线性与 sRGB、D24S8 和解析能力取交集，按质量索引 0 提供 2×、4×、8×。无效旧档关闭。主颜色、深度同步重建，普通 RT 独立深度，后处理按需解析和写回，Present 前解析至单采样交换链。SMAA 未启用。
- `./scripts/check-renderlab.ps1` 和加 `-Hardware` 的基础探针通过。运行 `xmake build -j 8 render_tests`、`xmake run render_tests`，152 项通过，另有 3 项禁用。WARP 64×64 斜边覆盖绝对误差总和按关闭、2×、4×、8× 为 16.666、10.666、6.650、5.000。另验局部清除、双向复制、混合采样拒绝及菜单档位。临时硬件调试探针切换 1→2→4→8→1，调试层无警告。
- [实机脚本](../scripts/check-msaa.ps1) 初次直接写隐藏变量无效，弃用该数据。改由菜单共用函数设置。有效运行 `build/test-results/aa_54a1fe9afe`，对留存日志再执行脚本末尾校验和统计。RX 9070 GRE，2560×1440，街道同机位，保留原限帧。每档 6 秒，去掉首个跨界块，GPU 为 120 帧块均值，Present 为 300 帧块分位数的平均值，显存为进程本地用量。

| 档位 | GPU ms | Present P50 / P99 ms | 显存 MiB |
| --- | ---: | ---: | ---: |
| 关闭 | 1.280 | 3.502 / 5.390 | 750.4 |
| 2× | 1.263 | 3.468 / 5.328 | 841.0 |
| 4× | 1.457 | 3.488 / 5.282 | 909.4 |
| 8× | 2.284 | 3.484 / 5.334 | 1037.0 |

- 四图机位一致。招牌 V 斜边逐行取相邻绿色通道最大差再平均，约 113、77、82、86，单条边受采样布局影响。HUD 血量数字清晰。保存 8×，无 AA 参数重启，街道换酒店后仍为 8×。两进程退出码均为 0，提交失败和拒批均为 0，隔离配置已还原。未做实体菜单点击、输入延迟、其他显卡、重 Mod 或全战役验证。短测不作无回退承诺。

### 2026-12-16 · 补录抗锯齿缺口

用 `rg -n SupportsMSAAMode src/materialsystem/shaderapidx11` 核对 native_api.cpp，大于 1 的采样数均返回 false。旧版 SMAA 记录仅供参考。本次只修订计划，未实现或实测。

### 2026-12-16 · 文档与性能专项收尾

- 合并重复状态，移除旧分工和自动续测要求。检查 Markdown 本地链接、锚点和 `git diff --check`。本次仅改文档，未重新构建或运行游戏。
- 本地监听服的历史样本、测试命令和限制见[性能记录](performance.md)。普通构建默认关闭骨骼诊断。保留原有模拟和输入时序。

### 2026-12-16 · 基础画面对照

- `./scripts/run-campaign-review.ps1 -Run final16hq -Full -High` 在当时的构建通过 57/57。后续碎玻璃和灯塔砖墙修复只做局部复测，不能将旧结果当成当前构建验收。
- 灯塔砖墙新增 40 个别名。采集 brick02 的 3 次绘制均找到匹配，仍有顺序和状态差异。感染者连续 60 帧按通道容差 1 通过。原始记录可用 `git show 44e1d97:docs/progress.md` 查阅。

## 后续记录模板

按日期倒序合并同一任务的变更、实际命令、结果和未验证范围。当前状态只留最新结论，待办及通过条件只写在“下一步”。旧记录从 Git 查阅。
