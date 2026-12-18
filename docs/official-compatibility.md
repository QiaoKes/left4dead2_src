# 原版兼容

## 导演与游戏行为对照

1. **正常游玩。** 在同补丁 Steam 原版和项目隔离副本选同一官方路线，保持导演及机器人正常运行。固定模式、难度、队伍、地图、Mod 顺序和输入。记录初始状态与可取得的随机种子，按 Tick 对齐移动、开火、弹药、命中、伤害、击退、尸潮、特感生成、物资与脚本事件。
2. **引擎改造前后。** 用相同初态、种子和输入复放，核对命令号、服务端消费、预测修正、随机数调用顺序及导演决策，定位首个差异。原版不可观测的内部状态单列为未验证。无法控制随机性的实玩需重复采集可见事件，不能据单局结果宣称完全一致。
3. **固定负载。** 另跑[训练图压力测试](performance.md#原版与项目三组对照)。停用导演、固定生成或冻结机器人时，结果仅用于指定负载的性能对照。移动、射击、Tick 或敌人负载异常即剔除样本，保留失败日志。

可复现的行为偏移阻断改造合入。原版基线、项目串行基线和候选版分别存证，保留构建、配置、输入、事件时间线和差异说明。

## 独立目录双地图复测

先[构建 game_runtime](build.md)。`$Install` 是含原版 EXE 的只读安装根目录。启动测试前关闭运行中的游戏，确认隔离副本没有个人配置或正在使用的测试文件。

```powershell
./scripts/prepare-runtime.ps1 -Install $Install
$mod = "build/windows/x64/release/game/left4dead2"
New-Item -ItemType Directory -Force "$mod/testscripts","$mod/scripts/vscripts" | Out-Null
Copy-Item tests/runtime/compatibility.txt "$mod/testscripts/"
Copy-Item tests/runtime/compatibility.nut "$mod/scripts/vscripts/"
./scripts/check-dx11-map.ps1
```

检查菜单、旅馆、移动、街道、正常退出、三张截图和绘制错误。`-Trace` 记录首次绘制组合，`-Dx9` 手动对照。脚本执行成功只覆盖这些路径。

## 原版 Workshop 与自建社区服

- 本地挂载只读源包，按有效顺序验证同名覆盖、禁用恢复、脚本与存档。网络同步沿用 Steamworks，保留认证与安全检查。
- 离线样例、真实订阅、真实联机分别存证。订阅需测更新、退订、断网、中断恢复、旧包可用性及菜单响应。
- 联机仅连接指定自建非 VAC 服，隔离客户端不添加 `-insecure`，保留认证和安全检查。核对握手、地图、脚本、玩家输入与换图，记录超时和控制台。不得向公共服试验。
- 网络类表变动先跑 `Runtime.RetailNetworkClassesAndFields`。对照相同补丁原版，用 `ServerGameDLL005::GetAllServerClasses` 返回顺序核对类名、表名和属性，再检查嵌套表、排除项、数组长度、位数、范围及标志。比较 CRC 时先处理向量元素和数组元素标志。校验值由引擎从实际表生成，离线对照和本机回环不能替代跨版本联机。
- 菜单差异用 `audit-gameui.cjs` 和 `compare-resource-opens.cjs` 核对真实来源；资源打开一致仍需实看 UI、视频、字幕与声音。
