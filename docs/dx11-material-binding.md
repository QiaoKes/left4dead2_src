# DX11 模型材质绑定

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `dd02170` 或所述提交查阅。当前入口见[基础版索引](README.md)。

不透明刚体与符合条件的[普通蒙皮](pbr-materials.md#普通蒙皮样板)已接入 PBR。实际接线见 InitPbr（`../src/materialsystem/stdshaders/pbr_init.inl`）、ScenePbrMaterial（`../src/materialsystem/shaderapidx11/pbr_material.inl`） 和 BindPbr（`../src/materialsystem/shaderapidx11/pbr_binding.inl`）。旧材质的 Phong、法线和专用遮罩按原语义参与[通用光照](architecture.md#通用材质与光照)，无需 PBR 声明。

## 已有路径

| 位置 | 当前行为 |
| --- | --- |
| [`CMaterial::PrecacheVars`、`InitializeShader`](../src/materialsystem/cmaterial.cpp) | 通过已有文件系统和 Patch 规则取得生效的材质，建立参数并调用 `InitShaderParameters`。材质代理也由 MaterialSystem 管理 |
| [`VertexLitGeneric`](../src/materialsystem/stdshaders/vertexlitgeneric_dx9.cpp) | `SHADER_INIT_PARAMS` 处理参数默认值。`CMaterial::Precache` 调用 `InitShaderInstance`，进入 `SHADER_INIT` 加载纹理。DX11 复用这份材质定义 |
| `MaterialLayout`（历史文件 `dd02170:src/materialsystem/shaderapidx11/ui_mesh.inl`）、`UISubmitModel`（历史文件 `dd02170:src/materialsystem/shaderapidx11/scene_submit.inl`） | 识别模型网格，读取当前生效材质、姿态、顶点光照、调制与光源。`SceneModelSurface` 处理法线、高光及感染者参数 |
| `UITextureParameter`（历史文件 `dd02170:src/materialsystem/shaderapidx11/ui_submit.inl`）、`UITexture`（历史文件 `dd02170:src/materialsystem/shaderapidx11/ui_texture.inl`） | 通过 `ITextureInternal::GetTextureHandle` 取得当前帧的 ShaderAPI 句柄，解析成设备资源。`UIWriteTexture` 对普通上传传 `srgb=true`，具体视图格式由 `GetLayout`（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_texture.cpp`） 决定 |
| `DrawModel`（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_model.cpp`）、`ModelPS`（历史文件 `dd02170:src/materialsystem/shaderapidx11/model.hlsl`） | 提交纹理、常量和骨骼矩阵，计算烘焙光、环境光、局部光、Phong 和雾。手电使用额外的投影光通道 |

当前模型槽位如下。纹理通常使用同编号采样器，深度比较使用 `Load`。

| 槽位 | 旧输入与解释 |
| --- | --- |
| `t0` | `$basetexture` 与 `$frame`。普通基础色按 sRGB 读取，感染者材质还原 RGB 遮罩，亮度来自 Alpha |
| `t1`、`t2`、`t3` | 眼睛专用的虹膜、线性角膜数据和眼窝遮蔽。只使用当前材质实际提供的纹理 |
| `t4`、`t12`（眼睛） | `Eyes` 的高光贴图和 `EyeRefract` 的显式环境立方图，与感染者和普通模型分开绑定 |
| `t4`、`t5` | 感染者 `$detail` 与 `$gradienttexture`，分别为细节数据和调色表 |
| `t6`、`t14` | 手电投影颜色与阴影深度 |
| `t7`、`t10` | `$bumpmap` 与 `$phongexponenttexture`。BC5 法线直接读线性值，增强路径优先对普通模型的八位数据图使用独立线性视图，按槽记录编码。未开启或视图不可用时仍经 `MaskValues` 恢复编码值。感染者专用路径保持原语义。指数图在 `SceneModelSurface` 中绑定 |
| `t8`、`t9` | 伤口遮罩 `$woundcutouttexture` 与烧灼颜色 `$burndetailtexture` |
| `b0`、`b1`、`b3` | 模型和材质常量、顶点阶段的骨骼或刚体实例矩阵、相机与雾。`b0` 的原有字段偏移保留，从 1024 字节处追加 128 字节眼睛参数 |

### 眼睛与角色运动

[StudioRender](../src/studiorender/r_studiodraw.cpp) 每只眼更新投影向量。DX11 将 `Eyes`、`EyeRefract` 及其 DX9 名称按模型网格提交，使用本次世界坐标投影虹膜。前者保留底色与虹膜 Alpha 混合，后者使用球面求交、角膜视差、瞳孔缩放和眼窝遮蔽。无角膜数据时关闭视差，无显式立方图时不加眼球环境反射。材质缺少有效投影时保留可用底图。眼睛不进入普通 PBR 或 Phong 探针分支。此路径复用 DX11 直射光，尚未验证与旧着色器的高光强度一致。

增强档对蒙皮和刚体统一使用逆转置法线，行向量模型矩阵先转置，镜像时反转切线手性。普通模型与显式 PBR 模型分别输出类别 2 和 3，均拒绝沿用前帧光照。两者的探针要求有效实例、非占位立方图与多级 mip。无实例来源时关闭探针贡献。

使用 `-dx11stats` 检查 `DX11_MODEL_EYE`。模式 1、2 分别代表上述两类眼睛，`maps` 低四位对应角膜、眼窝、环境反射、高光。实机仍需检查不同角色连续转头、眼球跟随、左右眼、近远 LOD 和手电切换。离屏断言（`../tests/render/model_dynamic_light_test.hlsl`）只覆盖投影、瞳孔、球面命中与回退、法线和历史资格。

## 模型 PBR 选择与绑定

### 独立 DDS 输入的目标

[3.1A 与 3.1C](roadmap.md#材质接入顺序)复用纹理管理器和已有 PBR 绘制接口。[纹理管理器](../src/materialsystem/texturemanager.cpp)接收已选择的 DDS，交给 CTexture 上传各级压缩块。DX11 纹理映射（历史文件 `dd02170:src/materialsystem/shaderapidx11/dx11_texture.cpp`）按通道区分 BC7 sRGB 主色和线性数据。共用解码（`../src/materialsystem/shaderapidx11/pbr_channels.hlsli`）保留 RGB 法线与 ORM，BC5 法线重建正 Z，BC4 粗糙度与 ORM 复用同一槽位。

新增 DDS 入口先支持普通二维 BC4、BC5、BC7，按[通道语义](pbr-materials.md#独立增强包格式)选择视图和解码。保留各级压缩块，分开验证文件内容、驻留 mip 与着色结果。纹理对象的缓存、重载、释放沿用现有生命周期。下文槽位表描述当前实现，新增编码不得改变旧材质含义。

### 选择时机和所有权

[独立成品匹配](pbr-materials.md#选择与回退)从原始字段区分未声明和作者显式关闭。校验通过的成品复用同一套纹理绑定，绘制阶段不接收作者、包名或订阅编号。

1. 在 `VertexLitGeneric` 的共享参数表末尾声明增强字段，保留旧参数编号。先处理有效版本，再读取增强贴图名称。DX9、开关关闭或显式版本为 0 时不调用增强资源的查找和加载。版本未知时保留当前材质的旧路径。
2. 模型增强限于声明或成品校验通过的不透明普通 UV0 刚体和符合条件的普通蒙皮。检查代理、动画帧、特殊 UV、透明和裁剪。感染者、伤口等专用通道沿用原路径。加载时只确定资源可用性，提交时另查当前网格和通道是否适用。刚体实例可复用同一组输入。
3. 在材质初始化阶段加载并验证声明过的纹理。引擎现有材质变量持有 `ITexture` 引用，设备纹理由 ShaderAPI 记录持有。将选择结果、可选项位图和标量随材质实例保存。`UISubmitModel` 只传递本次绘制借用的资源及常量，禁止长期缓存裸 `DX11::Texture*`、设备视图或可能回收复用的整数句柄。
4. `Uncache` 时撤销选择并释放增强引用。`Refresh`、`RefreshPreservingMaterialVars`、挂载变化后的材质重载和开关变化均需重建选择。保留变量刷新时也要处理旧的纹理引用。`ReloadTextures` 或设备重建后重新解析有效视图。`GetChangeID()` 仅反映变量变更，不能替代卸载和设备生命周期通知。
5. 禁止在 `DrawModel` 或逐帧提交时解析 VMT、扫描文件、生成贴图、推断材质、重复尝试加载失败资源或写入游戏目录。启动开关由各模块首次读取后保持，改变开关需重启。选择状态仅属于本地渲染，不改变存档、网络、MDL 或 VTF 格式。

### 模型输入布局

以下槽位仅适用于模型 PBR 变体（`../src/materialsystem/shaderapidx11/pbr.hlsli`）。世界着色器拥有独立的 LightmappedGeneric / WorldVertexTransition 布局，保留 t1/s1 光照贴图、t6/s6 手电，并将 t8 环境立方图、t9 第二层基础色、t10/t11 法线、t12 混合调制、t13 环境遮罩和 t15 细节分别绑定。世界法线基由 UV 导数重建，世界探针来自有效 BSP 面探针，不读取模型的 `$pbrprobe` 槽位。

| 输入 | 绑定与校验 |
| --- | --- |
| `$pbrversion` | 整数 1 声明 v1。未声明任何 PBR 字段时才允许匹配独立包。显式 0、无效或不支持的声明保留旧材质 |
| `$pbrbasecolor` | 原生 v1 必填，独立包也可显式复用原主色。`t0/s0` 用 sRGB 视图，硬件解码后在线性空间着色。保留旧基础色引用 |
| `$pbrnormal` | 可选，`t7/s7`，线性 RGB 或 BC5 XY 切线空间法线。按模型切线和手性解码归一化，省略时采用几何法线 |
| `$pbrroughnessmap` | 可选，`t11/s11`，与 ORM 互斥。读取线性 BC4 的 R，遮蔽为 1，金属度取标量 |
| `$pbrorm` | 可选，`t11/s11`，线性 RGB 分别表示环境遮蔽、感知粗糙度和金属度。存在时忽略两个标量 |
| `$pbrroughness`、`$pbrmetallic` | 无 ORM 时按 `[0,1]` 校验，缺省为 `0.5` 和 `0`，环境遮蔽为 `1` |
| `t12/s12`、`t13/s13` | 模型 PBR 分别绑定局部环境立方图和 BRDF 积分表。原立方图 mip 仅近似粗糙反射，尚未采用离线 GGX 预过滤。世界路径的 t12/t13 则是混合调制与环境遮罩，见下文 |
| `PS b2` | 16 字节，依次为 `float roughness`、`float metallic`、`uint flags`、`float envScale`。位 0～4 分别表示法线、ORM、IBL、独立粗糙度图、BC5 法线。与加载阶段的纹理掩码分开 |

ORM 与法线通过 `PrepareLinear`、`BindLinear` 使用线性视图。线性数据在线性视图中完成过滤，采样后再反推编码会改变插值结果。所需视图不可用时回到当前材质的旧路径。不能修改共用贴图的全局采样语义。

单层世界 LightmappedGeneric 和增强档下非无缝映射的双层 WorldVertexTransition 在 PS t15/s15 绑定 mode 0 的 $detail 线性视图，0.5 为中性。用缩放后的主色 UV 乘 $detailscale，按 $detailblendfactor 在单位值和两倍细节颜色乘 $detailtint 之间插值。只调制主色，保留法线、ORM 和光照贴图坐标。-dx11tracetexture 指定材质名时，首次匹配输出 DX11_DETAIL。

世界路径的探针与模型 PBR 分开处理。仅在 DX11Quality::Ibl() 开启、主视图不透明且非裁剪/非投射、材质存在有效环境立方图并拥有 mip 链、环境遮罩可信时启用旧探针贡献；`env_cubemap` 占位、错误纹理、无 mip 或异常权重均回退。t8 采样反射颜色，t12/t13 分别保持过渡调制与环境遮罩。原 BSP 混合烘焙光仍写入原场景色，不把探针 AO 叠加到烘焙漫反射。探针响应写入独立反射权重，保留原环境 tint、Alpha/遮罩、Fresnel 与雾透过率。HDR 整数探针的 16 倍缩放只在原始绑定阶段保留，探针权重本身不重复放大。采样足迹使用实际 cubemap mip 的 CalculateLevelOfDetail，用于 SSR 清晰度与回退判定。首次功能绑定可由 -dx11stats 输出 DX11_WORLD_FEATURE，不代表跨战役视觉验收已完成。

**世界过渡与裁剪。** 增强档按原版双层材质语义分开处理主色、反射遮罩和覆盖范围。两层 Alpha 混合值用于反射遮罩，裁剪沿用首层 Alpha。主色 Alpha 专用于环境遮罩时不再参与透明度。位移顶点 Alpha 只控制混合，即使第二层资源损坏也不转为透明度。世界网格改用 DepthWrite 投射阴影时，按基础纹理裁剪，忽略顶点混合权重。普通法线抵消或 UV 导数退化时使用几何法线和普通光照页，SSBump 的零权重仍表示遮挡。BSP 面查询和显式世界探针都排除默认占位、错误纹理和单级立方图。

[离屏验证](render-lab.md)核对渐变和遮罩。世界 GTest（`../tests/render/world_lighting_tests.cpp`）补充探针准入、阴影顶点权重和退化输入。实机需分别检查跨图地形过渡、近远植被投影、刚体 LOD、干湿表面和反射脱屏，不能由离屏用例代签。

### 诊断和验收

- 对显式请求但回退的材质，记录最终材质名、字段和原因。按材质实例、加载代次和原因去重。区分版本、类型、参数范围、缺图、错误纹理、资源视图和着色器不可用。没有增强声明的旧材质不逐件打印。
- 分开统计已声明、资源有效、实际绘制、回退的材质数量。启用 PBR 后直接光与 IBL 使用新响应，避免再叠加旧 Phong。手电附加通道只增加该光源的贡献。关闭后恢复旧资源和旧绘制，不切换到 DX9。
- 用同镜头、同曝光的金属与非金属样例验证 ORM 和标量，再测试缺图、未知版本、代理、共用纹理、禁用增强包、重载和设备重建。关闭 PBR 时不查独立成品。开启后，未声明的旧材质可查清单，无匹配项时不加载额外贴图。阶段 5 再按[性能方案](performance.md)报告显存和 GPU 耗时。
