# 共存安装与升级

[装配定义](../scripts/runtime.lua)与[运行布局检查](../scripts/check-runtime-layout.cjs)应同步修改。开发副本的 bin 路径不能代替安装验收。

## 脚本与 Mod 写入兼容

| 内容 | 安装约束 |
|---|---|
| 启动与模块 | 根目录新增 `left4dead2_x64.exe`，引擎和游戏自带模块分别来自 `bin64/`、`left4dead2/bin64/`。不删除或回退到残留 x86 DLL |
| 视频 | 内容目录下 `cfg/video_x64.txt`、`cfg/videodefaults_x64.txt`、`cfg/video_x64.bak` 独立 |
| 用户文件 | 其他 cfg、EMS、存档、addonlist 和插件选择沿用原路径。安装升级保留已有文件 |
| 内容 | 复用原版地图、VPK、DLC 和 Workshop。只读挂载，不写入源包，不自动生成增强资源 |

击杀反馈的GVHBOX 原声共 10 条，按事件命名为 12 个 WAV，随 name.txt 和 GVHBOX-MIT.txt 装入 left4dead2/sound/reborn/loud/gvhbox/。游戏标签构建通过[固定版本的资源包](build.md#版本化音效包)直接向 ZIP 写入 HKS_ 扩展目录，逐项核对文件名、大小和摘要，不扫描本机音效。隔离副本不从其他配置硬链接此目录。详见[自定义音效](combat-presentation.md#自定义音效)。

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
