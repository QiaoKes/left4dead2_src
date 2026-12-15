# Source 1 x64 基础版文档

先读[当前状态](progress.md#当前状态)、[下一步](progress.md#下一步)、[架构](architecture.md)与[路线](roadmap.md#开发顺序)。[原生 DX11 重构与可选 PBR](dx11-rebuild.md)定义新后端与后续增强的实施方案。[旧底座迁移清单](foundation.md)记录回退边界和可参考的修复。只使用隔离开发目录。

- [DX9 接口与绘制链](dx11-interfaces.md) · [Shader 清单](dx11-shaders.md) · [资源扫描与组合分析](shader-scan.md) · [组合审计与离线迁移](shader-migration.md) · [DX11 依赖与替代覆盖](dx11-dependencies.md)
- [构建与测试](build.md) · [Render Lab](render-lab.md) · [输入级回放与校验](render-lab.md#输入级回放与校验) · [双端采集与重放](render-lab.md#双端采集) · [街道双端对照](build.md#固定视角画面对照)
- [运行路径和 ZIP 升级](runtime-paths.md) · [原版兼容](official-compatibility.md) · [Mod 稳定性](mod-stability.md) · [性能工具](performance.md)
- [协作指南](../AGENTS.md) · [历史开发记录](progress.md#开发记录)

## 增强版历史资料

下列专题保留原研究与证据，旧命令和资产依赖只适用于对应历史提交。完整工具可在 `dd02170` 查阅。

- [DX11 画质功能验收记录](dx11-acceptance.md)
- [DX11 2.4～2.8 并行开发计划归档](dx11-parallel.md)
- [DX11 模型材质绑定](dx11-material-binding.md)
- [全战役画质计划](visual-upgrade.md)
- [PBR 材质规范 v1 与独立增强包](pbr-materials.md)
- [庭院完整材质样板](courtyard-surface.md)
- [RTX Base Mod 离线对齐](remix-alignment.md)
- [DX11 SMAA 1x 接入方案](smaa.md)
