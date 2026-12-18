# L4D2 专用 Source 1 引擎架构

Windows x64、MSVC、C++23 和 Xmake。游戏逻辑、AI Director、VPhysics / IVP、VScript、存档、网络协议和资源加载顺序沿用 Source 1。保留真实 Steamworks 认证和安全检查。所有开发与装配在隔离目录进行。

## 整体架构图

```text
                   L4D2 x64 原生引擎
                           │
         ┌─────────────────┼─────────────────┐
         ▼                 ▼                 ▼
    游戏逻辑层        资源管理层        DX11 渲染层
     Director          资源登记           状态缓存
     NextBot           显存预算           常量复用
    物理与动画         生命周期          Shader 预热
     VScript           Mod 依赖           GPU 计时
         │                 │                 │
         └─────────────────┼─────────────────┘
                           ▼
                    统一性能分析层
                           │
      ┌─────────────┬──────┴──────┬─────────────┐
      ▼             ▼             ▼             ▼
    Tracy        慢帧分析      行为审计      崩溃定位
      └─────────────┴──────┬──────┴─────────────┘
                           ▼
                      离线分析工具
                           │
                           ▼
                  Render Lab / 性能回归
```

图中展示目标架构。Shader 预热仍在规划中，已实现的功能和验证范围见[当前状态](progress.md#当前状态)。

### 多核执行设计

以下为[架构审查](engine-review.md)提出的验证方案。现有全局线程池与单线程材质回放池分别计量。

```text
原线程确定本帧依赖与输入
    ├─ 模拟候选查询 ──→ 原线程确认碰撞、预算、随机数与决策
    ├─ 独立姿态计算 ──→ 按父子与附件依赖发布骨骼
    └─ 绘制数据准备 ──→ 按原序合并 → 材质回放线程 → DX11
```

各行表示候选拆分边界。只有在输入就绪且没有共享写入时才并发。工作线程使用独占输出，消费前汇合，旧路径可独立恢复。

## 从输入到画面

| 环节 | 源码入口 | 边界 |
|---|---|---|
| 启动与模块 | [launcher](../src/launcher/launcher.cpp)、[装配清单](../scripts/runtime.lua) | 区分开发与安装布局 |
| 主循环 | [host.cpp](../src/engine/host.cpp)、[屏幕更新](../src/engine/gl_screen.cpp) | 帧与模拟 Tick 分开，材质队列可跨帧执行 |
| 游戏模拟 | [服务端](../src/game/server/)、[客户端](../src/game/client/)、[物理](../src/vphysics/)、[VScript](../src/vscript/) | 保留决策、预测、事件与随机调用顺序 |
| 资源 | [搜索路径](../src/filesystem/basefilesystem.cpp)、[挂载刷新](../src/engine/filesystem_engine.cpp)、[VTF](../src/vtf/vtf.cpp) | 按实际挂载顺序解析 |
| 绘制 | [视图](../src/game/client/viewrender.cpp) → [材质队列](../src/materialsystem/cmaterialsystem.cpp) → [DX11 后端](../src/materialsystem/shaderapidx11/) | [Pass、绑定、提交与显示](dx11-shaders.md) |
| 诊断 | [Tier0 异步事件](../src/tier0/perf_events.cpp) → [离线回放](../scripts/perf_review.py) | 不改变模拟输入或顺序 |

## 改造边界

按[开发顺序](roadmap.md#开发顺序)分模块验证原版行为，行为测试与重构并行。AI Director 的动态难度、生成、物资分配和节奏，以及 NextBot 寻路、攻击、伤害、碰撞和脚本事件均须保留。相同输入和初始状态下，不得改变 Tick、随机数调用顺序和决策结果。

| 可改造的部分 | 必须保持的结果 |
|---|---|
| 主循环、任务调度、模拟与渲染重叠 | 输入命令的生成与消费顺序、预测、网络和存档兼容 |
| 姿态缓存、骨骼并行与 SIMD | 父子骨骼、附件、IK、命中和动画事件 |
| 模型组批、实例绘制、GPU 状态、阴影和剔除 | 旧材质、灯光、伤口、透明顺序和可见画质 |
| 内存与显存、缓存、异步读取、容量与回收 | 资源格式、Mod 优先级、脚本可见时序和禁用恢复 |

## 分析与回归

引擎、游戏 DLL、VScript、文件系统、材质队列与 DX11 将诊断事件交给 Tier0，启动器管理进程级采集。工作线程不直接写报告。离线按帧、资源 ID 和时间窗口关联，独立保留 PresentMon、行为证据和 Render Lab。开关、覆盖范围和缺样处理见[事件流与快速回归](performance.md#事件流与快速回归)。

## 渲染验证边界

### DX11 对照底座

[组合审计与离线迁移](dx11-shaders.md)只读取源码、隔离目录中的 VCS 和组合表。候选、捕获和重放输出均在 build 下，不能由游戏自动生成材质。生产 SM5 使用[模块旁的独立着色器包](dx11-shaders.md#独立着色器包)，测试可通过[输入级回放](render-lab.md#输入级回放与校验)调用当前构建。普通构建不包含[双端采集](render-lab.md#双端采集)代码，带采集功能的模块不得打包。

DX11 默认启用，失败时报告原因，禁止自动回退。仅通过 `-shaderapi shaderapidx9.dll` 手动对照 DX9。两端共用引擎和材质系统，共享改动另与 Steam 原版核对。

## 从资源到画面

### 通用材质与光照

文件系统按有效挂载顺序解析 VMT、Patch 与 VTF。MaterialSystem 使用原有参数和材质代理，原生后端沿用标准材质助手的 Pass、组合与顶点声明。旧预览分派及其 CPU SpriteCard 特例已移除。排查见[渲染调用链](dx11-shaders.md)。禁止运行时转换资源。

不编译独立 DDS 包、PBR / IBL、GTAO、SSGI、SSR、SMAA 及增强画质菜单。保留已有的普通 cubemap 及其换图释放逻辑。后续增强资源目录只作路径预留。

### 原生后端

[DX11 主显示表面](../src/materialsystem/shaderapidx11/native_msaa.h)保持单采样 flip 交换链。关闭时直接使用后缓冲，启用时主颜色与深度使用同档采样，后处理纹理沿用单采样。复制及读回按需解析，最终显示前解析一次。保留原版视频菜单。安装版独立使用 `cfg/video_x64.txt`。


## 目录与写入边界

开发副本位于 `build/windows/x64/release/game`，使用 `bin` 与 `left4dead2/bin`。共存包新增 `left4dead2_x64.exe`，自带模块来自 `bin64` 与 `left4dead2/bin64`。安装版视频设置独立，其他用户数据复用原路径。[装配与升级](runtime-paths.md)规定可写范围和验收步骤。禁止向 Steam 安装部署开发产物。
