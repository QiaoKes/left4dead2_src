# L4D2 专用 Source 1 引擎架构

Windows x64、MSVC、C++23 和 Xmake。游戏逻辑、AI Director、VPhysics / IVP、VScript、存档、网络协议和资源加载顺序沿用 Source 1。保留真实 Steamworks 认证和安全检查。所有开发与装配在隔离目录进行。

## 改造边界

保留 L4D2 主线，参考其他引擎的实现思路。按[开发顺序](roadmap.md#开发顺序)分模块验证原版行为，行为测试与重构并行。AI Director 的动态难度、生成、物资分配和节奏，以及 NextBot 寻路、攻击、伤害、碰撞和脚本事件均须保留。相同输入和初始状态下，不得改变 Tick、随机数调用顺序和决策结果。

| 可改造的部分 | 必须保持的结果 |
|---|---|
| 主循环、任务调度、模拟与渲染重叠 | 输入命令的生成与消费顺序、预测、网络和存档兼容 |
| 姿态缓存、骨骼并行与 SIMD | 父子骨骼、附件、IK、命中和动画事件 |
| 模型组批、实例绘制、GPU 状态、阴影和剔除 | 旧材质、灯光、伤口、透明顺序和可见画质 |
| 内存与显存、缓存、异步读取、容量与回收 | 资源格式、Mod 优先级、脚本可见时序和禁用恢复 |

## 渲染验证边界

### DX11 对照底座

[组合审计与离线迁移](shader-migration.md)只读取源码、隔离目录中的 VCS 和组合表。候选、捕获和重放输出均在 build 下，不能由游戏自动生成材质。生产 SM5 使用[模块旁的独立着色器包](dx11-shaders.md#独立着色器包)，测试可通过[输入级回放](render-lab.md#输入级回放与校验)调用当前构建。普通构建不包含[双端采集](render-lab.md#双端采集)代码，带采集功能的模块不得打包。

DX11 默认启用，失败时报告原因，禁止自动回退。仅通过 `-shaderapi shaderapidx9.dll` 手动对照 DX9。两端共用引擎和材质系统，共享改动另与 Steam 原版核对。

## 从资源到画面

### 通用材质与光照

文件系统按有效挂载顺序解析 VMT、Patch 与 VTF。MaterialSystem 使用原有参数和材质代理，原生后端沿用标准材质助手的 Pass、组合与顶点声明。旧预览分派及其 CPU SpriteCard 特例已移除。风险见[接口清单](dx11-interfaces.md)。禁止运行时转换资源。

不编译独立 DDS 包、PBR / IBL、GTAO、SSGI、SSR、SMAA 及增强画质菜单。保留已有的普通 cubemap 及其换图释放逻辑。后续增强资源目录只作路径预留。

### 原生后端

[DX11 主显示表面](../src/materialsystem/shaderapidx11/native_msaa.h)保持单采样 flip 交换链。关闭时直接使用后缓冲，启用时主颜色与深度使用同档采样，后处理纹理沿用单采样。复制及读回按需解析，最终显示前解析一次。保留原版视频菜单。安装版独立使用 `cfg/video_x64.txt`。

参考微软 [SimpleMSAA_PC](https://github.com/microsoft/Xbox-ATG-Samples/blob/ff629a6e4876e38fe8761ead116a0e53f634ca67/PCSamples/IntroGraphics/SimpleMSAA_PC/SimpleMSAA_PC.cpp) 的 DX11 交换链解析、[DXUT](https://github.com/microsoft/DirectX-SDK-Samples/blob/07e3eaa10e7dd026ec9d95fe326db2d5c4227e1b/C++/DXUT/Core/DXUTenum.cpp) 的质量级查询。核对 [DirectXTK](https://github.com/microsoft/DirectXTK/blob/e8a055c3c34d19f64b7aa36eb64b7de2ccce4d4a/Src/BasicPostProcess.cpp) 全屏绘制及 [DirectX-Graphics-Samples](https://github.com/microsoft/DirectX-Graphics-Samples/blob/f07dd946f12850a735847a3eff51e1245a2327aa/MiniEngine/Core/ColorBuffer.cpp) 的 DX12 资源描述。复用仓库现有 DX11 Blit 和 SM5 管线，未引入外部代码或运行依赖。

[1:1 等价重构](dx11-rebuild.md#11-等价重构)要求业务逻辑、对外行为和最终画面完全等价。下述模块按职责划分，允许优化共享代码、数据结构和执行方式。涉及共享逻辑时，保留重构前 DX9 作为独立对照。

[目标架构](dx11-rebuild.md#共用一条材质调用链)由两个后端共用 MaterialSystem、ShaderSystem 和标准材质 C++ 决策。DX11 实现快照、命令、常量、网格及 SM5 变体，替换预览后端的手工材质分发。原版 DX9 保留作行为参照。

## 目录与写入边界

**原版与 x64 客户端共存，分别启动。** 关闭游戏，将一个 ZIP 解压到 Steam 的 Left 4 Dead 2 根目录，保留原版 left4dead2.exe，另用 left4dead2_x64.exe 启动增强版。无需安装器、配置路径、迁移存档或复制 Mod。目前仅验证[隔离 ZIP 样板](runtime-paths.md#zip-装配与验收)，不得覆盖 Steam 安装。

### 压缩包里有什么

ZIP 根目录直接放入口和两处模块目录，无额外外壳。基础版不附带增强资源目录。

~~~text
left4dead2_x64.exe             新增增强版入口
bin64/                         launcher、engine、DX11 和配套 x64 运行库
left4dead2/bin64/              x64 client、server、matchmaking
~~~

只打包允许随包提供的运行文件。交付时将[离线 SM5 变体](dx11-rebuild.md#shader-迁移约定)嵌入模块。外部转换器、原版资源、Workshop、开发脚本和用户数据不进入 ZIP。

### 解压并启动后

~~~text
Left 4 Dead 2/
├── left4dead2.exe             原版入口
├── left4dead2_x64.exe         增强版入口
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
└── enhanced/                  仅在已有旧数据时保留，基础版不加载增强包
~~~

### 共存安装与验收

- **程序**　首次安装不替换原版文件，升级只更新增强版程序。两处旧 bin 和根目录残留 DLL 不清理、不作为备用来源。按[统一路径设计](runtime-paths.md)核对实际加载的模块及其依赖。
- **数据**　安装与升级保留已有用户文件。安装版视频设置、默认值、备份分别使用 cfg/video_x64.txt、cfg/videodefaults_x64.txt、cfg/video_x64.bak。其他配置、存档、[脚本数据](runtime-paths.md#脚本与-mod-写入兼容)及插件选择沿用原路径读写。挂载和索引只读源包，订阅同步独立处理。
- **升级**　按[ZIP 验收](runtime-paths.md#zip-装配与验收)核对覆盖升级。若曾安装旧替换包，须先恢复原版入口。共存包不含原版 EXE。

### 资源生命周期

保留只读挂载、缓存复用和预缓存诊断。地图卸载解除本地立方贴图绑定并释放零样本地图的默认纹理。升级必须保留配置、存档、EMS 和插件选择，详见[运行路径](runtime-paths.md)。
