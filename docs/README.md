# L4D2 专用 Source 1 引擎现代化

[路线与验收条件](roadmap.md#开发顺序) · [架构与改造边界](architecture.md) · [原版行为对照](official-compatibility.md#导演与游戏行为对照) · [原生 DX11 设计](dx11-rebuild.md)

新会话先读[当前状态](progress.md#当前状态)和[下一步](progress.md#下一步)。待办只维护在进度页。

- [引擎路线评估](engine-options.md) · [WOA 与 Mac-Port 移植审查](port-audit.md) · [逐提交文件清单](port-audit.csv)
- [DX9 接口与绘制链](dx11-interfaces.md) · [Shader 清单](dx11-shaders.md) · [资源扫描与组合分析](shader-scan.md) · [组合审计与离线迁移](shader-migration.md) · [DX11 依赖与替代覆盖](dx11-dependencies.md)
- [构建与测试](build.md) · [Render Lab](render-lab.md) · [输入级回放与校验](render-lab.md#输入级回放与校验) · [双端采集与重放](render-lab.md#双端采集) · [街道双端对照](build.md#固定视角画面对照)
- [运行路径和 ZIP 升级](runtime-paths.md) · [原版兼容](official-compatibility.md) · [Mod 稳定性](mod-stability.md) · [性能工具](performance.md)
- [协作指南](../AGENTS.md) · [历史开发记录](progress.md#开发记录)

## 历史参考

[旧底座迁移清单](foundation.md)及下列资料仅供追溯。旧命令、分工和验收结果只适用于对应历史版本。增强实验工具见 `a2468fb`。

- [DX11 画质功能验收记录](dx11-acceptance.md)
- [DX11 模型材质绑定](dx11-material-binding.md)
- [全战役画质计划](visual-upgrade.md)
- [PBR 材质规范 v1 与独立增强包](pbr-materials.md)
- [庭院完整材质样板](courtyard-surface.md)
- [RTX Base Mod 离线对齐](remix-alignment.md)
- [DX11 SMAA 1x 接入方案](smaa.md)
