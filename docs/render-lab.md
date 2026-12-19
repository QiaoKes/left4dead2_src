# Render Lab 基础版

完整离线验证运行 `./build.ps1 tests`。以下单项命令先按[回归选择](build.md#回归选择)设置测试配置。`./scripts/check-renderlab.ps1` 使用 WARP 离屏运行 [warp.cpp](../tests/renderlab/warp.cpp)。独立探针创建 64×64 的 `BC5_UNORM` 纹理，每个 4×4 压缩块指定两个通道的端点。[lab.hlsl](../tests/renderlab/lab.hlsl) 读取纹理，按冻结 DX9 `common_ps_fxc.h` 的 ATI2N 分支重建法线。CPU 逐像素核对通道顺序、Z 和 Alpha。仅给定单位圆内输入，圆外行为需另行对照。默认写入 `build/test-results/<Run>/frames.bin` 与 `manifest.json`，后者标明 `standalone_bc5`。

```powershell
./scripts/check-renderlab.ps1 -WithTests
```

`-Hardware` 改用实际硬件。离屏通过只覆盖指定输入，需要定位实机差异时再选[一个固定视角](build.md#固定视角画面对照)。

## 输入级回放与校验

```powershell
python -B scripts/parity_validator.py --out build/test-results/unlit-check --replay tests/renderlab/fixtures/unlit.json tests/renderlab/fixtures/unlit_quad.json tests/renderlab/fixtures/state.json --program vertexlit_and_unlit_generic
python -B scripts/infected_replay.py --out build/test-results/infected-check
```

先检查输入是否完整、程序键和纹理是否匹配，再看输出像素。独立探针、输入回放和完整游戏画面分别记录。

## 双端采集

旧双端采集脚本仍依赖关闭认证的启动参数，暂停运行。已有采集文件可继续离线回放，采集专用 ShaderAPI 不进入任何发布包。

```powershell
./scripts/build-render-replay.ps1
./scripts/replay-render-frames.ps1 build/test-results/pair-menu01/dx11 build/menu01-replay
```

首次缺少头文件时用 `build-render-replay.ps1 -FetchHeaders`。

## 动态对照

用 `-Scene dynamic_fx -Shot dynamic_fx -Frames 8 -Gpu` 检查特效。`-Sweep` 仅支持水岸或室内地面指定镜头，3～8 帧。用 `replay_material.py` 定位材质事件，`material_temporal.py` 比较连续帧。相机、运动和输入不一致时剔除样本。
