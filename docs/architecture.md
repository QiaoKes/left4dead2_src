# L4D2 本地增强版架构

依赖本机原版安装，在 L4D2 原生 Source 1 分支上升级画面和资源管理。保留游戏逻辑、AI Director、VPhysics / IVP、VScript / Squirrel、存档、网络协议与社区内容。独立发行、新 Workshop、官方匹配和 VAC 安全服不在范围内。

本文描述目标与模块边界。实际完成度见[当前状态](progress.md#当前状态)，任务顺序见[路线](roadmap.md#开发顺序)。

## 渲染验证边界

1. Xmake 和 GoogleTest 检查 CPU 逻辑、材质选择与 Shader 边界。
2. [Render Lab](render-lab.md) 用 WARP 或硬件运行生产函数、屏幕空间与后处理 Pass，读回浮点通道。解析解、高采样覆盖、时域对照与审核快照分开判定。真实资源绑定和游玩运动另验。
3. 模块集成检查 DLL、资源绑定与生命周期。仅遇到依赖真实场景的问题才选定点专项。
4. 端到端冒烟只查单次启动、进图、换图、渲染和退出。战役覆盖与真人签收另排。

[性能采样](performance.md#快速性能回归工具)独立于正确性。WARP 耗时仅衡量测试反馈速度。硬件帧时间、GPU 分段和占用分别记录，抓帧与正式基准分轮执行。

## 引擎、工具与本地资源

**引擎必须能用原版资源独立改善画面。** 设计和验收以跨地图、正常运动中的光照、阴影、材质响应与可读性为准。工具与资源包独立更新，玩家可选装或撤下成品。

| 部分 | 负责什么 | 安装边界 |
| --- | --- | --- |
| L4D2 Enhanced | x64 客户端、Steamworks、通用资源管理、DX11 及 [PBR v1](pbr-materials.md) | 单入口 ZIP 仅含自带程序和允许随包提供的通用成品，不含第三方材质 |
| PBR Tools | 核对有效来源，接收原版 AI 增强图或获准使用的 DDS，按需提取 USD 材质字段，输出清单和校验报告 | 制作端独立运行。图像模型、USD 源文件与工具不随客户端部署 |
| Local PBR Pack | 每包提供 KeyValues 清单 `materials.kv` 和 DDS 成品，不覆盖同名 VMT 或 VTF | 用户可选，放在 `enhanced/packs/local/`。引擎安装和覆盖升级均不写入这里 |

**一套运行时。** FileSystem 保留原有挂载顺序。MaterialSystem 在材质初始化或重载时选择有效输入，TextureManager 统一管理 VTF 与 DDS 的缓存、上传与释放。DX11 按材质类别、有效通道和视图处理，不按地图、材质路径、作者、订阅 ID 或工具写画质特例。资源路径和摘要仅用于定位与校验。

**实施边界。** 原生 PBR v1 和早期庭院试包沿用 VMT/VTF。[3.1](roadmap.md#材质接入顺序) 已接通独立清单与二维 DDS，支持范围见[独立增强包格式](pbr-materials.md#独立增强包格式)。保留原版 VTF 格式，不引入第二套材质管理器、运行时 OpenUSD 或 RTX Remix。游戏启动、加载、绘制和后台均不执行资源转换。

## 从资源到画面

~~~text
原版、DLC、地图、手装 Mod、Workshop
                ↓
Source 按原规则确定有效 VMT、Patch 和每张 VTF
                ↓
MaterialSystem 保留旧语义，PBR 开启时先查原生声明，仅未声明时匹配可选清单
                ↓
TextureManager 加载选中的 VTF 或 DDS，复用原材质对象
                ↓
DX11 前向绘制 → 主视图辅助输出 → 按有效输入合成光照、阴影与反射
                ↓
水面、透明、烟火、HDR、色调映射
                ↓
主视图 SMAA 1x（可关）→ HUD、字幕、菜单
~~~

图示表示数据依赖。原版与普通高清 Mod 共用旧材质语义。原生声明和独立成品共用 PBR 着色器，选择顺序以[材质规则](pbr-materials.md#选择与回退)为准。实际绘制按材质和视图组织，HUD、烟火等专用效果不强制使用 PBR 或参与所有光照阶段。

| 模块 | 设计与实现入口 |
| --- | --- |
| 客户端与构建 | Windows x64、MSVC、C++23、Xmake、GoogleTest。[构建入口](build.md#一键构建)与[启动器](../src/launcher/launcher.cpp)。DX11 默认，DX9 只手动对照，不自动回退 |
| 材质与光照 | [材质系统](../src/materialsystem/cmaterial.cpp)先解析有效资源。按[选择与回退](pbr-materials.md#选择与回退)决定该表面的输入，缺图只影响对应表面。见[三类输入](pbr-materials.md#统一光照与三类材质输入)与[世界着色器](../src/materialsystem/shaderapidx11/world.hlsl) |
| 画质配置 | [高级视频窗口](../src/gameui/l4d360ui/dx11options.h)编辑低、中、高、极高及自定义草稿。[本地配置](../src/public/materialsystem/dx11_profile.h)保存后重启生效，[启动器](../src/launcher/launcher.cpp)与[设置解析](../src/public/materialsystem/dx11_quality.h)按[画质设置](visual-upgrade.md#玩家画质设置)确定本次实际值 |
| 资源管理 | [挂载与会话排序](../src/engine/filesystem_engine.cpp)决定生效来源。3.1 离线制作与 4.1 挂载共用来源和依赖定义，保留原版、DLC、地图 Patch、用户覆盖及服务器限制。见[启动与更新](official-compatibility.md#workshop-启动与重复加载) |
| 社区兼容 | 按[旧版内容类型](mod-stability.md#旧版社区内容兼容)分别验证数据、脚本、着色器和原生扩展。x86 DLL 不能直接加载到 x64 进程。优先修复已复现的崩溃，保持协议和模型格式 |
| Steam 与联机 | 沿用 L4D2 Workshop，由 x64 客户端通过 Steamworks 同步订阅。保留真实认证，仅连接明确指定的自建非 VAC 服。[隔离测试与真实联机](official-compatibility.md#验收矩阵)分别验收 |

### 通用材质与光照

### DX11 对照底座

`-dx11parity` 仅用于隔离开发构建。启动器跳过保存档，[ReadLaunch](../src/public/materialsystem/dx11_quality.h) 在各模块统一返回零档并关闭单项增强与场景调试。原有 `-dx11quality 0` 仍允许单项覆盖。两种入口不改写保存档。首次 Present 输出 `DX11: parity active`。此入口隔离运行时功能，共用现有着色器和二进制。

| 处理 | 范围与依据 |
| --- | --- |
| 保留 | Xmake、x64 启动、文件系统、VMT/Patch、Mod 优先级、纹理句柄、设备与交换链、网格上传、骨骼提交、测试脚本及 Render Lab。这些模块服务两种模式，保留不代表绘制结果已经等价 |
| 隔离 | `pbr_pack.cpp`、`pbr_init.inl` 和 `scene_submit.inl` 通过 PBR 开关阻止增强包和绘制。IBL、GTAO、SSGI、SSR、SMAA、增强阴影和特效过滤关闭。场景调试不能触发 `SceneMarker` 创建光照历史。忽略强制 Bloom、关闭后处理与测试去颗粒参数 |
| 先核对再改 | `dx11_texture.cpp` 的格式与采样、`world.hlsl` 的方向光页与 SSBump、`model.hlsl` 的顶点光与 Phong、`unlit.hlsl` 的混合、`dx11_post.cpp` 的曝光与合成。原材质请求的 Bloom、运动模糊与曝光仍需保留 |
| 测试 | 保留位图、VTF、材质、设置、光照、绘制和旧 Mod 回归。增强专项与底座共用测试目标，离屏数值和实机路径覆盖不同。继续复用街道脚本和机位检查 |

**现有基础。** [世界](../src/materialsystem/shaderapidx11/world.hlsl)与[模型](../src/materialsystem/shaderapidx11/model.hlsl)的旧路径已参与[主视图多渲染目标输出](../src/materialsystem/shaderapidx11/scene_submit.inl)。旧 BSP 的混合烘焙光没有独立环境项，旧模型可分出环境立方体光。旧路径的粗糙度为 1、反射替换权重为 0，缺失的通道由原路径处理。

**3.5 已接入。** 增强档为世界法线、SSBump、环境遮罩及普通模型法线、Phong 指数图选择线性视图，避免先按颜色解码插值再逆转。各槽独立回退，保留原有 Alpha、BC5 和混合语义。档 2、3 在有投影深度且半径不超过 1.5 纹素时，对比较结果按相交面积加权，其他情况保留原过滤。

[模型点光](../src/engine/model_dynamic_light.h)只接受本帧可追溯的非独占、无特殊标志的运行时点光。通过渲染期 LightDesc 标志和已有常量传给着色器，只将其漫反射与手电漫反射写入 RT2。排除静态灯、仅实体光、追加的衰退光及高光。RT1.a 低七位保留表面类别，最高位禁止移动世界几何复用历史。GTAO 与 SSGI 共用半分辨率代表点、深度范围与奇数尾格规则，档 2 用 2×2、档 3 用 3×3 邻域重建。

**3.5 设计。** 沿用前向绘制和线性 HDR 合成。按需分配[主视图辅助缓冲](../src/materialsystem/shaderapidx11/scene_buffers.inl)，复用深度、法线和光照历史。

**世界与探针边界。** 世界 LightmappedGeneric、WorldVertexTransition 和地形路径保留光照贴图、SSBump、过渡遮罩、细节和手电的原语义。增强档仅为 t10～t13 的世界数据选择线性视图，并逐槽回退。有效 BSP 面探针只在主视图、不透明、非裁剪、非投射且 cubemap 有 mip 和可信遮罩时替换反射项；`env_cubemap` 占位、错误或无 mip 不得成为增强探针。原混合烘焙光留在场景色，探针只提供独立反射权重与反射颜色，避免把 AO 重复施加到烘焙漫反射。实际 mip 足迹用于 SSR 清晰度，未命中或脱屏仍回退到探针。该准入是通用材质规则，不按地图或材质路径定制。

1. **材质输入。** MaterialSystem 按类别提供生效的法线、Phong、遮罩和可选的显式 PBR 通道，标明各项是否有效。缺少信息时用保守的类别默认值或关闭对应贡献。旧材质保留原图，不推测 ORM 或金属度，不自动切到 PBR。显式关闭、无效声明和来源失配仍按[原规则](pbr-materials.md#选择与回退)处理。
2. **光照与阴影。** [分开记录](../src/materialsystem/shaderapidx11/lighting_split.hlsli)烘焙、动态漫反射、环境和探针镜面贡献。新增动态光必须能追溯到场景光源，分别验证接触和投射阴影。GTAO 只作用于可信的间接光，避免与材质 AO 重复压暗。保留无法拆分的烘焙光，SSGI 只采可分离的动态漫反射。
3. **合成与历史。** [SSR](../src/materialsystem/shaderapidx11/ssr.hlsl)按置信度替换已有探针贡献，未命中或脱屏保留探针，无有效权重时跳过。动态像素没有可靠运动信息时拒用历史，遮挡、切镜、换图、缩放或资源重建后丢弃失效历史。
4. **专用路径。** 地形混合、蒙皮、眼睛和伤口保留专用语义。透明、水面、粒子及第一人称按需使用共享光照，不强制写入不透明主视图缓冲。反射视图、阴影和界面独立处理。

### DX11 设置与最终画面

DX11 是默认渲染后端。画质档位在后端内选择效果。本次显式参数优先，其次是 `left4dead2/cfg/dx11_quality.txt` 中的有效保存值，最后才用内置档 0。显式预设替换整份保存值，单项只覆盖对应字段，随后检查 IBL 对 PBR、SSR 对 IBL 的依赖。命令行不改写用户文件。设置扩展须兼容原 v1 文件，旧档缺少的新字段由预设补齐，坏档整体忽略。

[SMAA 1x](smaa.md)已接入主视图，在色调映射后、界面绘制前处理本帧边缘，独立于 PBR、探针和 3.5 光照历史。关闭时沿用原输出。尺寸变化、换图和设备重建须验证中间资源释放及重建。后续按[后处理路线](roadmap.md#36-原生-dx11-后处理与算法复用)复用原生全屏绘制，ReShade 仅供离线对照与移植参考。

## 目录与写入边界

**最终只启动一个 x64 客户端。** 关闭游戏，将一个 ZIP 解压到 Steam 的 Left 4 Dead 2 根目录，覆盖 left4dead2.exe，沿用原启动路径。无需安装器、配置路径、迁移存档或复制 Mod。目前仅验证[隔离 ZIP 样板](runtime-paths.md#zip-装配与验收)，不得覆盖 Steam 安装。

### 压缩包里有什么

ZIP 根目录直接放入口和两处模块目录，无额外外壳。仅在有可分发成品时附上增强资源目录。

~~~text
left4dead2.exe                 替换原入口
bin64/                         launcher、engine、DX11 和配套 x64 运行库
left4dead2/bin64/              x64 client、server、matchmaking
enhanced/packs/                可选，随包清单与 base/ 通用成品
~~~

只打包允许随包提供的运行文件和成品。[DX11 着色器](../src/materialsystem/shaderapidx11/shaderbuild.lua)嵌入模块。外部转换器、原版资源、Workshop、开发脚本和用户数据不进入 ZIP。

### 解压并启动后

~~~text
Left 4 Dead 2/
├── left4dead2.exe             唯一客户端入口，x64
├── bin64/                     引擎模块
├── bin/                       旧 x86 文件留在原处，不加载
├── update/、left4dead2_dlc*/  继续读取原有资源
├── left4dead2/
│   ├── bin64/                 游戏模块
│   ├── bin/                   旧 x86 文件留在原处，不加载
│   ├── cfg/、ems/、save/      复用已有配置、脚本数据和存档
│   ├── addonlist.txt          复用启用状态和顺序
│   ├── maps/、pak01*.vpk      原有内容
│   └── addons/                手装 Mod 和 workshop/ 订阅包
└── enhanced/
    ├── packs/                 可选，base/ 随包更新，local/ 留给用户成品
    ├── cache/                 按需创建，可重建索引
    └── logs/                  按需创建，增强版诊断
~~~

### 单入口安装与验收

- **程序**　同名替换只涉及原版入口。两处旧 bin 和根目录残留 DLL 不清理、不作为备用来源。按[统一路径设计](runtime-paths.md)核对实际加载的模块及其依赖。
- **数据**　安装与升级保留已有用户文件。运行时配置、存档、[脚本数据](runtime-paths.md#脚本与-mod-写入兼容)及插件选择沿用原路径读写。挂载和材质增强只读源包，订阅同步独立处理。
- **升级**　按[ZIP 验收](runtime-paths.md#zip-装配与验收)核对覆盖升级。Steam 更新或验证完整性可能覆盖入口。项目不监控官方版本，不自动修复入口，也不提供原版备份或恢复流程。

### 资源生命周期

- **制作**　外部工具读取有效依赖，输出[独立增强包](pbr-materials.md#独立增强包格式)、版本清单和例外报告。清单描述资源依赖，不给源包增加搜索优先级。游戏不调用转换器。详见[生成与撤销](visual-upgrade.md#轻量离线工具与工作量)。
- **启动**　直接只读挂载已安装且启用的原包。缓存可复用元数据，新进程仍须建立挂载。挂载和索引不触发插件移动或清理。删除缓存不影响配置和成品。见[重复拷贝验收](official-compatibility.md#workshop-文件复用与重复拷贝)。
- **变更**　若玩家只换一张 VTF，也要重新核对依赖。失配仅停用对应增强，保留用户贴图。会话中变更等到允许刷新时处理，不能凭包数相同跳过刷新。确认等价才跳过全量重载。
- **验收**　先做[无包画质对照](visual-upgrade.md#无包画质对照)，再独立检查可选成品和旧 Mod 的覆盖与撤销。[C1 预览](visual-upgrade.md#c1-预览版并行计划)保留正常合作签收。3.7 在无包收益、全战役、旧 Mod 和设置通过后再切新安装默认值，已有设置优先。见[阶段验收条件](roadmap.md#第三阶段--全游戏画质升级)。
