# Render Lab 基础版

`./scripts/check-renderlab.ps1` 使用 WARP 离屏运行 `tests/renderlab/warp.cpp`，通过 `lab.hlsl` 调用当前 `world.hlsl` 的 `DecodeBump`，将 64×64 个 BC5 样本与 CPU 期望值对照。默认写入 `build/test-results/<Run>/frames.bin` 与 `manifest.json`。`-Hardware` 选择硬件，`-WithTests` 附加渲染 GTest 和 Python 用例。需要启用 `game` 与 `tests`。

保留设备、计时、读回和可选捕获代码。原增强专用 32 项、黄金图、HTML 报告和性能门槛只适用于冻结版本 `dd02170`。基础版离屏用例尚未运行。
