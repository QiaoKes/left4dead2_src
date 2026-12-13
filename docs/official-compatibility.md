# 官方版本兼容性专项

首轮使用 Steam App 550 的 Build `26770911`、PatchVersion `2.2.4.3`。版本取自安装清单和 `steam.inf`。客户端日志中的引擎 Build 是另一个编号。验收进度见[开发记录](progress.md)。

## 来源和取舍

对照共同基线 `c6e36f8`、[WOA 1f95502](https://github.com/stephen-cusi/left4dead2_src/commit/1f95502c9fff172142a6ab2b7be8c6f8131df305)、[Mac-Port f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84) 和本仓库 `78e3977`。仅复用适合 Windows x64 的实现，沿用 Xmake、IVP 及 Steamworks，当前默认 DX11，手动选择 DX9 作对照。无需手动检出两个参考仓库。IVP 和 VPhysics 仍由[准备脚本](../src/ivp/prepare-physics.ps1)从固定的 WOA 提交取得。1.4 随相关改动验证，[第四阶段](roadmap.md#第四阶段--兼容性与发布)汇总发布结果。以下离线步骤只覆盖本地脚本和场景，真实订阅、好友大厅与原版服务器需单独验证。

| 来源 | 已接入 | 尚需验证或暂缓 |
| --- | --- | --- |
| WOA | 沿用 1.2 的 x64 基础库、模型、IVP 等修复。补入 GetMapName，音频搜索包含 update | 复核实际播放和 Mod 声音覆盖。暂不引入 ARM64、DXVK 打包或 Steam 占位实现 |
| Mac-Port 脚本 | 补充全局函数、NetProps、EntityOutputs、ResponseCriteria、玩家、动画、实体、Director、导航网格、区域和梯子。Squirrel 接收原生 64 位整数 | 逐项核对签名和副作用。NetProps 仅跟随已知布局的代理，未知代理不能按网络压缩位数直接写入 |
| Mac-Port 生命周期及扩展 | 导航对象释放脚本句柄。AI 自定义错误文本用进程内索引，保留原有 32 位存档字段。按文件系统枚举顺序分别读取 mapspawn_addon.nut | 单独核对存档恢复、真实 VPK 组合和 Workshop。暂缓游戏规则、SaveConvar、网络、Metal 与物理桥接改动 |
| 本地运行问题 | 补建 ServerBrowser。绳索材质在客户端关闭阶段释放 | 继续验证多次进出地图、原版 UI、画面和声音 |

## 注册名核对

在 Mac-Port 相对共同基线变动的 `src/game/**/*.cpp` 中，按文件提取直接调用的 `DEFINE_SCRIPTFUNC`、`ScriptRegisterFunction` 及其命名变体，以脚本可见名去重。相对本仓库 `78e3977`，下列 12 个文件多出 270 项，工作区均找到同名注册。条件编译、同文件不同类的同名方法、参数及执行结果需另行核对。

| 文件（省略 .cpp） | 新增注册名 |
| --- | ---: |
| vscript_server | 64 |
| nav_mesh、nav_ladder、terrornav | 19 + 15 + 68 |
| director、terrorplayer、terrorweapon | 33 + 19 + 10 |
| baseanimating、basecombatcharacter、baseentity、baseflex、triggers | 24 + 1 + 11 + 3 + 3 |

其中 vscript_server 的直接全局注册从共同基线的 57 项增到 89 项。GetMapName 同时见于两个分支，其余新增 31 项来自 Mac-Port。

## 离线回归

`GameFiles.MapSpawnAddonsReadEachMountedCopyInOrder` 构造两个 VPK，分别加入同名脚本、字母排序更早的脚本和同前缀脚本。验证枚举只返回两份目标脚本，每条路径读到对应包的内容，普通相对路径读取仍遵守挂载优先级。`VScript.PreservesNativeUInt64WhenPushingToSquirrel` 从 C++ 传入第 40 位为 1 的整数，在脚本端右移后检查高位。两项随现有 GTest 运行，不需要启动 Steam。

## 独立目录双地图复测

完成[构建](build.md)及 `xmake test -v` 后再启动游戏，避免装配过程覆盖运行中的模块。使用已登录的 Steam 客户端，准备干净的独立运行目录。以下命令在仓库根目录执行，首次准备时将安装路径替换为本机实际位置。

```powershell
.\scripts\prepare-runtime.ps1 -Install 'D:\software\steam\steamapps\common\Left 4 Dead 2'
$stage = (Resolve-Path build/windows/x64/release/game).Path
$mod = "$stage/left4dead2"
New-Item -ItemType Directory -Force "$mod/testscripts","$mod/scripts/vscripts" | Out-Null
Copy-Item tests/runtime/compatibility.txt "$mod/testscripts/"
Copy-Item tests/runtime/compatibility.nut "$mod/scripts/vscripts/"
if (Test-Path "$mod/console.log") {
    Move-Item "$mod/console.log" "build/previous-$(Get-Date -Format yyyyMMddHHmmss).log"
}
$p = Start-Process "$stage/left4dead2.exe" -WorkingDirectory $stage -PassThru -ArgumentList '-game left4dead2 -shaderapi shaderapidx9.dll -testscript compatibility.txt -localbaseline -insecure -windowed -w 1280 -h 720 -novid -nojoy -condebug -conclearlog -nobreakpad +sv_lan 1'
$p.WaitForExit(145000)
$p.Refresh()
$p | Select-Object HasExited,ExitCode
Select-String -Path "$mod/console.log" -Pattern 'COMPAT_|AN ERROR|CALLSTACK|Failed to load sound'
```

上述命令显式指定 DX9，供迁移期复现原基线。2.4 验证默认 DX11 时移除 `-shaderapi shaderapidx9.dll`，核对实际加载的后端。检查本轮日志依次出现 `COMPAT_PASS c1m1_hotel` 和 `COMPAT_PASS c1m2_streets`、两张新截图以及退出码 0。脚本检查全局注册、地图名、玩家模型和生命值、响应条件、实体输出及导航查询。超时、脚本异常或缺少任一检查点均需排查。固定等待时间可能受机器负载影响。

同名脚本复测时，仅在独立目录的 `update` 和 `left4dead2` 下分别新建 `scripts/vscripts/mapspawn_addon.nut`，写入不同的 `printl` 标记。每张地图应按上述顺序各打印一次。已有文件时停止并换干净目录，结束后只移除自行新建的探针。此项覆盖散装文件，显式 VPK 覆盖另见[构建与测试](build.md#固定视角画面对照)。两者均不能证明常规插件扫描和 Workshop 订阅可用。
