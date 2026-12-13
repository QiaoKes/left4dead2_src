# DX11 SMAA 1x 接入方案

**交接状态（2026-12-14）**　主线基准 `fda5c01` 没有 SMAA 源码。本文记录技术选择、试验依据和下一轮开发任务。下文的新参数、菜单和 v2 配置是设计目标，当前主线不支持。实际排期以[进度页](progress.md#下一步)为准。

## 选择与范围

C1 要先改善模型轮廓、栏杆与斜线的阶梯感，保留原生分辨率和 HUD 清晰度。只接入官方 SMAA 1x。单帧方案不依赖运动矢量、相机抖动或上一帧，也不能保证消除亚像素闪烁、镜面高光闪烁或植被随运动产生的锯齿。等四图实测后再评估剩余问题。本阶段不并行实现 FXAA、DX11 MSAA、TAA、超分辨率或锐化。

原版 [DX9 设备](../src/materialsystem/shaderapidx9/shaderdevicedx8.cpp)按设备能力创建多采样目标。[DX11 后端](../src/materialsystem/shaderapidx11/shaderapidx11.cpp)继承空实现的 MSAA 能力查询，现有 [DX11 目标](../src/materialsystem/shaderapidx11/dx11_backend.cpp)为单采样。旧菜单里的采样倍数无法启用 SMAA。保留手动 DX9 对照，禁止自动切换后端。

## 开发顺序与分工

三路可并行。先约定设置值与诊断格式，渲染和菜单分别以关闭路径、旧配置为基线。主线在同一构建上汇总证据。

| 工作 | 入口与做法 | 通过条件 |
| --- | --- | --- |
| 渲染 | [编译规则](../src/materialsystem/shaderapidx11/shaderbuild.lua)、[后处理](../src/materialsystem/shaderapidx11/dx11_post.cpp)、[合成着色器](../src/materialsystem/shaderapidx11/post.hlsl) | 开启时主场景每帧只走一次三遍处理。关闭时沿用原输出，不分配 SMAA 专用目标。切换尺寸、换图、重建设备后无残留 |
| 设置 | [预设](../src/public/materialsystem/dx11_quality.h)、[读写](../src/public/materialsystem/dx11_profile.h)、[高级视频](../src/gameui/l4d360ui/vvideo.cpp)、[DX11 窗口](../src/gameui/l4d360ui/dx11options.h) | v1 无损读取，取消不写，保存后重启恢复，显式参数不污染文件。DX9 保留原 MSAA 菜单 |
| 测试 | [渲染测试](../tests/render/render_tests.cpp)、[场景驱动](../scripts/check-visual.ps1)、[设置测试](../scripts/check-dx11-profile.ps1)、[菜单测试](../scripts/check-dx11-menu.ps1) | 固定机位只改变 SMAA，检查边缘、平坦区域、文字与准星。分开记录静帧和运动，报告尺寸、模式、实际执行遍数 |
| 集成 | [隔离构建与验收](build.md#c1-本地预览与同机位对照) | 重新构建程序 ZIP，增强包与空包使用相同 AA；再做同包关与开。重新核对 C1 四图、旧 Mod、正常战役与已知限制 |

## 渲染接点

固定参考 [iryoku/smaa 71c806a](https://github.com/iryoku/smaa/tree/71c806a838bdd7d517df19192a20f0c61b3ca29d)。取 SMAA.hlsl、Textures/AreaTex.h、Textures/SearchTex.h，保留[上游许可与署名](https://github.com/iryoku/smaa/blob/71c806a838bdd7d517df19192a20f0c61b3ca29d/LICENSE.txt)。目标为 Windows x64、D3D11、Shader Model 5。用 Windows SDK 的 FXC 在构建时生成 DXBC，把着色器和查找表嵌入 shaderapidx11.dll。跟踪包含文件变化，运行时不下载或编译，不增加安装入口。

在主视图 Engine_Post → FinishScene → ResolvePost 内，复用现有全屏三角形。保持 FP16 场景、曝光、Bloom、调色和色调映射顺序。合成后、HUD 前执行。跳过非主视图、纯复制、关闭后处理和场景调试输出。3.5 的 SSGI 等光照历史与此路径独立，勿将抗锯齿后的整帧反馈到光照历史。

1. **边缘检测**。合成到 RGBA8 typeless 纹理的 sRGB 渲染视图。用普通 UNORM 视图读编码颜色做亮度检测。清空 RG8 边缘目标后再绘制，防止丢弃像素留下上一帧的边。
2. **混合权重**。用边缘纹理、160×560 RG8 Area 表和 64×16 R8 Search 表生成 RGBA8 权重。使用上游 High 或 Ultra 预设，1x 子样本下标全零。
3. **邻域混合**。通过同一颜色纹理的 sRGB 采样视图读线性颜色，按权重混合到原 sRGB 输出。避免重复伽马转换。逐遍解绑输入，恢复采样器、常量缓冲与视口，随后绘制 HUD、字幕和菜单。

按实际输出尺寸更新倒数尺寸与像素尺寸。三张全分辨率中间纹理合计约 10 字节/像素，2560×1440 约 35.2 MiB，另计查找表和驱动开销。该值是预算估算，性能长测仍放在 3.7 与 4.5 冻结之后。

## 设置契约

[预设表](visual-upgrade.md#玩家画质设置)定义建议映射。拟用 `-dx11smaa 0/1/2` 分别表示关闭、High、Ultra。档 0/1 默认关、2 默认 High、3 默认 Ultra。允许单独覆盖，不要求 PBR、IBL、GTAO、SSGI 或 SSR 开启。预览入口 E/B/R 固定档 3，S 使用保存设置。空包只撤资源，不能用来证明抗锯齿关闭。

DX11 下拟用原抗锯齿行进入画质设置，清楚显示当前模式和重启提示。保留原 mat_antialias、mat_aaquality 值供 DX9 使用。拟将 v1 六位记录升级为 v2 七位，末位为 SMAA。旧记录按预设补齐，仅显式保存时升级。例：`v1 211110` 继承 High，写为 `v2 2111101`，均以 LF 结束。校验越界、截断、额外内容、写入失败、依赖联动和重启恢复。

## 本机试验与复验边界

本轮试验源码和驱动已撤回，未提交。以下仅为本机遗留的临时证据，不随 Git 分发。下一位开发者须从主线重新接入并重建，不能把现存 build 目录的 DLL 当成主线构建。旧的 install-c1preview11 仍是原先的 55 项预览。

| 本地位置（相对 build/perf） | 可复用内容 |
| --- | --- |
| smaa-upstream | 上述固定版本的上游仓库，使用前核对提交与许可 |
| smaa_edges-vis_ce3aacf345 | 关，日志 mode=0、passes=0 |
| smaa_edges-vis_deab2b15b8 | High，日志 mode=1、passes=3 |
| smaa_edges-vis_528a0c1709 | Ultra，日志 mode=2、passes=3 |
| install-c1smaa13 | 临时程序包 SHA-256 为 EA15829555B0674936735FABB6114CF0514AE3C076CDFBAD9E413C69E5AA05D9。menu_055030d152/edit 在操作中人工停止，退出 -1，保存与重启未验 |

三轮均在街道 1280×720、档 3、眼位 (815, 3210, 639)、角度 (8, 2, 0) 采集，退出 0，每轮有带 HUD、重复帧和无 HUD 三图。先看归档中的 scenario.txt、args.txt、hashes.csv 和 console.log。拟沿用日志样式 `DX11_SMAA mode=2 size=1280x720 passes=3`。执行遍数只说明走到了该路径，未证明画面改善。复验须补 2560×1440、角色运动、转身、透明植被和高反差细线，排除整体变糊或 HUD 受影响。脚本取景不计入 I2 正常战役。
