# DX11 SMAA 1x 接入方案

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `dd02170` 或所述提交查阅。当前入口见[基础版索引](README.md)。

已接入原生 DX11。当前验证范围见[进度页](progress.md#当前状态)。上游源码和查找表随仓库提供，构建不依赖旧试验目录。

## 选择与范围

C1 已接入官方 SMAA 1x，用于改善模型轮廓、栏杆和斜线的阶梯感，保留原生分辨率和 HUD 清晰度。单帧方案不依赖运动矢量、相机抖动或上一帧，不能保证消除亚像素、高光和植被闪烁。按实测问题复核运动表现，本阶段不并行开发其他抗锯齿方案。

原版 [DX9 设备](../src/materialsystem/shaderapidx9/shaderdevicedx8.cpp)按设备能力创建多采样目标。DX11 后端（历史文件 `dd02170:src/materialsystem/shaderapidx11/shaderapidx11.cpp`）继承空实现的 MSAA 能力查询，现有 DX11 目标（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_backend.cpp`）为单采样。旧菜单里的采样倍数无法启用 SMAA。保留手动 DX9 对照，禁止自动切换后端。

## 开发顺序与分工

渲染和菜单分别以关闭路径、旧配置为基线。验证时按模块摘要区分构建。

| 工作 | 入口与做法 | 通过条件 |
| --- | --- | --- |
| 渲染 | 编译规则（历史文件 `dd02170:src/materialsystem/shaderapidx11/shaderbuild.lua`）、后处理（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_post.cpp`）、合成着色器（历史文件 `dd02170:src/materialsystem/shaderapidx11/post.hlsl`） | 开启时主场景每帧只走一次三遍处理。关闭时沿用原输出，不分配 SMAA 专用目标。切换尺寸、换图、重建设备后无残留 |
| 设置 | 预设（`../src/public/materialsystem/dx11_quality.h`）、读写（`../src/public/materialsystem/dx11_profile.h`）、[高级视频](../src/gameui/l4d360ui/vvideo.cpp)、DX11 窗口（`../src/gameui/l4d360ui/dx11options.h`） | v1 无损读取，取消不写，保存后重启恢复，显式参数不污染文件。DX9 保留原 MSAA 菜单 |
| 测试 | [渲染测试](../tests/render/render_tests.cpp)、[场景驱动](../scripts/check-visual.ps1)、设置测试（`../scripts/check-dx11-profile.ps1`）、菜单测试（`../scripts/check-dx11-menu.ps1`） | 固定机位只改变 SMAA，检查边缘、平坦区域、文字与准星。分开记录静帧和运动，报告尺寸、模式、实际执行遍数 |
| 集成 | [隔离构建与验收](build.md#固定视角画面对照) | [无包光照对照](visual-upgrade.md#无包画质对照)固定 AA。SMAA 专项只切换关、High、Ultra。可选包与空包使用相同 AA。C1 同构建复核四图、旧 Mod、正常战役与已知限制 |

## 渲染接点

固定参考 [iryoku/smaa 71c806a](https://github.com/iryoku/smaa/tree/71c806a838bdd7d517df19192a20f0c61b3ca29d)。取 SMAA.hlsl、Textures/AreaTex.h、Textures/SearchTex.h，保留[上游许可与署名](https://github.com/iryoku/smaa/blob/71c806a838bdd7d517df19192a20f0c61b3ca29d/LICENSE.txt)。目标为 Windows x64、D3D11、Shader Model 5。用 Windows SDK 的 FXC 在构建时生成 DXBC，把着色器和查找表嵌入 shaderapidx11.dll。跟踪包含文件变化，运行时不下载或编译，不增加安装入口。

本地上游副本（`../src/materialsystem/shaderapidx11/thirdparty/smaa/SMAA.hlsl`）保留算法与原许可，仅将两个 Effect 采样器声明改成 s0 线性、s1 点采样寄存器，并整理行末空白。两张表沿用上游字节。适配层（`../src/materialsystem/shaderapidx11/post_smaa.hlsl`）在像素阶段计算仿射偏移，复用 PostVS。三个入口都要保留首个 SV_Position 参数，确保 TEXCOORD0 与顶点输出同在寄存器 1。High 和 Ultra 各编译边缘和权重入口，共用不依赖预设的邻域混合。

在主视图 Engine_Post → FinishScene → ResolvePost 内，复用现有全屏三角形。保持 FP16 场景、曝光、Bloom、调色和色调映射顺序。合成后、HUD 前执行。跳过非主视图、纯复制、关闭后处理和场景调试输出。3.5 的 SSGI 等光照历史与此路径独立，勿将抗锯齿后的整帧反馈到光照历史。

1. **边缘检测**。合成到 RGBA8 typeless 纹理的 sRGB 渲染视图。用普通 UNORM 视图读编码颜色做亮度检测。清空 RG8 边缘目标后再绘制，防止丢弃像素留下上一帧的边。
2. **混合权重**。用边缘纹理、160×560 RG8 Area 表和 64×16 R8 Search 表生成 RGBA8 权重。使用上游 High 或 Ultra 预设，1x 子样本下标全零。
3. **邻域混合**。通过同一颜色纹理的 sRGB 采样视图读线性颜色，按权重混合到原 sRGB 输出。避免重复伽马转换。逐遍解绑输入，恢复采样器、常量缓冲与视口，随后绘制 HUD、字幕和菜单。

按实际输出尺寸更新倒数尺寸与像素尺寸。三张全分辨率中间纹理合计约 10 字节/像素，2560×1440 约 35.2 MiB，另计查找表和驱动开销。该值是预算估算，性能长测仍放在 3.7 与 4.5 冻结之后。

## 设置契约

[预设表](visual-upgrade.md#玩家画质设置)定义建议映射。使用 `-dx11smaa 0/1/2` 分别表示关闭、High、Ultra。档 0/1 默认关、2 默认 High、3 默认 Ultra。允许单独覆盖，不要求 PBR、IBL、GTAO、SSGI 或 SSR 开启。预览入口 E/B/R 固定档 3，S 使用保存设置。空包只撤资源，不能用来证明抗锯齿关闭。

DX11 下使用原抗锯齿行进入画质设置，清楚显示当前模式和重启提示。保留原 mat_antialias、mat_aaquality 值供 DX9 使用。将 v1 六位记录升级为 v2 七位，末位为 SMAA。旧记录按预设补齐，仅显式保存时升级。例：`v1 211110` 继承 High，写为 `v2 2111101`，均以 LF 结束。校验越界、截断、额外内容、写入失败、依赖联动和重启恢复。

## 实机复验

在隔离 Release 目录已准备好原版资源后运行。三档按关、High、Ultra 顺序将每轮输出的十位编号传给图像检查（`../scripts/measure-smaa.py`），需要 NumPy 和 Pillow。每档保存带 HUD、重复帧及无 HUD 三张图。只比较同分辨率、模块摘要、参数和机位脚本一致的样本。

~~~powershell
xmake build -j 3 launcher_install
foreach ($mode in 0,1,2) { ./scripts/check-visual.ps1 -Scene smaa_edges -Quality 3 -Smaa $mode }
python scripts/measure-smaa.py eff12dac78 d7a692e8df 823ec8da33
foreach ($mode in 0,1,2) { ./scripts/check-visual.ps1 -Scene smaa_edges -Quality 3 -Smaa $mode -Width 2560 -Height 1440 }
python scripts/measure-smaa.py aeed9cd15a 8f8c2a6038 2ffb9bf7d1
foreach ($mode in 0,2) { ./scripts/check-visual.ps1 -Scene smaa_motion -Smaa $mode }
~~~

街道眼位 (815, 3210, 639)，角度 (8, 2, 0)，曝光固定为 1。检查天空与路面亮度差可排除只有 HUD 的空白帧。准星覆盖取带 HUD 与无 HUD 的中心亮度差，电线区水平二阶差分均值反映相邻像素突变。该指标也会随模糊降低，必须结合原图看细线是否保留。运动场景另查树篱转身与窗口尺寸往返。脚本取景不计入 I2。旧试验 c1smaa13 及 c1preview11 不作为新实现的验证依据。

## 衣物往返与投射光

在隔离 Release 下显式传入 -Smaa 才追加往返。省略参数仍只跑 Ultra 的八组原位开关灯。

~~~powershell
foreach ($mode in 0,1,2) {
    ./scripts/check-visual.ps1 -Scene survivor_motion -SurvivorPackRoot build/perf/survivor-pbr-body-bc5-v1 -Smaa $mode
}
python scripts/measure-survivor-motion.py --smaa 660874180c b88cd4ba00 68059715c1
~~~

每档先拍八个姿势的关灯、开灯、撤灯，再固定投射光，把同一动作从 8/64 逐步推进到 24/64 并原路返回。每步停稳取一帧，共 33 帧。只比较六个模块、脚本、曝光、机位和其余启动参数相同的记录。四个躯干区域按 Coach、Nick、Ellis、Rochelle 排列。

| SMAA | 水平二阶差分绝对值均值 | 灰度 P99 | 同姿势往返平均绝对差最大值 |
| --- | --- | --- | --- |
| 关 | 3.558、4.732、5.210、1.919 | 52、89、87、39 | 0.1512 |
| High | 3.404、4.283、4.696、1.907 | 52、89、86、39 | 0.1579 |
| Ultra | 3.203、3.935、4.354、1.786 | 52、89、86、38 | 0.1558 |

三档各 57 张。躯干平均亮度较关闭最多变化 0.17 级，Ultra 原图中衣领、袖口与交叉手臂仍可辨。离散姿势的时间差分包含动作本身，不能据此判断正常播放时的高光闪烁。
