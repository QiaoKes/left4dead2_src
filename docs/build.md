# Windows x64 构建与测试

构建目标为 Windows x64 的 Source 1 客户端，使用原生 DX11 和 DX9、VPhysics / IVP 及 Steamworks。编译无需安装游戏或登录 Steam，实际启动需要准备原版资源。默认进入 DX11 主菜单，画质依次取显式参数、有效保存值和内置档 0。DX9 仅作手动对照。下文隔离测试不能用于验证[原版 Workshop 与自建服](official-compatibility.md#原版-workshop-与自建社区服)。

> 构建和启动均不依赖本地增强包、OpenUSD 或外部材质制作工具。安装边界见[一键构建](#一键构建)。

## 工具链

- Xmake 3.1.3，使用近期的 xmake-repo。首次启用测试时需联网获取 GoogleTest。
- Visual Studio Build Tools 2026 的 MSVC x64/x86 工具和 Windows 11 SDK 10.0.26100.0。验证用编译器为 MSVC 19.52，工程直接传入 `/std:c++23`，并检查 `_MSVC_LANG >= 202302L`。
- 本机 Xmake 解压在用户目录。若已能运行 `xmake --version`，跳过下面这一步。命令只影响当前 PowerShell 会话。

```powershell
$env:Path = "$env:LOCALAPPDATA\l4d2-build\xmake\xmake;$env:Path"
```

## clice 代码导航

在 VS Code 中打开仓库根目录，安装推荐的 [clice 扩展](https://github.com/clice-io/clice)。工作区启用 clice 并关闭 clangd。首次检出先按下节准备构建依赖，再运行 VS Code 任务“clice: 刷新编译数据库”，或在根目录执行以下命令。

```powershell
.\scripts\update-clice.ps1
```

脚本默认生成 Release x64 游戏和测试的编译命令，可传 `-Mode debug` 切换或用 `-Xmake` 指定程序路径。编辑器配置独立保存在 `build/clice`，不改变主构建选项。增删源文件或修改 Xmake 参数后重新运行。部分旧文件使用非 UTF-8 编码，clice 对其中的非 ASCII 文本可能显示乱码或定位偏移。

## 一键构建

下方命令仅生成当前隔离开发目录。最终[单入口 ZIP](architecture.md#压缩包里有什么)将替换 `left4dead2.exe`，自带模块改用两处 `bin64/`。当前装配与加载仍使用下表中的 `bin/`，尚未完成[路径迁移和验收](runtime-paths.md#41-实施与通过条件)。禁止把现有输出直接覆盖到 Steam 目录。

在仓库根目录使用 PowerShell 7、Git for Windows 和 Windows 自带的 tar.exe。首次运行需要联网获取依赖。脚本会初始化缺失的 `src/lib`，准备 SDK 和物理源码，然后调用 Xmake。若 Xmake 不在 PATH 中，可传 `-Xmake <xmake.exe 的完整路径>`。

```powershell
# 默认构建 Release 游戏模块
.\scripts\build-win64.ps1

# 分别构建 Release 和 Debug，运行 GoogleTest
.\scripts\build-win64.ps1 -Mode both -Jobs 6 -Tests

# 用实际安装路径替换示例，-Content 会自动启用测试
.\scripts\build-win64.ps1 -Mode both -Jobs 6 -Content 'D:\SteamLibrary\steamapps\common\Left 4 Dead 2\left4dead2'
```

`-Jobs` 控制并发数，内存不足时可降到 2。两种配置分别写入 `build/windows/x64/release/` 和 `build/windows/x64/debug/`。脚本最后保留最后一种模式的 Xmake 配置。

| 相对配置目录的路径 | 内容 |
| --- | --- |
| `game/left4dead2.exe` | 启动入口，通过 `bin/launcher.dll` 进入引擎 |
| `game/bin/` | 引擎、文件系统、DX11、DX9、界面、物理、脚本、声音、Steam API 和 D3DX9 等 DLL |
| `game/left4dead2/bin/` | `client.dll`、`server.dll`、`matchmaking.dll` |
| 配置目录本身 | 编译输出、导入库及启用的测试程序 |

[装配规则](../scripts/runtime.lua)只复制二进制文件。目录不含地图、VPK、gameinfo.txt 或原版预编译着色器。脚本不写入 Steam 安装目录，也不启动游戏。不要将生成的 DLL 与原版 x86 DLL 混用。

## DX11 主菜单

先按[双地图复测步骤](official-compatibility.md#独立目录双地图复测)准备独立目录中的游戏资源，确认 Steam 已登录。关闭运行中的游戏后再重新装配。以下命令在仓库根目录执行。

```powershell
$stage = (Resolve-Path build/windows/x64/release/game).Path
$argsGame = '-game left4dead2 -localbaseline -insecure -windowed -w 960 -h 540 -novid -nojoy -nobreakpad +sv_lan 1'
$p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -ArgumentList $argsGame -PassThru -RedirectStandardOutput "$PWD/build/dx11-window.log"
$p.WaitForExit()
$p.ExitCode
Select-String -Path build/dx11-window.log -Pattern 'ShaderAPI:|DX11:'
```

默认加载 shaderapidx11.dll。确认 `-insecure` 提示后，使用左右方向键检查主菜单卡片和中文说明。可在控制台执行 `mat_setvideomode 1024 768 1`，检查改变分辨率后仍可导航。`-localbaseline` 仅用于隔离测试，跳过首次 Steam 云和文件关联选择，不修改这些偏好。启动早期日志使用标准输出，菜单和地图日志可另加 `-condebug`。

### DX11 双地图复测

先按[双地图复测步骤](official-compatibility.md#独立目录双地图复测)放好地图与 compatibility.nut。复用引擎测试脚本，保持游戏窗口可见以接收输入。

```powershell
Copy-Item tests/runtime/dx11map.txt "$stage/left4dead2/testscripts/"
$p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -PassThru -ArgumentList "$argsGame -testscript dx11map.txt -condebug -conclearlog"
$p.WaitForExit()
$p.ExitCode
Get-Content "$stage/left4dead2/console.log" -Tail 150 | Select-String 'DX11:|COMPAT_PASS|setpos|Wrote'
```

核对本次运行的两条 COMPAT_PASS、移动前后的坐标、退出码和 screenshots 下新生成的 dx11_hotel_final.jpg、dx11_streets_final.jpg。脚本按固定时间等待，在加载较慢的设备上请检查截图时地图是否已就绪。单独的 COMPAT_PASS 只验证脚本绑定与本地游戏状态。

### C1 本地预览与同机位对照

**此处只复现含可选成品的 C1 预览样板。** [Play-C1.cmd](../tests/runtime/Play-C1.cmd)启动前检查 `local/materials.kv`，E/B 同为档 3，R 也会加载增强包。数字 0、3 均使用空包根并关闭 SMAA，可直接试玩两档。验证引擎本身请直接用[无包命令](#固定视角画面对照)，无需制作任何素材。

先完成上面的 Release 构建和隔离原版资源准备。旧开发树需重新运行 [prepare-runtime.ps1](../scripts/prepare-runtime.ps1)，包含 C1 四图的地图、导航和更新。按[材质审计](remix-alignment.md)准备已核实的离线输入，缺失时不能使用空素材替代。以下名称须未被使用。

~~~powershell
xmake build -j 2 launcher_install
node scripts/c1-materials.cjs review1 --tile hdr01 --surface soft-v1 --survivor bc5-v1 --robe cloth
./scripts/prepare-c1-preview.ps1 -Run review1 -Pack review1
./scripts/check-c1-preview.ps1 -Run review1 -Variant enhanced
./scripts/check-c1-preview.ps1 -Run review1 -Variant stock
$out = 'build/perf/install-review1'
$on = (Get-Item "$out/enhanced-c1_*").Name.Split('_')[-1]
$off = (Get-Item "$out/stock-c1_*").Name.Split('_')[-1]
./scripts/compare-c1-preview.ps1 -Run review1 -Enhanced $on -Stock $off
node scripts/c1-stability.cjs "$out/enhanced-c1_$on" "$out/stock-c1_$off"
~~~

每轮单独归档。再次测试后按日志指定本次的两个十位编号。输出的 Compare 页面只引用同一份 ZIP、相同脚本的本地截图，排除四张可变化的出生视角。两个进程均使用 DX11 档 3，要求日志确认 Ultra 三遍。单独切换抗锯齿见 [SMAA 实机复验](smaa.md#实机复验)。stock 显式选择空包根，原版材质仍使用当前 DX11 渲染。看挂袍时注意烟雾与教学提示，商场暗墙只作手电近景，另看扶梯大厅。程序 ZIP 不含本地成品或原版游戏数据。

退出测试进程后打开样板外层的 [Play-C1.cmd](../tests/runtime/Play-C1.cmd)。数字 1～4 选章节，E 选增强，B 选空包，两者固定档 3。S 载入增强包并使用已保存的画质，尚未设置时为档 0。进入「视频 → 高级 → 抗锯齿模式」，点预设循环选档或单独调整各项，保存后退出再选 S。R 从酒店开始一局增强合作战役，日志位置为 `Game Root/left4dead2/c1-session-*.log`。日志可能包含玩家名和本地信息，留在隔离目录。完成后对单份记录执行 `node scripts/c1-campaign-evidence.cjs "<日志路径>"`。

#### 画质设置回归

用单独的隔离样板运行 [启动优先级](../scripts/check-dx11-profile.ps1) 和 [菜单操作](../scripts/check-dx11-menu.ps1)。前者要求无已有画质文件，后者保留并恢复已有文件。原有配置、EMS 和存档沿用原位置。

~~~powershell
./scripts/package-runtime.ps1 -Run quality1 -PrepareGame
./scripts/check-dx11-profile.ps1 -Run quality1
./scripts/check-dx11-menu.ps1 -Run quality1
./scripts/check-dx11-menu.ps1 -Run quality1 -Height 1440
~~~

测试从主菜单进入原生高级视频选项。[菜单用例](../tests/runtime/dx11-menu.cjs)通过控件操作、键盘和手柄键码核对焦点、重置、取消、重新打开、自定义联动、保存与重启。测试带 `-nojoy`，方向键、摇杆和 A/B 键码覆盖窗口的输入处理。实体手柄连接、实际摇杆输入和其他字号的排版仍需现场检查。

#### C1 隔离包复验与已知限制

2026-12-14 的 `c1studio17` 配套本地包为 `robe01`。以下记录保存在 `build/perf/install-c1studio17/`。ZIP 的 SHA-256 为 `EE1E31D83C86D1F99EA1E0BCC6C2069562DEAFF40985A7C11AE54A21A45C3942`。复核时先比对 `coverage.json` 中的 ZIP 和清单摘要，避免混入其他版本。

| 项目 | 同构建记录 | 结论与边界 |
| --- | --- | --- |
| 装配与回退 | `install.json`、`sentinels.json`、`9f1abe2987` 增强、`3a85b39580` 空包、`7aa862f304` 补充路线 | 31 个程序文件和 9 个哨兵摘要一致，包含旧 DLL、配置、存档、EMS 与本地包样例。档 3 两组各 15 图，11 个同机位可比较。补拍 20 个机位后合计绘制清单全部 55 项，保留原版的两种睡袋、货架和烟灰缸不计入覆盖 |
| 画质配置 | `profile_01379d379e`、720p `menu_0aae4767a7`、1440p `menu_f07c75a656` | 九组启动覆盖无配置、v1/v2、命令行覆盖与无效值。两种分辨率各采集编辑 11 图、重启 4 图，均保存并恢复 `v2 3001100`。无配置默认档 0 |
| 旧 Mod | `cycle-stability.json` 和五张 `cycle_*.jpg` | 同进程街道地面 VTF 依次来自离线 Workshop 样例、手动包、经酒店返回后的手动包、停用后的原版、恢复后的 Workshop 样例。首尾检查点本地显存相差 −5 MiB，仅为单次采样。该轮原始控制台记录已被后续场景覆盖 |
| 正常战役 | `audit_aa22a742e7` | 负对照记录到按钮 152，播放、淡出、停声分别在 tick 440、500、533，正式判定为 `campaignAccepted=false`。仍需真人正常合作完成三次安全屋交接、商场警报、加油和撤离 |

复跑[旧 Mod 五阶段检查](../scripts/check-c1-addon-cycle.ps1)时使用[全新样板和离线样例](official-compatibility.md#只读挂载开发对照)。新版驱动在客户端退出后将原始记录移到样板外层的 `cycle-console.log`。用 `node scripts/c1-stability.cjs "<样板目录>"` 回读。旧样板缺此文件时才尝试原游戏目录的 `console.log`，后续机位可能已覆盖它。

增强和空包两组均出现 `joint27`、`block size 16` 和地图模板警告。正常路线中的反光、烟火遮挡和场景切换仍需现场复核。存档哨兵只证明文件保留，合作模式的存读限制见下节。真实 Workshop 订阅、自建服联机和长期内存稳定性另验。里程碑签收进度见[进度页](progress.md#c1-预览签收)。

#### 合作模式存档边界

运行 [check-c2-save-rejection.ps1](../scripts/check-c2-save-rejection.ps1) -Run quality1，核对未启作弊时的原生拒绝与存档目录前后摘要。当前 [服务端](../src/game/server/cstrike/cs_gameinterface.cpp)限定最小、默认、最大槽位均为 18。即使指定 -maxplayers 1，本地合作仍走[多人存读限制](../src/engine/host_saverestore.cpp)。保持现有存档文件，不为通过测试开启作弊或修改槽位。另验 EMS 跨进程读回与[战役玩家状态交接](../src/game/server/terror/playerchangelevel.cpp)，两者均不能代替真实 .sav 读回。

#### 正常战役事件与反例

每次原生 `map_transition` 后，[服务端](../src/game/server/terror/playerchangelevel.cpp)在真人生还者保存完成和下一图恢复、必要的重生处理结束后输出 `C1_PLAYER`。每条快照只含地图、局内 userid、角色、存活标志、生命、临时生命及急救和药品两栏的物品 ID（0 为空）。在报告的 `transfers` 中按相邻地图和局内 userid 配对。每次至少要有一对，所有已记录的保存都要有恢复。旧日志缺快照时只保留部分证据。用 `changed` 逐项核对重生、接管机器人和临时生命衰减等情况，数值变化本身不判失败。这里观察的是两端玩家状态，未覆盖完整背包或存档文件。用 `node --test tests/runtime/c1-campaign-evidence.test.cjs` 离线检查配对与反例。

R 选项以 `-condebug` 记录控制台，进程退出后归档并恢复原有 `console.log`。运行时保留命令窗口，不要同时启动第二个客户端。Release 隐藏了 `con_logfile` 和 `net_showevents`，因此[事件分发器](../src/engine/gameeventmanager.cpp)只对已有的指定服务端事件复用原日志输出，不注册监听、不创建事件。额外的[只读观测](../src/public/c1_campaign_audit.h)仅在本地监听服同时指定 `-localbaseline -insecure -c1audit` 时启用。[引擎](../src/engine/sv_main.cpp)按图记录合作模式、局域网、测试脚本、当前作弊状态及本进程是否曾尝试开启作弊。即使同一帧里开关作弊，也会留下独立记录。观测不更改开关、玩法、存档或协议。

[验收脚本](../scripts/c1-campaign-evidence.cjs)逐图匹配服务器与客户端地图，要求三次原生交接、商场同轮报警与关停、终局开始、加油、车辆离场和胜利。商场以 [ambient_generic](../src/game/server/ambientgeneric.cpp) 的原版实体 `sound_alarm`（Hammer ID 8572605）为准。记录实际播放、玩家触发按钮 320879 后的淡出和音量降到阈值时服务端发送的停声指令。教学事件 `explain_mall_alarm` 可能没有监听器，`player_use` 只表示使用目标，两者均为辅助信息。三阶段缺项时返回失败，已完成的其他环节可在 `partial` 中查看。服务端停声记录不能证明最终听感，仍需现场核对声音、Director、碰撞和画面连续性。本地日志可编辑，不能用于第三方防作弊认证。

用已含新版 engine 和 server 的[隔离 ZIP 样板](runtime-paths.md#zip-装配与验收)执行 `./scripts/check-c1-audit.ps1 -Run c1audit09`。[负对照](../tests/runtime/c1_audit_probe.txt)只进入商场，用测试脚本激活警报并按下对应按钮。[驱动](../scripts/check-c1-audit.ps1)检查退出码、模块和样板哨兵，记录到 `build/perf/install-c1audit09/audit_<编号>/`。运行 `node scripts/c1-campaign-evidence.cjs "<归档目录>/console.log" --negative-control` 可离线重验。只有观测完整且正式验收拒绝这份记录才通过负对照。它和固定机位快验都不能作为正常战役通关记录。

样板 `c1audit08` 使用自定义日志变量时没有生成记录，改用 `-condebug` 后发现 Release 也拒绝事件变量。换用指定事件观测后，`c1audit09/audit_e56e798847` 退出 0，记录了原生 `round_start`、`server_cvar` 的 `sv_cheats=1`、独立的作弊启用回调和冷却脚本输出。播放、按钮淡出和停声分别在 tick 441、501 和 534，正式验收因 `scripted=1` 拒绝。尚未取得正常四图通关日志。


### 固定视角画面对照

**无包引擎对照。** 在[隔离 Release 目录](#dx11-主菜单)准备对应地图。确认没有额外挂载或测试 VPK。用 PowerShell 7 在仓库根目录逐次运行，脚本给每轮创建独立空包根，固定 SMAA 关闭，保存启动参数、实际脚本、相机、六模块摘要、日志和截图。

~~~powershell
foreach ($scene in 'pbr_temporal','pbr_swamp') {
    foreach ($q in 0,3) {
        ./scripts/check-visual.ps1 -StockLighting -Scene $scene -Quality $q -HighInputs
    }
}
foreach ($swamp in $false,$true) {
    $common = @{StockLighting=$true; Scene='lighting_sources'; HighInputs=$true; Swamp=$swamp}
    ./scripts/check-visual.ps1 @common -Quality 0
    ./scripts/check-visual.ps1 @common -Quality 3
    ./scripts/check-visual.ps1 @common -Quality 3 -Omit shadowfilter
    ./scripts/check-visual.ps1 @common -Quality 3 -Omit ssgi
    ./scripts/check-visual.ps1 @common -Quality 3 -SceneView 5
}
~~~

[诊断场景](../tests/runtime/lighting_sources.txt)在街道或沼泽临时放置同款原版角色和点光，固定曝光记录点灯前、点亮、熄灭、切换手电，再恢复自动曝光往返转动。手电初始状态依地图而定。`-HighInputs` 请求原生高档材质和投影深度，须核对实际绑定，去掉该参数可复查本机原设置。`-Omit` 还支持 `gtao`、`ssr` 和 `pbr`，关闭 PBR 会连带关闭 IBL 与 SSR。普通 `-Pack stock` 不保证空包根。

用 [compare-lighting.py](../scripts/compare-lighting.py) 读取 `lighting_sources-vis_` 后的编号，需 NumPy 和 Pillow。示例见[验收记录](dx11-acceptance.md#无包光照跨战役对照)。配对时可加 `--html`，在 `build/perf/` 输出引用原图的滑块页面。一次只改变档位或一个开关。两轮都加 `-NoGrain` 可请求关闭原生胶片颗粒。分项 5 单独看动态漫反射，不能与正常画面混比。按[无包验收](visual-upgrade.md#无包画质对照)另行复核真实游玩。

**可选 DX9 旧材质对照。** 需要定位后端差异时，准备上面的 compatibility.nut，依次运行两个后端。脚本固定相机，角色、粒子和手电筒仍随模拟变化。

```powershell
Copy-Item tests/runtime/rendercompare.txt "$stage/left4dead2/testscripts/"
foreach ($backend in 'dx9','dx11') {
    $api = if ($backend -eq 'dx9') { '-shaderapi shaderapidx9.dll' } else { '-dx11quality 0 -dx11smaa 0' }
    $argsCompare = "-game left4dead2 $api -localbaseline -insecure -windowed -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript rendercompare.txt -condebug -conclearlog +mat_queue_mode 0 +sv_lan 1"
    $start = Get-Date
    $p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -ArgumentList $argsCompare -PassThru -RedirectStandardOutput "$PWD/build/$backend-render.log"
    $p.WaitForExit()
    if ($p.ExitCode -ne 0) { throw "$backend exit $($p.ExitCode)" }
    foreach ($scene in 'roof','room') {
        $shot = Get-ChildItem "$stage/left4dead2/screenshots/render_$scene*.jpg" |
            Where-Object LastWriteTime -ge $start | Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if (!$shot) { throw "$backend missing $scene" }
        Copy-Item $shot.FullName "build/$backend-$scene.jpg"
    }
    Copy-Item "$stage/left4dead2/console.log" "build/$backend-render-console.log"
}
```

检查两图的 COMPAT_PASS 和 getpos 输出。酒店视点约为 (518, 5632, 2974)，街道约为 (2270, 5112, 510)。街道应有 mat_fullbright 0。DX11 可单独加 `-dx11nopost` 关闭曝光和色调映射，或用 `-dx11bloom 1` 检查 Bloom。两者同时传入时关闭后处理。正式对照不加这些参数。FP16 仅用于引擎内部，最终输出仍为 SDR。

脚本为两次加载各预留 30 秒。若仍在加载时执行了定位命令，或第二张图仍打印酒店坐标，该次对照无效。两图均须核对实际画面和退出码。高画质专项在两个后端使用相同的 `-noborder +gpu_level 3 +gpu_mem_level 2 +mat_bumpmap 1 +mat_specular 1 +r_flashlightdepthtexture 1`。这些参数只用于复测，不改玩家默认设置。

双地图脚本只比较 DX9 和 DX11 旧材质。日常先跑 [Render Lab](#render-lab)，需要实机定位时再选[单场景复测](dx11-acceptance.md#只跑一个场景)，涉及换图和资源释放时再跑完整双地图。只有依赖显式 PBR 输入的专项才需要原生声明或匹配成品。

**性能采样另跑。** 上述两组对照都在 720p 读回截图，双后端脚本还会切换地图，并强制同步单线程材质模式。测量四档光照时沿用 300 FPS 上限，按[采样流程](performance.md#可复现的采样流程)在 1440p 采集稳定游玩时段，分开记录应用提交和显示间隔。外部分析工具不参与游戏构建或发布装配。

DX11 诊断开关可单独使用。

- `-dx11stats` 每 300 次 Present 输出帧间隔中位数和 P99，通过 DXGI 查询当前进程本地显存用量（MiB，查询不可用为 -1）。间隔包含模拟、垂直同步及加载等待，不能用来计算单项 GPU 开销或剩余预算。退出时按 Shader 汇总跳过的绘制。静态上传字节和刚性实例合批次数为整次运行累计值。
- `-dx11poststats` 每秒打印主视图曝光、直方图、LUT 权重、局部对比度、暗角、噪点及运动模糊样本数。主场景绘制后客户端会把曝光重置为 1，DX11 使用绘制时保存的值。调试时临时设置 `mat_force_tonemap_scale 2` 可检查曝光是否传递，随后恢复为 0。强制曝光截图不参与正式对照。

`-localbaseline` 跳过常规插件扫描。测试本地 VPK 时可给 `-dx11snapshot` 加 `-vpk <包基名>`，在包内用 `materials/vgui/left4dead2logo.vmt` 引用不同的原版 VTF。对照移除参数前后日志中实际加载的纹理路径。此项只覆盖显式挂载，Workshop 需要另测。

## DX11 材质预览

在上述启动参数末尾加 `-dx11preview`，可单独显示原版街道背景和透明标识，按 Esc 或关闭窗口退出。此路径不启动完整客户端。

快速复测可将参数改为 `-ArgumentList "$argsGame -dx11snapshot"`。引擎在 Present 前读取后缓冲区，覆盖独立游戏目录下的 `left4dead2/dx11-preview.tga`，提交画面后退出。普通预览不执行回读。两张原版 VTF 带 `NOMIP`，日志中 `fileMips` 为文件层数，`uploadedMips` 均应为 1。

手动对照 DX9 时将上述 `-ArgumentList $argsGame` 改为 `-ArgumentList "$argsGame -shaderapi shaderapidx9.dll"`。指定错误的模块或无效硬件适配器应返回非零退出码，不会自动切到 DX9。复测地图时使用[带脚本的 DX9 命令](official-compatibility.md#独立目录双地图复测)。

## 手动构建与分模块调试

运行以下完整构建命令前，先准备好下文的 `src/lib` 及物理源码。

```powershell
.\src\lib\prepare-win64.ps1
.\src\ivp\prepare-physics.ps1
xmake f -y -p windows -a x64 -m release --game=y --tests=n --sdk_checks=n
xmake build -j 6 game_runtime
```

调试单个模块可将 `game_runtime` 换为 `engine`、`client`、`server`、`vphysics`、`shaderapidx11` 或 `shaderapidx9`。完成后再次构建 `game_runtime` 更新装配目录。若只检查最小工具链，无需准备游戏依赖。

```powershell
xmake f -c -p windows -a x64 -m release --game=n --tests=n --sdk_checks=n
xmake -v tier0
```

## 依赖仓库与 Git LFS

`src/lib` 来自 [QiaoKes/left4dead2_libs](https://github.com/QiaoKes/left4dead2_libs)，由主仓库的 Git 子模块指针固定版本。首次检出或从旧地址切换时，在主仓库执行以下命令。只有还原旧版 LFS 文件才需要 Git LFS。

```powershell
git submodule sync -- src/lib
$oldSkip = $env:GIT_LFS_SKIP_SMUDGE
try {
    $env:GIT_LFS_SKIP_SMUDGE = '1'
    git submodule update --init -- src/lib
} finally {
    $env:GIT_LFS_SKIP_SMUDGE = $oldSkip
}
.\src\lib\prepare-win64.ps1
```

依赖提交 [f8485b4](https://github.com/QiaoKes/left4dead2_libs/commit/f8485b44883de49591bd2d0a166f8bb66efc3d35) 将 `.gitattributes` 恢复为普通文本。以上命令跳过历史 LFS 库，可按需运行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 取回旧 x86 导入库。

已抽查 `src/lib/public/tier0.lib` 为 x86。x64 工程使用 Xmake 的 `add_deps("tier0")` 链接本次生成的导入库，不将整个预编译目录加入搜索路径。接入其他模块时先核对每个库的目标架构。

### 物理和音频

[物理准备脚本](../src/ivp/prepare-physics.ps1)从 [WOA 的固定提交](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a) 导出 IVP 和 VPhysics，保留许可文件。优先使用含该提交的相邻检出，否则从 GitHub 拉取。也可为一键脚本指定 `-PhysicsRepository` 路径或 Git 地址。源码缓存在被忽略的 `src/ivp/vendor/`。若缓存不完整或版本不同，请先将其移出再重试。

语音使用源码编译的 Speex，MP3 使用 minimp3。缺少 x64 Bink 时跳过相关视频，未接入旧 AVI 和 TrackIR 组件。两个后端均不需要 DXVK。DX11 链接 Windows SDK 的 d3d11、dxgi。DX9 着色器继续使用安装资源中的 .vcs，DX11 通过 [Xmake 规则](../src/materialsystem/shaderapidx11/shaderbuild.lua) 调用 Windows SDK 的 `fxc.exe` 离线编译 SM5，并将 DXBC 嵌入 DLL。

### 可选的 x64 SDK 检查

准备脚本从 Valve Source SDK 2013 和 Microsoft.DXSDK.D3DX 获取固定版本文件，校验 SHA-256，输出到 `src/lib/win64/`。其中 `lib/` 用于链接，`bin/` 存放运行库，`licenses/` 保留许可说明。先完成准备步骤再运行以下命令。

```powershell
xmake f -c -y -p windows -a x64 -m release --game=n --tests=y --sdk_checks=y
xmake build win64_sdk_tests
xmake run win64_sdk_tests
```

测试使用项目的 Steam 头文件和 `VERSION_SAFE_STEAM_API_INTERFACES`，验证客户端和服务端初始化入口、上下文所需符号能链接并加载，不调用 Steam 初始化。旧库与新库的导出集合不同，客户端仍需核对接口版本。另两个用例检查 D3DX9 版本及 JPEG 解压结构体兼容性。JPEG 使用 Xrepo 的 libjpeg-turbo 3.1.4+1（JPEG 6 ABI），与引擎的 `JPEG_LIB_VERSION=62` 对齐。

## Render Lab

Release x64 启用 `--game=y --tests=y`，Python 3.10+ 安装 NumPy 和 Pillow。日常运行 `./scripts/check-renderlab.ps1`，批量执行 WARP 离屏渲染。加 `-WithTests` 同时跑渲染 GTest 和 Python 反例。硬件计时用 `-Hardware`。详见[离屏测试、黄金图与失败诊断](render-lab.md)。

涉及材质绑定或 DLL 时再跑[模块测试](#googletest)。需要确认整条流程时，在准备好两张地图的隔离目录上运行以下命令。加 `-PlanOnly` 只检查计划和输入。

```powershell
./scripts/check-campaign-visual.ps1 -Run "smoke-$(Get-Date -Format yyyyMMddHHmmss)" -Smoke
```

单进程从酒店换到街道，各留一帧。集中验收时使用[实机光照与全战役快检](dx11-acceptance.md#实机光照与全战役快检)，按档和战役复用进程。正常运动、完整战役和画质签收单独安排。性能数据按[快速性能回归工具](performance.md#快速性能回归工具)处理。

## GoogleTest

```powershell
xmake f -c -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y
xmake build -j 6
xmake test -v
xmake run tier0_tests --gtest_filter=Tier0.AtomicOperationsCross32BitBoundary
```

将模式替换为 `debug` 即可验证调试版本。配置命令的 `-c` 清除旧配置，构建时的 `-r` 强制重编译。日常迭代可省去这两个选项。`xmake test -v` 可能触发其他目标重编译。小改动优先构建并运行受影响的测试目标，直接运行已有测试程序前确认它和相关 DLL 已更新。需要逐个查看全部用例时运行 `xmake run tier0_tests`。Xmake 汇总中的一个测试项对应一个 GTest 可执行程序，实际用例数看 GTest 输出。

[测试配置](../tests/xmake.lua) 固定 GoogleTest v1.17.0，通过 Xrepo 的原生 Xmake 配方构建，使用 `gtest_main`。测试程序链接本仓库生成的 DLL 导入库。新增用例时优先扩展对应模块的测试，使用标准 GTest 断言和筛选参数。

运行 `xmake test -v` 前可将环境变量 `L4D2_CONTENT` 指向含 `pak01_dir.vpk` 和 `maps/c1m1_hotel.bsp` 的目录。着色器测试还读取同级 `hl2/shaders/fxc/`。未设置时会跳过这两项，其他用例仍会运行。自动化验证覆盖缓存高位 ID、VPK 覆盖与卸载、模型布局、物理、脚本、音频、模块加载及接口查询。Steam 检查不登录账号，地图和 Shader 文件头检查不涉及游戏渲染。

## tier0 差异与复核

源文件清单见 [tier0/xmake.lua](../src/tier0/xmake.lua)。对照 [原始 VPC](../src/tier0/tier0.vpc) 和 [参考 Fork 的 tier0 配置](https://github.com/stephen-cusi/left4dead2_src/blob/24f62787776a038b0f97eaa0375be46762b2bd2a/src/tier0/CMakeLists.txt) 时，注意以下差异。

- Windows x64 复用参考提交的部分数学函数、CPUID、64 位对齐、线程与内存适配。没有引入 ARM64 专用依赖。与原 VPC 一样，`tier0` 不编入 `memoverride.cpp`。
- x64 下关闭旧小块堆和 dlmalloc，使用动态 CRT（Release 用 MD，Debug 用 MDd）。后续模块需保持同一配置下的运行库一致，并验证跨 DLL 分配释放。
- 使用 Windows SDK 资源头。第一阶段关闭 RAD Telemetry 和 ETW，Pentium 4 性能计数器使用现有空实现。保留断言对话框和小型转储，只有 `minidump.cpp` 使用 `/EHa`。
- 在 VS 开发者终端运行以下命令。预期机器类型为 `8664`，映像为 PE32+，测试框架不应出现在 DLL 依赖中。

```powershell
dumpbin /headers build\windows\x64\release\tier0.dll
dumpbin /dependents build\windows\x64\release\tier0.dll
dumpbin /exports build\windows\x64\release\tier0.dll
```
