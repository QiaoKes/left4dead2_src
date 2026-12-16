# DX11 依赖清单

审计基准为 `snapshot/dx11-foundation-20261215`（`491f7e1`）。下表路径以该提交为准，可用 `git show 491f7e1:路径` 追溯。表中删除和替换只针对该快照的旧实现。现行后端见[接口映射](dx11-interfaces.md#后端分层映射)。

| 分类 | 依赖和处置 | 保持的行为和复核方法 |
| --- | --- | --- |
| 后端专属 | 删除 `shaderapidx11.cpp` 对 `shaderapiempty.cpp` 的包含、空 Shadow 和手工分派，替换同目录 Xmake 与工厂 | `CMaterialSystem::Connect` 在 SetMode 前查询五个版本。缺一即失败，禁止用空对象绕过。对照 `tests/runtime/runtime_tests.cpp` 的全部版本和系统 DLL 来源 |
| 后端专属 | 删除 `scene_*.inl`、`ui_*.inl`、`environment*.inl`、`post_api.inl` 和 `dx11_{model,world,unlit,post,shader,mesh,texture,backend,projector,order}.*` | 由真实快照、命令、纹理和网格取代，保留引擎视图顺序诊断。核对跨 Pass 深度、模板、复制与换图，禁止按 VMT 名推断 |
| 后端专属 | 删除旧 `shaderbuild.lua`、全部私有 HLSL/HLSLI 与生成头依赖 | 2.1 新增独立的 [dx11.blit](../src/materialsystem/shaderapidx11/xmake.lua) 离线规则，仅处理资源复制。2.3 起从标准材质选择生成离线 SM5 表，核对静动态索引。旧 build 目录无证明力 |
| 共享 | 删除 `ishaderpreview.h`、`sys_dll2.cpp` 的预览循环以及 `sys_getmodes.cpp` 的跳过视频与窗口样式特例 | 普通启动、窗口和视频沿用冻结 DX9。对照正常启动、跳过视频选项与切换窗口。旧预览截图改由同机位双端捕获 |
| 共享 | 删除 `cmaterialsystem.cpp` 强制单线程、`cmaterial.cpp` 强制 CPU SpriteCard、`spritecard.cpp` 按 DLL 探测深度能力 | 复核同步与排队两路、压缩流和 2_b 能力。分别对照仅 DX9 与同时加载两 DLL 的分支，核对深度羽化 |
| 共享 | 删除 `shadersystem.cpp` 零声明时按名称补贴花格式及 `dx11_decal.h`，删除 `matsystemsurface.cpp` 预览偏移特例 | 由 Shadow 给出真实声明。保留 StudioRender 投影与回收修复、UI 命令行偏移。对照颜色流、压缩、快速顶点纹理、像素中心与裁剪 |
| 共享 | 保留 `shaderapiempty` 独立无渲染实现，去掉仅供源码嵌入的 `SHADERAPI_EMPTY_BASE_ONLY` 条件 | 无渲染工厂仍按原版本导出，DX11 不链接空实现。保留 DX9 源码、VCS 与 `stdshader_dx9` |
| 工程 | 保留根 Xmake、`scripts/runtime.lua`、启动器、Tier1 隔离、`runtime_paths`、ZIP、Workshop、EMS 和 Mod 路径 | 仅手动选择 DX9，禁止自动回退。恢复验证后复查模块来源、原路径写入及隔离升级 |
| 验证 | 保留 `dx11_timing.*` 的 GPU 查询、PresentMon、街道与战役脚本 | 改接原生设备，销毁前释放查询。`review-campaign.py` 帧间隔、`campaign-visual.cjs` 适配器和首帧、`c1-stability.cjs` 与 `c1-density-evidence.cjs` 上传及缓存字段必须来自真实工作，旧脚本未取得证据应失败 |
| 验证 | `tests/render` 旧固定 UI 网格与 `shader_test_includes.h` 失效，`tests/renderlab/lab.hlsl`、Xmake 依赖 `world.hlsl` | 保留公共工厂检查、WARP 计算、捕获与读回。独立探针不证明生产 Shader。补回真实 DecalModulate 快照与动态网格、2.4 生产法线解码对照前覆盖有缺口。DX9 `common_ps_fxc.h` 的 ATI2N 根号无预览版 saturate，圆外不能沿用旧期望 |
