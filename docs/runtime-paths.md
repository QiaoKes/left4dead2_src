# 共存安装与升级

[装配定义](../scripts/runtime.lua)与[运行布局检查](../scripts/check-runtime-layout.cjs)应同步修改。开发副本的 bin 路径不能代替安装验收。

## 脚本与 Mod 写入兼容

| 内容 | 安装约束 |
|---|---|
| 启动与模块 | 根目录新增 `left4dead2_x64.exe`，引擎和游戏自带模块分别来自 `bin64/`、`left4dead2/bin64/`。不删除或回退到残留 x86 DLL |
| 本地设置 | `cfg/config_x64.cfg` 保存键位和游戏设置。本地与云端都没有配置时加载 `config_default.cfg`，不迁移原版配置。原版 valve.rc 的 autoexec 入口执行 `cfg/autoexec_x64.cfg`。早期读取、分屏保存和默认写入都使用增强版路径 |
| Steam | 仅通过 RemoteStorage 同步 `cfg/config_x64.cfg`，沿用 Steam 账号和游戏的云开关。原版配置、喷漆和自定义导出文件不参与。保留创意工坊、认证和成就 |
| 视频 | 内容目录下 `cfg/video_x64.txt`、`cfg/videodefaults_x64.txt`、`cfg/video_x64.bak` 独立 |
| 用户文件 | 其他 cfg、EMS、存档、addonlist 和插件选择沿用原路径。安装升级保留已有文件 |
| 内容 | 复用原版地图、VPK、DLC 和 Workshop。只读挂载，不写入源包，不自动生成增强资源 |

击杀反馈的GVHBOX 原声共 10 条，按事件命名为 12 个 WAV，随 name.txt 和 GVHBOX-MIT.txt 装入 left4dead2/sound/reborn/loud/gvhbox/。游戏标签构建通过[固定版本的资源包](build.md#版本化音效包)直接向 ZIP 写入 HKS_ 扩展目录，逐项核对文件名、大小和摘要，不扫描本机音效。隔离副本不从其他配置硬链接此目录。详见[自定义音效](combat-presentation.md#自定义音效)。

## 增强版云配置

[同步实现](../src/engine/config_sync.cpp)在早期读取配置前检查 Steam 账号、AppID 550、在线状态和两级云开关。首次启动没有本地文件时可从云端恢复。正常退出等待本地写入结束，重新确认账号及云文件未变化，只提交有变化的配置。云端不包含 password、rcon_password 和 sv_password 三个变量。绑定命令仍会同步，请勿在按键命令中保存密码。

本机 `cfg/config_x64.sync.bak` 记录上次同步的账号与内容。只有云端修改时，先写临时文件再替换本地配置。只有本地修改时保留本地，正常退出上传。离线、Steam 云不可用、账号变化或读取失败时保留本地，启动参数 `-noconfigcloud` 可单次禁用。自动化启动 `-testscript`、`-localbaseline`、`-testworkshop` 不同步。仅使用 `-readonlyaddons` 的交互启动正常同步。

双方均有变化或首次同步时两份配置不一致会暂停提交。退出游戏后先备份本地 `config_x64.cfg` 和云端副本 `config_x64.cloud.bak`。要用云端版本，可将本地配置移出 cfg 后重启。要保留本地或合并，先按上述方法恢复云端版本并正常退出，再将选定的配置放回 `config_x64.cfg`，下次正常启动和退出会提交修改。请勿把另一个账号的同步记录复制过来。

## ZIP 装配与验收

本地和 CI 都用 `./build.ps1 release -Package` 生成 `dist/`。以下为额外的隔离安装验证，需先用 `-PrepareGame` 准备 Release 内容，或传 `-Install $Install` 从原版复制。`-Run` 每次换新名称，以下命令共用同一批。准备实机副本需要本地游戏数据。

```powershell
./build.ps1 tests
./build.ps1 release -Package -PrepareGame
node scripts/check-runtime-layout.cjs release
./scripts/package-runtime.ps1 -Run sample01 -PrepareGame
./scripts/check-install-entry.ps1 -Run sample01
./scripts/check-installed-runtime.ps1 -Run sample01 -Persistence
```

输出到 `build/perf/install-sample01`。入口检查缺引擎、缺客户端和完整安装的预期退出码依次为 126、126、0。实机核对模块来源、画面、结束标记、配置和升级前后摘要。另用 `-ChineseRoot` 或 `-LegacyRoot` 验证中文路径和遗留模块。发布核对 ZIP 摘要、依赖和 FFmpeg 许可及对应源码提供方式。
