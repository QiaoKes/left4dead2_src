# Source 1 现代化开发文档

## 新会话接手

1. [当前状态](progress.md#当前状态)和[下一步](progress.md#下一步)是唯一的工作交接入口。先看顶部，历史记录只在追溯证据时查阅。
2. [架构总览](architecture.md)说明引擎、三类材质、资源目录和联机边界。[技术路线](roadmap.md#开发顺序)定义阶段顺序与通过条件。
3. 按任务选择下表专题，按[仓库协作指南](../AGENTS.md)核对工作区并更新进度。构建和测试从[一键构建](build.md#一键构建)进入。

## 安装与开发

**当前只能使用[隔离开发构建](build.md#一键构建)。不要把 build 下的 game 目录覆盖到 Steam 安装。** [单入口 ZIP](runtime-paths.md#zip-装配与验收)已有隔离验证样板，尚未发布。

## 方案速查

- [第三阶段](roadmap.md#第三阶段--全游戏画质升级)优先完善[通用材质与光照](architecture.md#通用材质与光照)。用原版资源验证跨地图、正常运动中的画质改善，见[无包对照](visual-upgrade.md#无包画质对照)和[实机命令](build.md#固定视角画面对照)。
- [C1 预览签收](visual-upgrade.md#c1-预览版并行计划)冻结候选范围，保留正常合作通关和旧 Mod 回归。[SMAA 1x](smaa.md)已接入，抗锯齿与光照分开对照。
- [引擎、工具与本地资源](architecture.md#引擎工具与本地资源)独立维护。原版和旧 Mod 保留实际生效的材质。可选成品按[材质选择与回退](pbr-materials.md#选择与回退)匹配，运行时不转换。
- [运行路径](runtime-paths.md)定义最终 ZIP 的模块和写入位置。[构建与测试](build.md)记录当前隔离目录命令，历史验收结果只适用于当时的版本。

## 主线与里程碑

日常开发使用 `main`。查看历史版本可用 `git fetch origin --tags` 获取标签，再用 `git show <标签名>` 核对提交。在当前版本对照 DX9 时，启动游戏加 `-shaderapi shaderapidx9.dll` 即可。

| 标签 | 保存的版本 |
| --- | --- |
| [upstream-original](https://github.com/QiaoKes/left4dead2_src/tree/upstream-original) | 移植前的原始源码 `c6e36f8` |
| [v0.1.0-dx9-baseline](https://github.com/QiaoKes/left4dead2_src/tree/v0.1.0-dx9-baseline) | Xmake、C++23、Windows x64 的 DX9 双地图基线 `0a1f91f` |
| [v0.2.0-dx11-preview](https://github.com/QiaoKes/left4dead2_src/tree/v0.2.0-dx11-preview) | DX11 菜单与双地图预览 `e5c6ab6`，该标签创建时 2.4 和 2.5 尚在开发 |

## 文档索引

| 要了解的内容 | 文档 |
| --- | --- |
| 当前进展、阻塞、下一项工作、验证记录 | [开发进度](progress.md) |
| 最终目录与文件归属 | [架构总览](architecture.md#目录与写入边界) |
| x64 运行路径、DLL 归属、原路径读写和实现顺序 | [统一路径设计](runtime-paths.md) · [清单与缓存](runtime-paths.md#清单和缓存的边界) · [ZIP 装配与验收](runtime-paths.md#zip-装配与验收) |
| 技术选型、实施顺序、验收标准 | [技术路线](roadmap.md) |
| 无包画质、场景选择、全战役与预设 | [全战役画质计划](visual-upgrade.md) · [代表场景](visual-upgrade.md#场景与兼容性分工) · [交付与验收](visual-upgrade.md#交付与验收) · [画质设置](visual-upgrade.md#玩家画质设置) |
| 可选包与历史样例 | [离线工具](visual-upgrade.md#轻量离线工具与工作量) · [高清选材](visual-upgrade.md#高清资源选材) · [庭院样板](courtyard-surface.md) · [候选 CSV](pbr-first-pass.csv) · [RTX Remix 离线对照](remix-alignment.md) · [高清层简表](remix-materials.csv) |
| 高密度模型、贴花、动态缓冲、栈、资源缓存、预缓存与协议限制 | [旧版社区内容兼容](mod-stability.md#旧版社区内容兼容) · [Mod 容量和崩溃专项](mod-stability.md) |
| Workshop 同步与只读挂载、真实认证、自建非 VAC 服 | [本地接入与联机](official-compatibility.md#原版-workshop-与自建社区服) · [只读挂载样例](official-compatibility.md#只读挂载开发对照) · [Workshop 加载优化](official-compatibility.md#workshop-启动与重复加载) |
| 旧材质对照、增强开关和默认值切换条件 | [启动与兼容策略](roadmap.md#启动与兼容策略) |
| 第二阶段历史对照与第三阶段单场景复测 | [DX11 验收记录](dx11-acceptance.md) · [街道庭院](dx11-acceptance.md#街道庭院单层世界表面) |
| 已执行的 2.4～2.8 六轮任务与遗留项 | [并行计划归档](dx11-parallel.md) |
| 最终 1440p 目标、尸潮 1% Low 和帧时间口径 | [性能采样方案](performance.md) |
| PresentMon、VProf、WPR/WPA、GPU 计时与抓帧 | [测量工具](performance.md#测量工具) · [启用时机](roadmap.md#性能测量与预算) |
| 离线渲染、轻量冒烟与分层回归 | [Render Lab](render-lab.md) · [构建入口](build.md#render-lab) · [实机对照](build.md#固定视角画面对照) · [测试策略](roadmap.md#测试框架与执行时机) |
| PBR 材质字段、贴图通道、兼容行为和离线工具职责 | [PBR v1 与独立增强包](pbr-materials.md) · [选择与回退](pbr-materials.md#选择与回退) |
| DX11 模型纹理槽位、色彩空间和材质重载 | [模型材质绑定设计](dx11-material-binding.md) |
| 官方版本、参考分支差异及双地图复测步骤 | [官方版本兼容性专项](official-compatibility.md) |
| Windows x64 构建、GoogleTest 命令和模块差异 | [构建与测试](build.md) |
| 后续任务的工作和记录方式 | [仓库协作指南](../AGENTS.md) |

后续将模块设计、兼容性清单、性能对比等专题文档放在本目录。新增文档时更新本索引，并在开发进度中链接相关结果。
