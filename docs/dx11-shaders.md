# DX11 绘制与 Shader 排查

DX9 和 DX11 共用 MaterialSystem、ShaderSystem 和标准材质的 C++ 决策。DX11 按原有程序名与静态、动态编号选择 SM5。文件名相同不能证明实际命中同一组合。

## 从材质找到 Pass

1. 按[有效来源](mod-stability.md)核对 VMT、Patch、代理和 VTF，记录贴图格式、Mip、色彩空间和遮罩。缺辅助贴图时只降级对应功能。修复后复验完整重载。
2. 从 [标准材质](../src/materialsystem/stdshaders/) 查静态快照和动态命令。跟踪 [绘制准备](../src/materialsystem/shaderapidx11/native_draw.cpp)、[Pass 绑定](../src/materialsystem/shaderapidx11/native_pass_bindings.h) 和 [程序与固定状态](../src/materialsystem/shaderapidx11/native_pipeline.cpp)。
3. 核对 [网格与常量](../src/materialsystem/shaderapidx11/native_mesh.cpp)、[纹理与视图](../src/materialsystem/shaderapidx11/native_textures.cpp)、[HLSL](../src/materialsystem/shaderapidx11/sm5/) 和 [显示](../src/materialsystem/shaderapidx11/native_device.cpp)。关注 UV 声明、采样器、骨骼、深度和透明顺序。
4. 用 [Render Lab](render-lab.md) 固定输入比较像素。双端都出现的问题应补 Steam 原版对照，检查共享逻辑。

## 独立着色器包

Xmake 构建需 PATH 上有 Python 3.10+ 和标准库 bz2。FXC 生成头和 native_sm5_table.h 只用于构建与审计。[打包器](../scripts/shader_pack.py)按 DXBC 内容去重，以 128 KiB 为未压缩块上限，分别进行 bzip2 压缩。相同内容保留原时间戳。每个模块以所在目录解析 `shaders/dx11_sm5.bin`，开发客户端在 game/bin 下查找，发布版在 bin64 下查找，测试程序使用其旁边的 shaders 目录。仅替换 HLSL 时仍需重新构建并暂存独立包。

## 组合审计

先确认隔离副本的 hl2/shaders/fxc 已准备好。使用实测日志或组合键缩小范围，避免全量枚举。

```powershell
python -B scripts/shader_scan.py
python -B scripts/shader_audit.py --vcs build/profiles/dev/windows/x64/release/game/hl2/shaders/fxc --keys build/vcs-keys.json --out build/shader-audit.json
python -B scripts/combo_analyzer.py --audit build/shader-audit.json
python -B scripts/shader_migrate.py --keys build/vcs-keys.json --out build/clear-check bufferclearobeystencil_vs20:1:0
```

区分源码声明、VCS 有效键、实际绘制、生产 SM5 注册、像素一致五类证据。离线候选只写 build。旧的冻结 DX9 清单可通过 `git show d4613815:docs/dx11-shaders.md` 查阅。
