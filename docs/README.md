# Source 1 现代化开发文档

目标是在保留现有玩法、Mod 和 Steam 联机体验的前提下，以可运行的 Windows x64 DX9 客户端为对照，逐步接入原生 DX11。默认启动进入 [DX11 主菜单](build.md#dx11-主菜单)。酒店和街道已完成双地图试跑，沼泽已做水面专项。PBR、IBL 和屏幕空间光照已接入，正在做四档画面、性能和稳定性验收。稳定游玩请显式选择 DX9。

## 主线与里程碑

日常开发使用 `main`。查看历史版本可用 `git fetch origin --tags` 获取标签，再用 `git show <标签名>` 核对提交。在当前版本对照 DX9 时，启动游戏加 `-shaderapi shaderapidx9.dll` 即可。

| 标签 | 保存的版本 |
| --- | --- |
| [upstream-original](https://github.com/QiaoKes/left4dead2_src/tree/upstream-original) | 移植前的原始源码 `c6e36f8` |
| [v0.1.0-dx9-baseline](https://github.com/QiaoKes/left4dead2_src/tree/v0.1.0-dx9-baseline) | Xmake、C++23、Windows x64 的 DX9 双地图基线 `0a1f91f` |
| [v0.2.0-dx11-preview](https://github.com/QiaoKes/left4dead2_src/tree/v0.2.0-dx11-preview) | DX11 菜单与双地图预览 `e5c6ab6`，2.4 和 2.5 仍在开发 |

## 文档索引

| 要了解的内容 | 文档 |
| --- | --- |
| 当前进展、阻塞、下一项工作、验证记录 | [开发进度](progress.md) |
| 技术选型、实施顺序、验收标准 | [技术路线](roadmap.md) |
| 五阶段安排、进入 PBR 的条件和发布验收 | [开发顺序](roadmap.md#开发顺序) · [DX11 里程碑](roadmap.md#实施顺序) |
| 四档截图、功能证据与性能差距 | [第二阶段验收记录](dx11-acceptance.md) |
| 2.4～2.8 六轮分工、文件归属、依赖和交付条件 | [并行开发计划](dx11-parallel.md) |
| 1440p 四档光照目标、尸潮 1% Low 和帧时间口径 | [性能采样方案](performance.md) |
| PresentMon、VProf、WPR/WPA、GPU 计时与抓帧 | [测量工具](performance.md#测量工具) · [2.5 交付顺序](roadmap.md#性能测量与预算) |
| 固定视角、分层回归与执行时机 | [实机对照](build.md#固定视角画面对照) · [测试策略](roadmap.md#测试框架与执行时机) |
| PBR 材质字段、贴图通道、兼容行为和离线工具职责 | [PBR 材质规范 v1](pbr-materials.md) |
| DX11 模型纹理槽位、色彩空间和材质重载 | [模型材质绑定设计](dx11-material-binding.md) |
| 官方版本、参考分支差异及双地图复测步骤 | [官方版本兼容性专项](official-compatibility.md) |
| Windows x64 构建、GoogleTest 命令和模块差异 | [构建与测试](build.md) |
| 后续任务的工作和记录方式 | [仓库协作指南](../agent.md) |

后续将模块设计、兼容性清单、性能对比等专题文档放在本目录。新增文档时更新本索引，并在开发进度中链接相关结果。
