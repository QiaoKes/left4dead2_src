# 渲染底座迁移清单

本文记录旧底座的回退范围。迁移起点 `e4696f1`，增强快照 `a2468fb`，预览后端 `9aeca48`。后续按[原生 DX11 重构方案](dx11-rebuild.md)以 DX9 为参照，以下修复只作风险提示，禁止整批合并冻结分支。

| 优先级 | 对照提交 | 审查内容与通过条件 |
| --- | --- | --- |
| P0 | `4af090c`、`a2468fb` | `ui_mesh.inl` 动态顶点和索引预算、关图与重建、静态网格步长。先核对锁定容量再恢复边界测试，避免在旧容量下执行超限写入 |
| P0 | `0fabae4`、`d52fad6` | 已保留 StudioRender 贴花投影边界与回收。核对后端顶点声明、投影和换图，检查贴花丢失与越界 |
| P1 | `eb9dbf3`、`4af090c` | 对照 DX9 的世界 UV、方向光页、SSBump、遮罩、植被深度和模型高光。分离其中的 PBR 改动 |
| P1 | `0169fa1`、`b811d5c` | 保留 x64 粒子历史偏移修复。基础版回到 CPU 展开，恢复原版粒子动画时同步审查 `CMaterial::IsSpriteCard` 与输入布局 |
| P1 | `d87782d`、`a8a7eb5` | 同机位核对投射光、雾、透明混合与叠加精灵，分离增强过滤 |
| P2 | `a2468fb` | 按模型、眼睛、折射、曝光、Bloom 和运动模糊逐项比对。普通光照与增强算法分别归因 |

### 网格容量风险

`9aeca48` 的 `CShaderAPIDX11` 继承 `CShaderAPIEmpty` 的固定上限，直接绘制报告 32,768 个顶点和 32,768 个索引。超大模型可能触发 `r_studiodraw.cpp` 的容量错误。排队路径读取的 `GetCurrentDynamicVBSize()` 默认为零，但 `cmaterialsystem.cpp` 对报告预览接口的 DX11 禁用线程模式。先检查直接路径，不能把排队路径推断成已复现的启动故障。

## 工程边界

保留 `scripts/runtime.lua`、`runtime_paths*`、`runtime_host.h`、启动器与 Tier1 的加载隔离、原版写入根、只读挂载和 Workshop。保留动态光槽位修正、零样本地图 cubemap 释放及贴花声明。保留 `c_env_projectedtexture.cpp` 对远端衰减的初始化，后续核对两后端共用路径。安装脚本改用 `installed_world.txt`。Mod 样例自行生成普通 VTF 和 VMT，核对加载顺序、VPK 来源与源包哈希，不再验证 PBR 摘要。

## 审查命令

`git diff --exit-code 9aeca48 e36f5ed -- src/materialsystem/shaderapidx11` 核对回退树。`git diff e4696f1 HEAD -- src` 检查工程边界。`git show a2468fb:tests/render/render_tests.cpp` 可查原网格预算用例。基础版验证通过后再处理新功能。
