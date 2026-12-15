# Render Lab 基础版

`./scripts/check-renderlab.ps1` 使用 WARP 离屏运行 [warp.cpp](../tests/renderlab/warp.cpp)。独立探针创建 64×64 的 `BC5_UNORM` 纹理，每个 4×4 压缩块指定两个通道的端点。[lab.hlsl](../tests/renderlab/lab.hlsl) 读取纹理，按冻结 DX9 `common_ps_fxc.h` 的 ATI2N 分支重建法线。CPU 逐像素核对通道顺序、Z 和 Alpha。仅给定单位圆内输入，圆外行为需另行对照。默认写入 `build/test-results/<Run>/frames.bin` 与 `manifest.json`，后者标明 `standalone_bc5`。

`-Hardware` 选择硬件，`-WithTests` 附加渲染 GTest 和 Python 用例。需要启用 `game` 与 `tests`。双端工厂检查要求 `CMaterialSystem::Connect` 使用的五个正式接口和引擎另查的 `DebugTextureInfo001` 全部可用并拒绝旧预览版本。缺少任一正式接口时检查失败。

[Unlit 离屏用例](../tests/render/native_unlit_tests.cpp)在 WARP 设备上读取生产 SM5 表，使用与正式 DLL 相同的输入布局、纹理存储、常量与网格提交。两张纹理按 A、被 Alpha 丢弃的 B、B、A 的顺序绑定，比较内部采样点的 UV、BGRA、Alpha 和恢复后的像素。该用例未调用材质系统和 Present。

独立探针只覆盖离屏设备、BC5 读取和计算结果，无法证明游戏材质等价。2.2 需在设备初始化后按 `DecalModulate_dx9` 的顶点 Alpha、压缩与快速顶点纹理组合对照快照和动态网格。2.4 需把生产法线解码加入离屏对照，另验资源上传和采样。

保留设备、计时、读回和可选捕获代码。原增强专用 32 项、黄金图、HTML 报告和性能门槛只适用于冻结版本 `dd02170`。基础版离屏验证结果见[进度页](progress.md#当前状态)。
