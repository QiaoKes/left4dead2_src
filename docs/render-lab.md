# Render Lab 基础版

`./scripts/check-renderlab.ps1` 使用 WARP 离屏运行 [warp.cpp](../tests/renderlab/warp.cpp)。独立探针创建 64×64 的 `BC5_UNORM` 纹理，每个 4×4 压缩块指定两个通道的端点。[lab.hlsl](../tests/renderlab/lab.hlsl) 读取纹理，按冻结 DX9 `common_ps_fxc.h` 的 ATI2N 分支重建法线。CPU 逐像素核对通道顺序、Z 和 Alpha。仅给定单位圆内输入，圆外行为需另行对照。默认写入 `build/test-results/<Run>/frames.bin` 与 `manifest.json`，后者标明 `standalone_bc5`。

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

需要[隔离游戏数据](official-compatibility.md#独立目录双地图复测)。每次使用新的 Run 名。普通采集 1～8 帧，`-Inputs` 录制 DX9 输入，不能与 `-Gpu` 或 `-Dx11Only` 同用。

```powershell
xmake f -y --game=y --tests=y --render_capture=y
xmake build launcher_install
./scripts/capture-render-pair.ps1 -Run menu01 -Start 60 -Frames 2 -Gpu
./scripts/build-render-replay.ps1
./scripts/replay-render-frames.ps1 build/test-results/pair-menu01/dx11 build/menu01-replay
```

首次缺少头文件时用 `build-render-replay.ps1 -FetchHeaders`。保留输入、日志和截图。采集结束用 `xmake f -y --render_capture=n` 并重新构建、装配。采集模块不得随包发布。

## 动态对照

用 `-Scene dynamic_fx -Shot dynamic_fx -Frames 8 -Gpu` 检查特效。`-Sweep` 仅支持水岸或室内地面指定镜头，3～8 帧。用 `replay_material.py` 定位材质事件，`material_temporal.py` 比较连续帧。相机、运动和输入不一致时剔除样本。
