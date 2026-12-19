# 构建与测试

仓库根目录使用 x64 PowerShell 7。准备 Git、Xmake 3.1.3、MSVC x64（支持 `/std:c++23`）、Windows 11 SDK 10.0.26100.0、Python 3.10+（含 bz2）和 Node.js。首次获取依赖和 GoogleTest 需要网络。编译与离屏测试无需登录 Steam。

## 首次构建

MSVC Release 默认在原有 `/O2` 上启用 `/Ob3 /GL /Gw /fp:precise`，链接使用 `/LTCG /INCREMENTAL:NO /OPT:REF /OPT:ICF`。在 `xmake f` 命令中加 `--release_ltcg=n` 可切回原配置，`--release_ltcg=y` 恢复优化。Debug 不受影响。

```powershell
# 仅在本机已解压 Xmake 且 PATH 找不到它时使用
$env:Path = "$env:LOCALAPPDATA\l4d2-build\xmake\xmake;$env:Path"
./scripts/build-win64.ps1 -Mode release -Jobs 6 -Tests
```

[构建脚本](../scripts/build-win64.ps1) 准备子模块、Win64 库、视频和物理依赖。`-Tests` 打开测试及 SDK 检查并运行全套，省略会关闭两者并构建 `game_runtime`。使用 `-Content` 时传入含 `pak01_dir.vpk` 的游戏内容子目录。勿把原版 x86 导入库加入 x64 全局搜索路径。

## 日常增量

依赖已就绪时，按需恢复测试配置。不要在日常循环中清缓存。

```powershell
xmake f -y -p windows -a x64 -m release -o build --game=y --tests=y --sdk_checks=y
xmake build -j 6 game_runtime
xmake build -j 6 render_tests
xmake run render_tests
```

| 改动 | 最小验证 |
|---|---|
| 引擎、游戏、诊断 | `./scripts/check-analysis.ps1`，覆盖 tier0、foundation、render、vscript、vphysics、Python 与 Node |
| 渲染与画面 | [Render Lab](render-lab.md) 与受影响的渲染测试，可合用 `./scripts/check-analysis.ps1 -RenderLab` |
| 资源、布局或视频 | 分别构建并运行 `resource_tests`、`runtime_tests`、`video_tests`。视频样本用 `L4D2_TEST_MEDIA` 指向隔离 media |
| 性能报告 | [离线复验](performance.md#事件流与快速回归)，需要实测时单选对应场景 |
| 全量验收 | `xmake build -j 6` 后 `xmake test -v`，另核对跳过和禁用项 |
| 纯文档 | 检查本地链接、锚点及 `git diff --check` |

## 固定视角画面对照

先按[双地图准备](official-compatibility.md#独立目录双地图复测)生成隔离 game。运行前核对实际加载的 DLL、Shader 包与本次构建一致。

```powershell
./scripts/check-visual.ps1 -Scene street_lighting
./scripts/check-visual.ps1 -Scene street_lighting -Dx9
```

只在需要对比时运行第二条。固定同一构建、分辨率、MSAA、Mod、位置和视角。检查色差、法线、遮罩、透明和控制台错误。MSAA 改动另跑 `./scripts/check-msaa.ps1`。发布前按[共存安装](runtime-paths.md)复验。
