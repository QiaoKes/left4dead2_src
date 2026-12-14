# Render Lab 离屏渲染测试

日常从仓库根目录运行，隔离目录下无需启动游戏、连接 Steam 或加载地图。编译环境按[构建与测试](build.md#googletest)启用 Release x64、`--game=y --tests=y`。Python 3.10+ 需要 NumPy 和 Pillow。可选 HDR-FLIP 只在明确请求时使用。

## 快速入口

```powershell
python -m pip install numpy pillow
./scripts/check-renderlab.ps1
./scripts/check-renderlab.ps1 -WithTests
```

[入口](../scripts/check-renderlab.ps1)先增量构建 `renderlab_warp`。可用 `-Python` 指向独立解释器，`-Run` 指定全新目录名。默认仅 WARP。加 `-WithTests` 运行现有 render_tests 和两组 Python 测试。可选 FLIP 依赖缺失时其专项单测跳过，显式传 `-Flip` 缺库时整轮报错。

```powershell
python -m pip install --no-deps --target build/tools/renderlab flip-evaluator==1.7
./scripts/check-renderlab.ps1 -Run gpu01 -Hardware -Flip
```

输出位于 `build/test-results/<Run>/`。打开 `report.html` 看失败项、输入对照和中间图，`results.json` 保存数值、源码与二进制摘要、产物 SHA-256 和可选硬件数据。输入或运行失败查看 `error.json` 和终端。原始文件为小端 RGBA32F，六组计算着色器共用 `frames.bin`，各离屏目标单独写 `.rgba`。PNG 仅做预览。模型探针预览放大 25 倍，红色图按容差归一化，RGB 差异图放大 10 倍。

新增的 `world_transition` 左半区使用位移顶点 Alpha，右半区使用固定中点遮罩。逐像素核对混合权重、第二层禁用反射、首层裁剪和反射遮罩。旧版五帧黄金图不兼容，需重新审核六帧结果。

## 测试对象和预期

| 入口 | 实际执行 | 判定依据 |
| --- | --- | --- |
| [函数检查](../tests/renderlab/lab.hlsl) | 生产 HLSL 的世界探针、Phong、GTAO 弧积分、SSGI、SSR 和世界过渡函数 | [六组固定区域](../tests/renderlab/cases.json)逐像素比较独立公式，包含 alpha |
| [屏幕空间](../tests/renderlab/passes.cpp) | 64² 场景，32² GTAO、SSGI，生产 SSR 和 SceneCompositePS | 开放面、接触边、遮挡、撤灯、切镜、深度失配、反射平面交点、脱屏与粗糙面回退、合成能量和 alpha |
| [时域](../scripts/lab_passes.py) | 八个采样相位分别运行无历史与实际半分辨率历史反馈 | 接收面第 22～31 列，共 4480 对像素。闪烁 MAE 比值须在 0.05～0.90，P95 降低，亮度漂移低于 8%。相位均值只用于稳定性评估 |
| [材质和特效](../tests/renderlab/effects.hlsl) | 合成像素调用生产 GGX、动态点光、阴影、折射权重、粒子相交函数 | 独立双精度公式、半平面精确面积、移动两像素及撤灯、前景零泄漏。未执行整套模型、世界、水体和粒子绘制 |
| [后处理](../tests/renderlab/effects.cpp) | 生产 Bloom 提取与横纵模糊，SMAA High 三步及原始查找表 | 独立九点核、稀疏高亮、每行 256 次纵向采样且横向积分的斜边覆盖率。SMAA 的 MAE 至少降低 20%，另查边缘、平坦区及 SSIM |

[图像指标](../scripts/lab_quality.py)保留线性 HDR 数值，另在压缩后的亮度上算局部 SSIM。阴影、Bloom 和 SMAA 同时保留关闭增强的对照，`-Flip` 额外要求平均 HDR-FLIP 误差下降。使用 NVIDIA flip-evaluator 1.7、67 PPD、ACES、曝光 −4 至 +2 共七档。不同参考和不同场景的百分比不能合成为全游戏画质提升。这里没有通用路径追踪器。

## 黄金图与性能

基线只在显式审核后生成。下例沿用上面的 gpu01，目录只创建一次。用于流程演练的基线与发布签收分开存放。

```powershell
python scripts/lab_golden.py build/test-results/gpu01 build/test-results/golden-gpu01 --approve
./scripts/check-renderlab.ps1 -Hardware -Golden build/test-results/golden-gpu01
./scripts/check-renderlab.ps1 -Hardware -Golden build/test-results/golden-gpu01 -PerfGate
```

[快照](../scripts/lab_golden.py)保留原始缓冲、报告和摘要，拒绝失败轮次、同名覆盖、图像集合变化、非有限值及不同后端。硬件还核对适配器、设备和驱动。浮点绝对误差上限为 1e-5。WARP 也可创建快照，比较时省去 `-Hardware`。

硬件模式用 [DX11 时间戳](../tests/renderlab/warp.cpp)，每处预热 128 次，采 24 批，每批重复 32 次。排除时钟无效批次，少于 75% 有效则报错。按标签合并同类采样，CPU 仅测提交，GPU 不含着色器编译或读回。显存为查询时快照。三轮性能比较用候选 P95 中位数对单份已审核基线，CPU 和 GPU 初始增量上限分别为 5% 和 8%，绝对增量下限 0.0001 ms。结果表首轮给出原始计时，perf 项列出三轮范围。微场景受频率与调度影响，正式结论按[游戏性能采样](performance.md#快速性能回归工具)另验。

| 退出码 | 处理 |
| --- | --- |
| 0 | 请求的检查通过 |
| 1 | 输入、设备、构建或证据无效，先修复环境或数据 |
| 2 | 数值失败或持续超预算。查看分项与受影响区域 |
| 3 | 仅性能存在波动，候选中位数超限但部分轮次未超限，保留样本复核 |

可选 RenderDoc 1.47 x64 官方头与 DLL 放在 `build/tools/renderdoc/RenderDoc_1.47_64/` 后重新构建。加 `-CaptureOnFailure` 会在退出码 2 时单独以硬件重绘并保存 `diagnostic/*.rdc`，不改原判定。WARP 特有问题可能无法在硬件复现。游戏客户端不加载此工具。

## 接入新效果

新增固定输入和独立期望，保留有效样本与关闭、遮挡或回退对照。先写能触发失败的反例，再把执行和区域指标接到[统一入口](../scripts/renderlab.py)。新增计时标签需同步硬件工作量清单。未经审核不得用候选图自动更新期望。真实材质选择、动态资源释放、硬件驱动与玩法仍按[分层策略](roadmap.md#测试框架与执行时机)验证，端到端只保留启动、换图与退出冒烟。
