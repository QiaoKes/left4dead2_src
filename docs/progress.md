# 开发进度

## 当前状态

- Workshop 374 包隔离压测本地就绪 6.11～6.94 秒，菜单命令有超时样本。5 包恢复后合并刷新 47.48 毫秒。

- Workshop 本轮四项收尾完成。实际混合包单次更新后模型、纹理、音频读取校验通过，刷新 28.79 毫秒。附件详情提供冲突样例和当前来源。异常战役及粒子清单按[兼容策略](official-compatibility.md#workshop-启动与重复加载)处理。

- [Workshop 本地加载及更新](official-compatibility.md#workshop-启动与重复加载)已实现并发查询、完整暂存包重启恢复、单包分类刷新和附件异步扫描。隔离副本 74 个 VPK 与 1 个散装目录就绪约 3 秒，2 个 ZIP 已识别。20HUD 独立菜单及官方菜单分别验收。

- 已修复五处 UI 布局覆盖和只读附件列表。2K 简中实测引擎挂载 74 个包，附件页显示 74 行。

- x64 片头、背景播放、菜单与确认框已接入，保留 -novid。确认框沿用[资源布局](official-compatibility.md#资源布局审查)，官方简中与 20HUD 两套 2K 对照通过。

- 已实现[动态三角形分批、纹理预热修复、预算和异常定位](mod-stability.md#动态网格容量)。modfour1 实机确认分批，DX11 提交失败与拒绝批次均为 0。

- [共存版 CI](build.md#github-actions-打包) 已触发，新增编译、SM5 和依赖三类缓存。云端热缓存耗时及标签发布待验。

- 共存包 coexist17 已通过中文路径隔离安装、覆盖升级和重启读回。旧 deliver16 会替换原版入口，请勿混用。六个真实社区包混合测试发现的 Phong 组合缺失已修复，复测通过。第三方战役三张地图可加载。手电测试移出截图回调后正常退出，特感阵列和全员死亡探针仍未通过。
- 渲染细节专项收尾。14 个战役 57 张图完成分批出生和移动检查。首轮 53 张通过，第三战役 Witch 缺失着色器已修复，换包后单独复测 4 张通过。尚未达到 3.7 冻结条件。

- 沼泽水面和街道手电各完成双端 6 帧转角对照，烟火爆炸完成 8 帧对照。普通水花首帧在视锥外。移动水花拖尾零通过样本、粒子演化和阴影穿透仍待核实，严格日志对照未通过。
- 灯塔固定机位未见墙体退化。Infected 的 624 个登记键已核实常量绑定，严格指令对照仍未通过。

- 已补齐 9 个特殊感染者 Phong 组合。24 份历史日志的 237 个请求键全部登记。Render Lab 支持定位首个状态差异和 Unlit 序列首个颜色超差。字体硬件回放通过独立参考，零容差与 WARP 仍存在差异。

- `v0.3.0-dx11-native` 标记原生 DX11 主体移植完成。[3.7 基础画面冻结](dx11-rebuild.md#37-基础画面冻结)另行验收。

- 原生 DX11 默认启用。DX9 仅用于手动对照。原版 MSAA 2×、4×、8× 已按硬件能力接入，离屏与隔离实机脚本通过，专项已收尾。基础画面未冻结。
- [性能专项](performance.md)已按用户决定收尾，保留现有优化。独立服、8 人 16 特和无回退尚未验证，未达到全部帧率目标。这些限制不触发续测或重构。

## 下一步

- Workshop 发布前仍需验证真实断网、退订、大包中途断流和数百真实订阅，确认旧包可用、重连恢复和无脚本等待的菜单可操作时间稳定在 7 秒内。UI 另待 4K 回归。

- 使用真实 Workshop 高模和高清纹理验证自然超限与显存压力，记录连续贴花、缓存回收和异常资源降级。眼球及曲面细分专用路径仍单独验收。
- 核对 Windows 构建及下载包，再比较同一镜像上首次构建和后续缓存命中耗时。下次正式打标签时比对 Release 附件和构建产物摘要。

1. 优先确认重复进图的资源增长及实际游玩影响。特感阵列和团灭探针保留失败证据，复现时记录实际角色状态。无可见退化证据时暂停逐像素追踪，保留[动态对照](render-lab.md#动态对照)工具。
2. 共存版需补测 Steam 启动与双端切换，确认共享按键和 Mod 状态。冻结前用同一构建和着色器包验收全战役、旧 Mod 和隔离 ZIP。补测实际存档、插件选择、禁用恢复和天气变化。离线样包不覆盖 Workshop 同步或真实联机。

## 开发记录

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


### 2026-12-16 · 界面与视频提交验收

- 使用隔离包 modfour1 的 media 运行 xmake run video_tests，3 项通过。xmake run runtime_tests 按 ConfirmationLayout.* 和 GameSettingsLifetime.* 筛选，7 项通过。node --test tests/runtime/check-runtime-layout.test.cjs 通过 9 项。用户确认当前效果，结束确认框截图对照。

### 2026-12-16 · 分批、预热、内存与异常来源

- 交叉审查后补齐分批前的映射范围检查、显式缓存参数优先、缓存取整、模型错误重置及材质循环回退保护。保留 DX9 原有预热，DX11 只跳过旧托管纹理预热，正常上传和绑定错误检查继续执行。
- scripts/check-renderlab.ps1、xmake build -j 12 game_runtime 通过。xmake run render_tests、resource_tests、runtime_tests 分别通过 164、11、45 项。首次分批读回发现测试给整批写了同一标签，修正为按图元写入后通过。WARP 检查单组 65,536 顶点、65,538 索引的拆分及覆盖顺序。
- scripts/package-runtime.ps1 -Run modfour1 -PrepareGame 与 scripts/check-c1-highmesh.ps1 -Run modfour1 -ForceBatch 通过。density_4036f48be4 使用 512 测试上限，记录 6,564 顶点、10,138 三角形拆成 60 批。模型计数 0→96→96→0，4,178 帧提交 1,617,154 次，失败及拒绝均为零。未实测显存耗尽、真实损坏订阅包或跨挂载异步切换。

### 2026-12-16 · 高模与贴花边界压测

- scripts/check-c1-highmesh.ps1 -Run modstable17 运行 density_05414f2ec4。LOD0 原版模型 VVD 33,418 个源顶点，实例 0→96→96→0，退出码 0，拒绝批次 0，仍有 4 次预加载绘制失败。实例总量不等于单批提交量。
- xmake build -j 12 render_tests 后 xmake run render_tests --gtest_filter=NativeMesh.WarpFullDynamicGroupsRejectOverrunsAndRecover:StudioDecal.* 通过 4 项。WARP 首次读回图元编号不符，改为在顶点内直接写入唯一图元标签，8 批 65,535 顶点和索引逐像素通过，中途三种越界被拒并恢复。测试 DLL 使用合成几何走生产回收逻辑，双 LOD 的顶点和索引各超限 64 轮。未验证实际 Mod 的连续投射。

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
