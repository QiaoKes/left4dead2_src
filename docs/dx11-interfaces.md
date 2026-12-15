# 冻结 DX9 接口与调用链

参照 `snapshot/dx11-foundation-20261215`（`491f7e1a7492f640fcde473b502b622b7d778cad`）。下列行号指冻结树，使用 `git show 491f7e1:src/materialsystem/shaderapidx9/shaderapidx8.cpp` 等命令复查。仅静态审计。表内右栏是原生后端必须承接的行为与待验项目，尚无双端等价证据。公共文件相对 `src/materialsystem/`，DX9 文件相对其 `shaderapidx9/` 子目录。

## 后端分层映射

当前原生后端按三层实现。

| 层 | 所有者 | 职责 |
| --- | --- | --- |
| ABI 外观 | `NativeShaderDevice`、`NativeShaderAPI` | 保持 `IShaderDevice`、`IShaderAPI` 独立虚表和工厂版本，不保存材质业务状态 |
| Source 语义 | `SourceRenderContext` | 保存纹理句柄、RenderTarget、快照、动态常量、顶点流、索引流、状态失效和 Pass 顺序，复现 DX9 可观察行为 |
| D3D11 后端 | `D3D11Backend`、`TextureStore` | 管理设备、资源、视图、状态对象、Shader、常量缓冲和提交，不按材质名称另建绘制路径 |

`TextureStore` 是 D3D11 资源管理器。创建标志、修改句柄、采样槽和 RenderTarget 的 Source 语义由 `SourceRenderContext` 解释，再调用资源层。[NativeDeviceFacade](../src/materialsystem/shaderapidx11/native_device_base.h) 与 `NativeDeviceBase` 分别承接设备和 ShaderAPI 虚表。设备外观转交生命周期调用，过渡期模式管理仍在 API 基类内，设备状态和语义上下文共用 `NativeBackend`。两者仍为抽象类。

第一条实现闭环为 `UnlitGeneric`。设备、普通纹理、默认目标、快照、动态常量、网格、第二个材质、Present 和退出必须从同一调用链完成。接口表中的其他入口按实际调用覆盖逐项接入，缺失能力保持可诊断失败。

## 2.1 实现映射

