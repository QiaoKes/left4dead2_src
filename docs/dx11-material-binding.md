# DX11 模型材质绑定

不透明刚性模型已接入增强字段、线性视图、PBR 着色器和环境反射。实际接线见 [InitPbr](../src/materialsystem/stdshaders/pbr_init.inl)、[ScenePbrMaterial](../src/materialsystem/shaderapidx11/pbr_material.inl) 和 [BindPbr](../src/materialsystem/shaderapidx11/pbr_binding.inl)。适用范围以 [PBR 材质规范 v1](pbr-materials.md) 为准。世界与蒙皮见[全战役画质计划](visual-upgrade.md)。

## 已有路径

| 位置 | 当前行为 |
| --- | --- |
| [`CMaterial::PrecacheVars`、`InitializeShader`](../src/materialsystem/cmaterial.cpp) | 通过已有文件系统和 Patch 规则取得生效的材质，建立参数并调用 `InitShaderParameters`。材质代理也由 MaterialSystem 管理 |
| [`VertexLitGeneric`](../src/materialsystem/stdshaders/vertexlitgeneric_dx9.cpp) | `SHADER_INIT_PARAMS` 处理参数默认值。`CMaterial::Precache` 调用 `InitShaderInstance`，进入 `SHADER_INIT` 加载纹理。DX11 复用这份材质定义 |
| [`MaterialLayout`](../src/materialsystem/shaderapidx11/ui_mesh.inl)、[`UISubmitModel`](../src/materialsystem/shaderapidx11/scene_submit.inl) | 识别模型网格，读取当前生效材质、姿态、顶点光照、调制与光源。`SceneModelSurface` 处理法线、高光及感染者参数 |
| [`UITextureParameter`](../src/materialsystem/shaderapidx11/ui_submit.inl)、[`UITexture`](../src/materialsystem/shaderapidx11/ui_texture.inl) | 通过 `ITextureInternal::GetTextureHandle` 取得当前帧的 ShaderAPI 句柄，解析成设备资源。`UIWriteTexture` 对普通上传传 `srgb=true`，具体视图格式由 [`GetLayout`](../src/materialsystem/shaderapidx11/dx11_texture.cpp) 决定 |
| [`DrawModel`](../src/materialsystem/shaderapidx11/dx11_model.cpp)、[`ModelPS`](../src/materialsystem/shaderapidx11/model.hlsl) | 提交纹理、常量和骨骼矩阵，计算烘焙光、环境光、局部光、Phong 和雾。手电使用额外的投影光通道 |

当前模型槽位如下。纹理通常使用同编号采样器，深度比较使用 `Load`。

| 槽位 | 旧输入与解释 |
| --- | --- |
| `t0` | `$basetexture` 与 `$frame`。普通基础色按 sRGB 读取，感染者材质还原 RGB 遮罩，亮度来自 Alpha |
| `t4`、`t5` | 感染者 `$detail` 与 `$gradienttexture`，分别为细节数据和调色表 |
| `t6`、`t14` | 手电投影颜色与阴影深度 |
| `t7`、`t10` | `$bumpmap` 与 `$phongexponenttexture`。BC5 法线直接读线性值，旧八位数据贴图目前经 `MaskValues` 恢复编码值。指数图在 `SceneModelSurface` 中绑定 |
| `t8`、`t9` | 伤口遮罩 `$woundcutouttexture` 与烧灼颜色 `$burndetailtexture` |
| `b0`、`b1`、`b3` | 模型和材质常量、顶点阶段的骨骼或刚体实例矩阵、相机与雾。保留现有布局 |

## 模型 PBR 选择与绑定

### 独立 DDS 输入的目标

