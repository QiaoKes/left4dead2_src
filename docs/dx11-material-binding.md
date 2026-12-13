# DX11 模型材质绑定

本文是[并行计划第 2 轮 2-A](dx11-parallel.md)的接口设计。旧路径已存在。增强字段、资源视图、开关、PBR 着色器和验收样例属于第 3 轮，尚未实现。资源作者使用的格式以 [PBR 材质规范 v1](pbr-materials.md) 为准。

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

## 第 3 轮设计

### 选择时机和所有权

1. 在 `VertexLitGeneric` 的共享参数表末尾声明六个字段，保留旧参数编号。先处理有效版本，再读取增强贴图名称。DX9、开关关闭、版本缺省或为 0 时不调用增强资源的查找和加载。版本未知时保留当前材质的旧路径。
2. 只为显式声明 v1 的不透明、普通 UV0 道具启用增强。检查代理、动画帧、特殊 UV、透明和裁剪状态。已有特殊通道、感染者、角色、手臂及不符合条件的绘制仍走原路径。若同一材质被不同网格共用，材质加载时只确定资源可用性，提交时另查当前网格和通道是否适用。刚体实例可复用同一组输入。
3. 在材质初始化阶段加载并验证声明过的纹理。引擎现有材质变量持有 `ITexture` 引用，设备纹理由 ShaderAPI 记录持有。将选择结果、可选项位图和标量随材质实例保存。`UISubmitModel` 只传递本次绘制借用的资源及常量，禁止长期缓存裸 `DX11::Texture*`、设备视图或可能回收复用的整数句柄。
4. `Uncache` 时撤销选择并释放增强引用。`Refresh`、`RefreshPreservingMaterialVars`、挂载变化后的材质重载和开关变化均需重建选择。保留变量刷新时也要处理旧的纹理引用。`ReloadTextures` 或设备重建后重新解析有效视图。`GetChangeID()` 仅反映变量变更，不能替代卸载和设备生命周期通知。
5. 禁止在 `DrawModel` 或逐帧提交时解析 VMT、扫描文件、生成贴图、推断材质、重复尝试加载失败资源或写入游戏目录。开关切换通过显式材质刷新完成。选择状态仅属于本地渲染，不改变存档、网络、MDL 或 VTF 格式。

### 输入布局提案

以下槽位仅适用于模型 PBR 变体，须由主代理在第 3 轮接线前确认。世界着色器可以独立复用相同槽号。

| 输入 | 绑定与校验 |
| --- | --- |
| `$pbrversion` | 整数 1，仅控制加载选择。缺省或 0 沿用旧材质 |
| `$pbrbasecolor` | 必填，`t0/s0`，使用 sRGB 视图，硬件解码后在线性空间着色。旧基础色引用仍保留 |
| `$pbrnormal` | 可选，`t7/s7`，线性 RGB 切线空间法线。按模型切线和手性解码归一化，省略时采用几何法线 |
| `$pbrorm` | 可选，`t11/s11`，线性 RGB 分别表示环境遮蔽、感知粗糙度和金属度。存在时忽略两个标量 |
| `$pbrroughness`、`$pbrmetallic` | 无 ORM 时按 `[0,1]` 校验，缺省为 `0.5` 和 `0`，环境遮蔽为 `1` |
| `PS b2` | 单个 16 字节常量块。按顺序为 `float roughness`、`float metallic`、`uint flags`、`uint reserved`。位 0 表示法线有效，位 1 表示 ORM 有效，其余清零。没有对应位就不采样旧槽内容 |

`UIWriteTexture` 的现有颜色视图不能直接用来采样 ORM。对支持两种解释的格式，设计为同一份 typeless 纹理分别建立 sRGB 和线性 SRV，按用途绑定。线性数据要在线性视图中完成过滤，采样后再反推编码会改变插值结果。资源不支持所需视图或通道时，将该材质标为不可用。不能修改共用贴图的全局采样语义。IBL 资源及占用槽位由第 3 轮统一分配。

### 诊断和验收

- 对显式请求但回退的材质，记录最终材质名、字段和原因。按材质实例、加载代次和原因去重。区分版本、类型、参数范围、缺图、错误纹理、资源视图和着色器不可用。没有增强声明的旧材质不逐件打印。
- 分开统计已声明、资源有效、实际绘制、回退的材质数量。启用 PBR 后直接光与 IBL 使用新响应，避免再叠加旧 Phong。手电附加通道只增加该光源的贡献。关闭后恢复旧资源和旧绘制，不切换到 DX9。
- 用同镜头、同曝光的金属与非金属样例验证 ORM 和标量，再测试缺图、未知版本、代理、共用纹理、禁用增强包、重载和设备重建。检查普通旧 Mod 在增强关闭及无声明两种情形下的专用资源查找次数均为零。按[性能方案](performance.md)单独报告显存和 GPU 耗时。
