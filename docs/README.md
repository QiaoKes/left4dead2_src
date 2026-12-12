# Source 1 现代化开发文档

目标是在保留现有玩法、Mod 和 Steam 联机体验的前提下，以可运行的 Windows x64 DX9 客户端为对照，逐步接入原生 DX11。默认启动进入 [DX11 主菜单](build.md#dx11-主菜单)。地图渲染尚在开发，稳定游玩请显式选择 DX9。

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
| DX11 移植顺序、首帧和材质验收 | [第二阶段](roadmap.md#实施顺序) |
| PBR 材质字段、贴图通道、兼容行为和离线工具职责 | [PBR 材质规范 v1](pbr-materials.md) |
| 官方版本、参考分支差异及双地图复测步骤 | [官方版本兼容性专项](official-compatibility.md) |
| Windows x64 构建、GoogleTest 命令和模块差异 | [构建与测试](build.md) |
| 后续任务的工作和记录方式 | [仓库协作指南](../agent.md) |

后续将模块设计、兼容性清单、性能对比等专题文档放在本目录。新增文档时更新本索引，并在开发进度中链接相关结果。