[3.1A 与 3.1C](roadmap.md#材质接入顺序)复用纹理管理器和已有 PBR 绘制接口。[纹理管理器](../src/materialsystem/texturemanager.cpp)接收已选择的 DDS，交给 CTexture 上传各级压缩块。[DX11 纹理映射](../src/materialsystem/shaderapidx11/dx11_texture.cpp)按通道区分 BC7 sRGB 主色和线性数据。[共用解码](../src/materialsystem/shaderapidx11/pbr_channels.hlsli)保留 RGB 法线与 ORM，BC5 法线重建正 Z，BC4 粗糙度与 ORM 复用同一槽位。

新增 DDS 入口先支持普通二维 BC4、BC5、BC7，按[通道语义](pbr-materials.md#独立增强包格式)选择视图和解码。保留各级压缩块，分开验证文件内容、驻留 mip 与着色结果。纹理对象的缓存、重载、释放沿用现有生命周期。下文槽位表描述当前实现，新增编码不得改变旧材质含义。

### 选择时机和所有权

[独立成品匹配](pbr-materials.md#选择与回退)从原始字段区分未声明和作者显式关闭。校验通过的成品复用同一套纹理绑定，绘制阶段不接收作者、包名或订阅编号。

1. 在 `VertexLitGeneric` 的共享参数表末尾声明增强字段，保留旧参数编号。先处理有效版本，再读取增强贴图名称。DX9、开关关闭或显式版本为 0 时不调用增强资源的查找和加载。版本未知时保留当前材质的旧路径。
2. 模型路径只为原生声明或独立包校验通过的不透明、普通 UV0 道具启用增强。检查代理、动画帧、特殊 UV、透明和裁剪状态。已有特殊通道、感染者、角色、手臂及不符合条件的绘制仍走原路径。若同一材质被不同网格共用，材质加载时只确定资源可用性，提交时另查当前网格和通道是否适用。刚体实例可复用同一组输入。
3. 在材质初始化阶段加载并验证声明过的纹理。引擎现有材质变量持有 `ITexture` 引用，设备纹理由 ShaderAPI 记录持有。将选择结果、可选项位图和标量随材质实例保存。`UISubmitModel` 只传递本次绘制借用的资源及常量，禁止长期缓存裸 `DX11::Texture*`、设备视图或可能回收复用的整数句柄。
4. `Uncache` 时撤销选择并释放增强引用。`Refresh`、`RefreshPreservingMaterialVars`、挂载变化后的材质重载和开关变化均需重建选择。保留变量刷新时也要处理旧的纹理引用。`ReloadTextures` 或设备重建后重新解析有效视图。`GetChangeID()` 仅反映变量变更，不能替代卸载和设备生命周期通知。
5. 禁止在 `DrawModel` 或逐帧提交时解析 VMT、扫描文件、生成贴图、推断材质、重复尝试加载失败资源或写入游戏目录。启动开关由各模块首次读取后保持，改变开关需重启。选择状态仅属于本地渲染，不改变存档、网络、MDL 或 VTF 格式。

### 模型输入布局

以下槽位适用于[模型 PBR 变体](../src/materialsystem/shaderapidx11/pbr.hlsli)。[单层世界变体](../src/materialsystem/shaderapidx11/world.hlsl)共用这些 PBR 槽位，并保留 t1/s1 光照贴图与 t6/s6 手电。世界法线基由 UV 导数重建，t12 优先使用显式 `$pbrprobe`，缺省时使用材质已加载的环境图。

| 输入 | 绑定与校验 |
| --- | --- |
| `$pbrversion` | 整数 1，仅控制加载选择。缺省或 0 沿用旧材质 |
| `$pbrbasecolor` | 必填，`t0/s0`，使用 sRGB 视图，硬件解码后在线性空间着色。旧基础色引用仍保留 |
| `$pbrnormal` | 可选，`t7/s7`，线性 RGB 或 BC5 XY 切线空间法线。按模型切线和手性解码归一化，省略时采用几何法线 |
| `$pbrroughnessmap` | 可选，`t11/s11`，与 ORM 互斥。读取线性 BC4 的 R，遮蔽为 1，金属度取标量 |
| `$pbrorm` | 可选，`t11/s11`，线性 RGB 分别表示环境遮蔽、感知粗糙度和金属度。存在时忽略两个标量 |
| `$pbrroughness`、`$pbrmetallic` | 无 ORM 时按 `[0,1]` 校验，缺省为 `0.5` 和 `0`，环境遮蔽为 `1` |
| `t12/s12`、`t13/s13` | 局部环境立方图和 BRDF 积分表。原立方图 mip 仅近似粗糙反射，尚未采用离线 GGX 预过滤 |
| `PS b2` | 单个 16 字节常量块。依次为 `float roughness`、`float metallic`、`uint flags`、`float envScale`。位 0 表示法线有效，位 1 表示 ORM 有效，位 2 表示启用 IBL。与材质加载阶段的纹理掩码分开 |

ORM 与法线通过 `PrepareLinear`、`BindLinear` 使用线性视图。线性数据在线性视图中完成过滤，采样后再反推编码会改变插值结果。所需视图不可用时回到当前材质的旧路径。不能修改共用贴图的全局采样语义。

单层世界 LightmappedGeneric 在 PS t15/s15 绑定 mode 0 的 $detail 线性视图，0.5 为中性。用缩放后的主色 UV 乘 $detailscale，按 $detailblendfactor 在单位值和两倍细节颜色乘 $detailtint 之间插值。只调制主色，保留法线、ORM 和光照贴图坐标。-dx11tracetexture 指定材质名时，首次匹配输出 DX11_DETAIL。

### 诊断和验收

- 对显式请求但回退的材质，记录最终材质名、字段和原因。按材质实例、加载代次和原因去重。区分版本、类型、参数范围、缺图、错误纹理、资源视图和着色器不可用。没有增强声明的旧材质不逐件打印。
- 分开统计已声明、资源有效、实际绘制、回退的材质数量。启用 PBR 后直接光与 IBL 使用新响应，避免再叠加旧 Phong。手电附加通道只增加该光源的贡献。关闭后恢复旧资源和旧绘制，不切换到 DX9。
- 用同镜头、同曝光的金属与非金属样例验证 ORM 和标量，再测试缺图、未知版本、代理、共用纹理、禁用增强包、重载和设备重建。检查普通旧 Mod 在增强关闭或既无声明又无匹配成品时的专用资源查找次数均为零。阶段 5 再按[性能方案](performance.md)报告显存和 GPU 耗时。