- [设备管理](../src/materialsystem/shaderapidx11/native_factory.cpp)承接适配器、显示模式、首个匹配显卡的级别覆盖和原版视频推荐。复用冻结版 Windows x64 的 `shaderapidx9/wmi.cpp` 与 `videocfg`。两端编译同一份 [CHardwareConfig](../src/materialsystem/shaderapidx9/hardwareconfig.cpp)，原生端独立提供设备和 ShaderUtil。[设备基类](../src/materialsystem/shaderapidx11/native_device_base.h)以 [ResourceLifecycle](../src/materialsystem/shaderapidx11/native_lifecycle.h)管理嵌套计数、排队中的释放和已完成标记。只让持有设备的主线程执行回调。外线程沿用 ShaderUtil 的事件队列。以独立虚表发布 [ShaderApi029 与 ShaderDevice001](../src/materialsystem/shaderapidx11/native_api.cpp)，另由 [ShaderShadow010](../src/materialsystem/shaderapidx11/native_shadow.cpp) 记录静态状态。
- [硬件分级](../src/materialsystem/shaderapidx11/native_profile.cpp)按冻结 `shaderdevicedx8.cpp:601–1185` 映射厂商、格式、HDR、雾、裁剪、GL 模拟和命令行。[配置覆盖](../src/materialsystem/shaderapidx11/native_support.cpp)先按首个匹配设备定级，按等级、显卡、全范围厂商例外依次应用，再由 `-shader` 覆盖。首次计数缓存所有卡，选卡时重算。Windows 的 `SetupHardwareCaps` 保留首选等级，模式请求单独限幅和取档。[分级用例](../tests/render/native_profile_tests.cpp)的验证记录见[进度页](progress.md#开发记录)。
- 探测与创建设备共用同一组 DXGI 适配器，管理器关闭时清除。FL11 的纹理尺寸、图元数、SM3 指令槽、Gamma 校准、NVIDIA ATOC、NV_NULL 和 ATI Fetch4 目前含推定值。须按同卡同驱动对照冻结版输出，尤其检查 `ctexture.cpp` 的 mip 选择、阴影和雾，不能据此认定 1:1。
- [设备资源](../src/materialsystem/shaderapidx11/native_device.cpp)负责 FL 11_0 以上硬件、即时上下文、交换链、线性和 sRGB 后备视图、深度、缩放与 Present。设备入口由 `D3D11Backend` 所有，ABI 外观只转发已经确定的 Source 语义。独占全屏通过 DXGI 选择输出、设模式和刷新率。Gamma 以能保存并恢复原始曲线为前提。多重采样交换链尚未接入，请求大于 1 时明确拒绝。自动选屏与反复切模式尚待对照。
- [帧同步](../src/materialsystem/shaderapidx11/native_sync.cpp)对照冻结版 `shaderapidx8.cpp:4388–4481`。双槽均以 End 初始化，首轮等 0、1 再提交 1，随后交替。普通等待每槽 200 ms，排空每槽 2 秒。保留原开关，API 外观的 ForceHardwareSync 承接材质系统显式同步点，Present 不推进查询。强制纹理路径通过 CPU 映射与 GPU 复制同一像素建立依赖，映射前调用 SetDefaultState。与性能时间戳互不共用查询。
- [设模式](../src/materialsystem/shaderapidx11/native_factory.cpp)的两个入口共用 ModeTransition。首次启动失败仍按首次处理，已完成完整释放则跨失败保留待恢复状态。成功后只恢复一次。游戏从冻结版 `cmaterialsystem.cpp:1419` 调用 `shaderapidx8.cpp:2662`，以活动 D3D 设备决定是否释放恢复。管理器 `shaderdevicedx8.cpp:1375` 看全局设备接口，SetAdapter 已可设置该指针。释放回调完成前保留原句柄表，恢复前先发布可下载的新设备与默认目标。缩放前按新尺寸更新 WIN32WIDE、WIN32HIDEF 和 WIN32LODEF，模式回调仍查询旧后备缓冲尺寸。完整释放后才调整交换链，成功后恢复默认目标、同步对象、网格和材质。部分释放只让材质系统清 RT 等资源，不清空托管纹理。
- [挂起和重建](../src/materialsystem/shaderapidx11/native_lifecycle.h)合并最小化、其他程序初始化与设备移除。主线程在呈现后检查，队列线程在呈现前检查。普通恢复保留托管策略，实际移除必须完整释放。[私有补释放入口](../src/materialsystem/cmaterialsystem.cpp)仅在已部分释放后又丢设备时经 ShaderFactory 查询，补清其余纹理与光照页，沿用原恢复标志。未修改 IShaderUtil 虚表或 CMaterialSystem 数据布局。窗口消息接收、失活时删除纹理、实机最小化与重建仍待验。
- [纹理层](../src/materialsystem/shaderapidx11/native_textures.cpp)的 Create、Upload、Bind、SetTarget、Destroy 对应下表创建、修改、采样、增量切目标和删除。该层只管理 D3D11 资源、视图和实际绑定，Source 侧的句柄选择、Pass 顺序和状态失效由 `SourceRenderContext` 负责。仅槽零改深度，其他槽的后备缓冲标记解除该槽。读取真实 VS/PS/OM 绑定。`TargetBindings` 收集连续换槽，在 `CommitTargets` 一次性检验并提交。`_rt_ShadowDummy` 的 NV_NULL 仅保留逻辑尺寸和颜色位置，可搭配较大独立深度。备用 ARGB8888、RGB565 按冻结版选择 BGRA8888、BGR565。较小的自建单采样颜色目标可共享较大 DSV，各槽在左上逻辑区域读写，临时颜色面按尺寸和视图格式复用，切出时写回 mip 0。绑定、上传与双向复制均检查逻辑目标。`CurrentTargets` 核对实际 OM，`UnbindTargets` 在缩放前回写。共享深度清除受逻辑目标范围限制。[WARP 用例](../tests/render/native_texture_tests.cpp)的验证记录见[进度页](progress.md#开发记录)。
- `TextureFormats::Nearest` 对应冻结版普通与 RT 查询，`CreateFromSource` 保留创建标志 `TEXTURE_CREATE_UNFILTERABLE_OK` 直接作过滤参数的规则，另查实际视图和资源维度。`RequestedFormat` 保留原请求，`Describe` 记录锁区与上传使用的格式。无原生三字节 BGR 时按候选顺序选 BGRX。I8 和 IA88 以复制亮度的 RGBA 存储，A8 保留单通道，BGRX5551 采样强制不透明。UVLX、RAWZ、打包颜色的 sRGB 采样、向亮度与 BGRX5551 的 RT 回拷仍需对照。
- `TexImage2D`、`TexSubImage2D` 的上传数据以源格式和字节行距解释，写入实际资源格式。常用字节、打包颜色和 UV 格式复用冻结版 bitmap 的逐行转换，含蓝幕透明色和 4444 展开。体纹理 BGRX 的物理 Alpha 固定为 1。同格式 BC 和浮点沿用原始上传，两个 DXT1 名称按相同 8 字节块处理。RGBA16 整数转半浮点除以 65536，反向乘 4096 并限幅，沿用冻结版非对称换算。半浮点转 RGBA32F 按行处理。RGB32F 源及跨压缩格式待核对。
- `ClearBuffers` 在正式 API 通过抑制检查、提交状态并按模板启用位筛选掩码后，传入 `BufferClear`。颜色逐槽写线性视图，深度按反向开关取 0 或 1，模板独立清零。`ClearStencilBufferRectangle` 使用已生效视口和裁剪，不额外提交。[`ClearBuffersObeyStencilEx`](../src/materialsystem/shaderapidx11/native_output.cpp) 保留材质系统绘制，临时关闭用户裁剪面。读取主颜色表面时按矩形和行距转换，常规多采样先解析。
- `CopyRenderTargetToTextureEx` 和 `CopyTextureToRenderTargetEx` 由 [双向复制](../src/materialsystem/shaderapidx11/native_blit.cpp)承接。读取实际 OM 颜色槽 0–3 和纹理 mip 0，两端空矩形分别取整面。调用者保留原有 Flush 顺序。`_rt_FullFrameDepth` 从颜色 Alpha 取得深度，PC 不将槽 -1 解释为深度复制。暂不处理多采样写入、数组、非零目标 mip 和同资源复制。
- 除 Connect 的五个版本，`engine/gl_shader.cpp::Shader_ConnectOtherMatSysInterfaces` 还要求 `DebugTextureInfo001`。DX9 在 `shaderapidx8.cpp:1983` 导出，[原生导出](../src/materialsystem/shaderapidx11/native_debug.cpp)按实际像素槽变化记录绑定及逻辑纹理字节数。沿用 `shaderapidx8.cpp:4712,4721` 的两次 picmip 1 累加。统计不等同于驱动分配量。

## 工厂、材质与静态状态

| 文件与入口 | 调用方、输入及读写结果 | DX11 对应职责与缺口 |
| --- | --- | --- |
| `cmaterialsystem.cpp:688` `CMaterialSystem::Connect`，`shaderdevicedx8.cpp:1375` `CShaderDeviceMgrDx8::SetMode` | 连接时按顺序查询 `IShaderDeviceMgr`、硬件配置、`IShaderAPI`、`IShaderDevice`、`IShaderShadow`。硬件配置按 `IHardwareConfigInternal` 使用。缺任一即告警并失败。`RestoreShaderObjects` 可从新工厂重取 API、设备、Shadow | 2.1 工厂必须在设模式前提供真实接口，未齐时阻断连接并定位缺项。核对版本、虚表、模式切换与重取，不能用空后端冒充 |
| `hardwareconfig.cpp:326,745` `CHardwareConfig::SetupHardwareCaps/GetDXSupportLevel` | 模式请求与实际能力决定材质分级，影响 Shader 选择、HDR、采样器和快照 | 2.1 独立核对原版能力分级与物理设备能力。FL 11_0 不能直接用作材质 DX 等级 |
| `cmaterial.cpp:2310,1769,1685` `CMaterial::Precache/RecomputeStateSnapshots/InitializeStateSnapshots` | 初始化 Shader 实例，存在队列时延迟重算。已预缓存才清理旧状态并重建。失败清有效位并由重算入口执行 `SetupErrorShader`。清理过程中不能提前让主线程看到无效排序状态 | 共享此链。2.2 核对重载前后快照、贴花排序及上下文释放，区分材质自身失败和后端未实现 |
| `shadersystem.cpp:1357,1102` `CShaderSystem::InitRenderState/InitStateSnapshots` | 保存并按调制组合设置手电、编辑器、固定烘焙及 GBuffer 标志，过滤不支持的组合，向 `IShader::DrawElements` 传 Shadow、空动态 API 和无压缩，完成后恢复标志。基础组合零 Pass 会失败 | 共享组合枚举和跳过条件。2.2 Shadow 记录每个有效 Pass。按配置比较标志恢复、Pass 数与顺序 |
| `shaderlib/baseshader.cpp:224` `CBaseShader::Draw` → `shadersystem.cpp:1545` `CShaderSystem::TakeSnapshot` → `shaderapidx8.cpp:3486` `CShaderAPIDx8::TakeSnapshot` → `transitiontable.cpp:1308` `CTransitionTable::TakeSnapshot` | 静态分支在 DX 等级 ≥92 时启用槽 15 及 sRGB 读取。聚合 Shadow 后按状态及 Shader 状态确定快照 ID，按调制和 Pass 追加 | 2.2 不可变快照须保留程序、静态组合、声明和全部静态状态。比较相同状态不同程序、同程序不同写掩码与重建后失效 |
| `shadersystem.cpp:1287` `ComputeVertexFormatFromSnapshot` → `shaderapidx8.cpp:5430,5510` `ComputeVertexUsage/ComputeVertexFormat` | 合并基础和适用的手电、编辑器快照。在 PC 分别生成使用标志与实际格式，其余调制用法应为子集。材质还从快照推导渲染标志 | 2.2 在材质创建时发布，核对颜色流、UV 维数、骨骼、压缩与贴花。不能等到锁网格时补声明 |

## 绘制与命令

- [矩阵与裁剪](../src/materialsystem/shaderapidx11/native_matrix_api.cpp)和[动态命令](../src/materialsystem/shaderapidx11/native_commands.cpp)在提交前填入原寄存器。[批次绘制](../src/materialsystem/shaderapidx11/native_draw.cpp)先调用一次原材质，再在每个 Pass 内依次处理所有实例。原布局数据由[静态网格](../src/materialsystem/shaderapidx11/native_static_mesh.cpp)、[动态网格](../src/materialsystem/shaderapidx11/native_dynamic_mesh.cpp)与[独立 VB/IB](../src/materialsystem/shaderapidx11/native_stream.cpp)提供。
- [管线](../src/materialsystem/shaderapidx11/native_pipeline.cpp)按快照和当前覆盖状态生成深度模板、混合、光栅和采样器描述。模板参考值按实例传递。深度偏移分别按 D16 和 D24 换算。[遮挡查询](../src/materialsystem/shaderapidx11/native_queries.cpp)区分尚未返回、结果和设备错误，释放设备时清理未结束查询。

| 文件与入口 | 调用方、输入及读写结果 | DX11 对应职责与缺口 |
| --- | --- | --- |
| `meshdx8.cpp:2341,3757,4215` `CBaseMeshDX8::DrawMesh`、静态和动态 `DrawInternal` → `shaderapidx8.cpp:4209` `CShaderAPIDx8::DrawMesh` | 尊重抑制渲染。暂存网格、实例、编译光照与初始模板，清光照及局部 cubemap 标记，设置声明。首实例 Alpha 决定整批调制，提交动态状态后调用当前材质。结束恢复被改模板并清借用指针 | 2.2 统一绘制上下文，核对压缩、附加流、模板恢复与连续两件材质。批内 Alpha 调制类别须一致 |
| `cmaterial.cpp:3033` `CMaterial::DrawMesh` → `shadersystem.cpp:1429` `CShaderSystem::DrawElements` | 无 Shader 告警，`NO_DRAW` 不绘制。失效延迟常量，合并 Shader 与实例调制，零 Pass 直接返回。保留调试替代分支。正常路径恢复默认态、处理平面着色、准备首 Pass，以材质变更号异或调试签名更新上下文，向标准 Shader 传动态 API 和实例数据 | 共享原调用。2.2～2.3 比较调制、变更号、调试覆盖与深度等值强制状态。不能在后端另按材质名派发 |
| `shaderapidx8.cpp:10711,10731` `BeginPass/RenderPass`，`shadersystem.cpp:1569` `DrawSnapshot` | `BeginPass` 记当前快照并通知网格。动态 `CBaseShader::Draw` 转到 `DrawSnapshot`，仅实际绘制时调用 `RenderPass`，后者应用快照、提交每 Pass 状态、分派网格或 VB/IB、重置当前 ID。即使 `Draw(false)` 也失效延迟常量并推进至下一 Pass | 2.2 核对跳过首 Pass、末 Pass、多 Pass 继承和临时网格。失活状态与合法跳绘必须和缺失能力分开诊断 |
| `shaderapidx8.cpp:6926,7200,7921` `ExecuteCommandBuffer/ExecuteInstanceCommandBuffer/InvalidateDelayedShaderConstants` | 标准助手发出 `CBCMD_*`。`JUMP` 改变指令位置，`JSR` 执行子串后继续，`END` 返回。常量、纹理、雾、Shader 索引依序生效，实例命令在提交前执行 | 2.2 核对 x64 指针宽度、嵌套命令、VS/PS 各寄存器类型、重叠写与跨 Pass 失效。未知命令明确失败 |
| `meshdx8.cpp:3863` `CMeshDX8::RenderPass` | 校验输入格式，普通网格执行实例 0 命令且不强制重设。跳过空段，点和实例四边形走 `DrawPrimitive`，普通索引段走 `DrawIndexedPrimitive`。`m_FirstIndex` 是顶点基址，`pPrim->m_FirstIndex` 才是首索引 | 2.2～2.3 核对图元换算、最小顶点、基址、非零首索引及多个分段。临时网格另见 `CTempMeshDX8::BeginPass/RenderPass` |
| `shaderapidx8.cpp:4284` `DrawWithVertexAndIndexBuffers` → `meshdx8.cpp:6549` `CMeshMgr::RenderPassWithVertexAndIndexBuffers` | 独立 VB/IB 路径按当前格式设置声明，有材质时使用材质 Alpha 走同一材质链，无材质时直接进入缓冲提交。存在实例批则转 `RenderPassForInstances` | 2.2 保留原入口语义和共享提交状态，核对 `DrawBatch`、空材质与实例批的区别 |
| `cmatqueuedrendercontext.cpp:2286` `CMatQueuedRenderContext::DrawInstances/DeferredDrawInstances` → `shaderapidx8.cpp:6919` `DrawInstances` → `meshdx8.cpp:5470,6444` `CMeshMgr::DrawInstances/RenderPassForInstances` | 非渲染数据先复制实例数组，骨骼、光照、重映射、模板等指向的数据需存活至消费。延迟执行时动态 IB 缺失或起点为负则返回，否则只为动态 IB 实例修正索引偏移。零实例返回。批次以空网格进入 `DrawMesh`，每 Pass 逐实例按字节绑定顶点流、按索引偏移绘制，强制执行实例命令 | 2.2 比较排队和直接路径，记录每 Pass 的实例顺序、颜色流、动态 IB、骨骼和模板。跨实例不可仅按纹理句柄去重 |

## 纹理与释放

`ctexture.cpp:1480` 对未标单副本的过程纹理申请六份存储。`TextureStore::Modify` 只标记，`UploadModified` 和 `LockModified` 在检查 mip 后消费标记，解绑旧副本的 VS 与 PS 视图。`cmatlightmaps.cpp:679,2007` 既锁整页也锁局部。`Lock` 读回所选面及 mip 的矩形，按紧凑行距交给 `CPixelWriter`，`Unlock` 只回写此矩形。拒绝超出 16 位行距的锁。重置丢弃在途写入，多副本 RT 和深度尚未接入。

`ctexture.cpp:3634` 在每个 mip 内逐 Z 调用 `TexImage2D`，`texturedx8.cpp:814` 的 `BlitVolumeBits` 仅写该切片。原生 `TextureStore::Upload` 用 3D box 表示局部更新，只有覆盖整个 mip 时才传空 box。`ccolorcorrection.cpp:149` 的 32³ BGRX8888 体纹理按原输入顺序上传，使用 RGBA 存储并令 X 采样为 1。保留 BGRA 的 Alpha。跨格式 `ShaderUtil::ConvertImageFormat`、压缩体纹理和正式 ShaderAPI 仍待接入。

| 文件与入口 | 调用方、输入及读写结果 | DX11 对应职责与缺口 |
| --- | --- | --- |
| `shaderapidx8.cpp:8328,8475,9350` `CreateDepthTexture/CreateTexture/ModifyTexture`，`8190,8214,9035` `BindTexture/BindVertexTexture/SetRenderTargetEx` | 纹理上传与更新使用选中的修改句柄，采样按像素或顶点槽绑定，RT 按目标编号、颜色与深度句柄切换 | 2.1 对照尺寸、格式、面、mip、sRGB、深度与默认目标。验证采样→写入→同句柄重绑及子矩形复制，防止缓存保留已解除的视图 |
| `shaderapidx8.cpp:8820,8790,8706` `DeleteTexture/UnbindTexture/DeleteD3DTexture` | 已解除分配的槽直接返回。先解绑所有匹配的像素及顶点采样槽，再销毁资源并清分配标志，槽可复用 | 2.1 同步清理视图、绑定记录和实际资源。核对重复删除、槽复用、换图后旧命令及重新上传 |
| `shaderdevicedx8.cpp:2550` `CShaderDeviceDx8::ReleaseResources` → `cmaterialsystem.cpp:1531` `ReleaseShaderObjects` → `shaderapidx8.cpp:4957` `ReleaseShaderObjects` | 非设备所有线程或非主线程转交线程事件。第一次释放进入同步流程。材质系统 Flush、通知上下文，按变更标志处理查询、纹理、标准纹理、光照页和回调，再释放网格缓冲及 API 资源 | 2.1 对照设备所有权、重复释放、仅格式变化、受管资源释放与恢复。缩放前解除后台缓冲全部引用，退出时不残留上下文引用 |

## 预览接口的七处共享查询

以下均指冻结树中的 `SHADER_PREVIEW_VERSION`。DX9 不提供此接口。新后端移除预览专属条件后，仍需验证由此重新启用的路径。

| `src/` 下调用点 | 预览行为 | 原生对照 |
| --- | --- | --- |
| `materialsystem/cmaterialsystem.cpp:982` `CMaterialSystem::Init` | 强制 `m_bThreadingNotAvailable` | 恢复原线程选择条件，核对队列资源寿命和即时上下文所有权。删除条件不保证一定启用多线程 |
| `materialsystem/cmaterial.cpp:2959` `CMaterial::IsSpriteCard` | 强制 SpriteCard 返回假，走 CPU 展开 | 按有效状态和标志返回，覆盖打包顶点布局及粒子变体 |
| `materialsystem/shadersystem.cpp:1390` `InitRenderState` | 格式与使用均为零时，按 `DecalModulate` 或 `_dx9` 名称补位置、颜色和二维 UV | 从真实快照得到声明。`engine/r_decal.cpp:2393,2709` 和 `engine/disp_interface.cpp:948` 在请求网格前就会跳过零格式，需分别观察 BSP 和位移面 |
| `vguimatsurface/matsystemsurface.cpp:770` `CMatSystemSurface::StartDrawing` | Windows 默认偏移从 0.5 改成 0，随后允许命令行覆盖 | 保留显式 X/Y 覆盖，以像素中心、裁剪、字形边界核对，必要转换只做一次 |
| `engine/sys_getmodes.cpp:571` `CVideoMode_Common::CreateGameWindow` | 设模式后提前返回，跳过启动视频等后续逻辑 | 保留正常启动绘制顺序和原命令行条件 |
| `engine/sys_getmodes.cpp:1263` `CVideoMode_Common::AdjustWindow` | 带边框窗口附加可调整尺寸和最大化样式 | 核对 DX9 窗口样式、全屏和无边框切换 |
| `engine/sys_dll2.cpp:1287` `CEngineAPI::RunListenServer` | 特定参数转到 `RunMaterialPreview` | 移除私有预览分支，正常客户端走原循环。离屏验证独立迁移 |

## 容量边界

冻结的 `shaderapiempty/shaderapiempty.cpp:1009,2550` 对直接路径固定报告 32,768 顶点和索引，动态 VB 字节数却为零。旧预览继承此行为并限制线程，不能据此宣称排队崩溃已复现。`src/studiorender/r_studiodraw.cpp:2261` 直接比较模型组顶点数与动态容量，`src/engine/r_decal.cpp:2428,2677` 还会按材质容量的四分之一限制贴花批量。

- `src/public/materialsystem/imesh.h:60` 和 `shaderapidx8.cpp:6657` 规定常态动态 VB 为 1,572,864 字节，`DestroyVertexBuffers(true)` 关图后改为 393,216 字节，传假恢复。动态索引预算为 32,768 个 `uint16`。
- `meshdx8.cpp:5914` 的 `CMeshMgr::GetMaxToRender` 对空网格返回零顶点和动态 IB 容量，静态网格两项均为 65,535。动态网格缺 VB 时两项为零。常规顶点上限取字节预算除以实际步长并限制到 65,535，索引取实际 IB 容量，缺 IB 为零。询问到下一次刷新为止的余量时，顶点和索引各自用剩余值，耗尽的一项回到满额。
- `meshdx8.cpp:5969` 的 `GetMaxVerticesToRender` 先去掉材质的压缩标志再计算步长，零格式告警并返回 65,535。`GetMaxIndicesToRender` 返回 `INDEX_BUFFER_SIZE`。这两个查询与给定网格的剩余容量不能混用。
- `cmatqueuedrendercontext.cpp:1794` 的 `GetMaxToRender` 不支持询问刷新余量。常规路径读取当前 VB 字节数和排队网格步长，顶点同样限制到 65,535，索引按字节数除以 `sizeof(uint16)`。`MS_NO_DYNAMIC_BUFFER_COPY` 条件下另取块大小。恢复验证时分别比较上限前一项、上限、超一项，跨越 32,768 和 65,535，覆盖压缩、非零偏移、关图缩容、重建及队列消费。
