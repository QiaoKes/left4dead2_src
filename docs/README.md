# 新会话入口

目标是在原生 L4D2 Source 1 上改进 Windows x64 性能和重 Mod 稳定性，默认 DX11。只在隔离目录构建和测试。

1. 读 [协作规则](../AGENTS.md) 和 [当前状态、下一步](progress.md)。用户只说“继续”时接第一项未完成工作。
2. 读 [架构与源码入口](architecture.md) 和 [本阶段验收](roadmap.md)。按下表选择专题，无需通读历史。
3. 在仓库根目录核对工作区。上次测试只证明当时的构建。

```powershell
git status --short --branch
git log -3 --oneline
git diff --stat
git diff --cached --stat
```

许可范围与署名要求见 [NOTICE](../NOTICE)，GPLv3 正文见 [LICENSE](../LICENSE)。

## 按任务找工具

| 要做什么 | 先看哪里 | 常用入口 |
|---|---|---|
| 配环境、编译、选测试 | [构建与测试](build.md) | `build.ps1`、`check-analysis.ps1` |
| 决定引擎重构范围 | [跨分支架构审查](engine-review.md) | 查源码证据、关键路径、工时和停止条件 |
| 武器检视与 Mod 机瞄 ADS | [客户端武器姿态分析](weapon-presentation.md) | 键位、动画识别、样本与验收 |
| 查卡顿、资源、故障 | [性能工具](performance.md) | [自由实玩](performance.md#自由实玩)用 `play_capture.py`，固定基准用 `measure-perf.ps1` |
| 查画面差异 | [Render Lab](render-lab.md) | `check-renderlab.ps1`，必要时双端采集 |
| 修复材质和 Shader | [渲染调用链与组合](dx11-shaders.md) | `shader_scan.py`、`shader_audit.py` |
| 游戏逻辑、脚本、联机 | [原版行为对照](official-compatibility.md) | `behavior_audit.py`、双地图检查 |
| 击杀反馈、武器检视、机瞄、准星 | [战斗表现可行性报告](combat-presentation.md) | 事件传输、模型校准、分阶段验收 |
| 缺贴图、Mod 覆盖、容量 | [Mod 稳定性](mod-stability.md) | `inspect-vpk.cjs`、`audit-mod-materials.cjs` |
| 路径、升级与发布 | [共存 ZIP](runtime-paths.md) | `build.ps1 release -Package`、`check-installed-runtime.ps1` |
| 查询全部脚本 | [工具速查](tools.md) | 按目录和用途查调用条件 |

当前任务只维护在[进度页](progress.md#下一步)。
