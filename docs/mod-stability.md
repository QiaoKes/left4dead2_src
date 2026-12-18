# Mod 稳定性与资源诊断

## 先确认来源

- 固定挂载清单、启用状态与顺序。对照原版、单包、实际组合，检查覆盖顺序和禁用恢复。不能自动重排、转换或改写用户包。
- 解析模型时连同 MDL、VVD、VTX 和校验值一起检查。对 VMT 逐层展开 Patch、代理和贴图依赖。仅替换一张贴图也可能是合法覆盖。
- `inspect-vpk.cjs` 的参数按实际优先级从高到低排列。`audit-mod-materials.cjs` 输入为原版与客户端控制台日志、资源打开记录和 addons 目录。

```powershell
node scripts/inspect-vpk.cjs models/props_c17/chair_office01a.mdl $HighVpk $LowVpk
node scripts/audit-mod-materials.cjs $StockLog $ClientLog $Opens $Addons
node --test tests/runtime/inspect-vpk.test.cjs
```

## 最小验证矩阵

| 问题 | 首选证据 |
|---|---|
| 缺图、色差 | 固定光照、反射和相机，逐项替换法线、高光、自发光遮罩。检查基础纹理保留与完整重载 |
| 高模、贴花 | 顶点和索引范围、单批容量、连续投影、跨 LOD 回收、拒绝计数。不能只看退出码 |
| 重复加载与显存 | [资源 ID 与时间线](performance.md#事件流与快速回归)，对照首次加载、同图重载、换图和退出。区分缓存驻留与持续增长 |
| 旧包兼容 | 资源打开来源、配置摘要、禁用恢复和原版对照。记录异常包及首个失败事件 |

安装版专项使用 [ZIP 样本](runtime-paths.md#zip-装配与验收)。先核对 `check-mod-stability.ps1 -Root $ModRoot`。跨运行用 `check-mod-cycle.ps1 -RunDirectory $First,$Second` 读取已归档结果。实机高模或密集场景单独选用[对应检查](tools.md)。
