# L4D2 本地增强版架构

依赖本机原版安装，在 L4D2 原生 Source 1 分支上升级画面和资源管理。保留游戏逻辑、AI Director、VPhysics / IVP、VScript / Squirrel、存档、网络协议与社区内容。独立发行、新 Workshop、官方匹配和 VAC 安全服不在范围内。

本文描述目标与模块边界。实际完成度见[当前状态](progress.md#当前状态)，任务顺序见[路线](roadmap.md#开发顺序)。

## 引擎、工具与本地资源

目标是让三部分独立更新。在原版游戏上安装引擎 ZIP 即可启动，玩家自行选择 Mod。更换高清包无需重新编译引擎。

| 部分 | 负责什么 | 安装边界 |
| --- | --- | --- |
| L4D2 Enhanced | x64 客户端、Steamworks、通用资源管理、DX11 及 [PBR v1](pbr-materials.md) | 单入口 ZIP 仅含自带程序和允许随包提供的通用成品，不含第三方材质 |
| PBR Tools | 核对有效来源，接收原版 AI 增强图或获准使用的 DDS，按需提取 USD 材质字段，输出清单和校验报告 | 制作端独立运行。图像模型、USD 源文件与工具不随客户端部署 |
| Local PBR Pack | 每包提供 KeyValues 清单 `materials.kv` 和 DDS 成品，不覆盖同名 VMT 或 VTF | 用户可选，放在 `enhanced/packs/local/`。引擎安装和覆盖升级均不写入这里 |

**一套运行时。** FileSystem 保留原有挂载顺序。MaterialSystem 在材质初始化或重载时选择增强输入，TextureManager 统一管理 VTF 与 DDS 的缓存、上传与释放。DX11 只接收解析后的纹理和参数。渲染器不按作者、订阅 ID、材质名称或制作工具选择路径。

**实施边界。** 原生 PBR v1 和庭院对照包沿用 VMT/VTF。[3.1](roadmap.md#材质接入顺序) 已接通独立清单与二维 DDS，支持范围见[独立增强包格式](pbr-materials.md#独立增强包格式)。保留原版 VTF 格式，不引入第二套材质管理器、运行时 OpenUSD 或 RTX Remix。游戏启动、加载、绘制和后台均不执行资源转换。

## 从资源到画面

~~~text
原版、DLC、地图、手装 Mod、Workshop
                ↓
Source 按原规则确定有效 VMT、Patch 和每张 VTF
                ↓
MaterialSystem 优先处理原生声明，未声明时匹配 materials.kv
                ↓
TextureManager 加载选中的 VTF 或 DDS，复用原材质对象
                ↓
DX11 光照、阴影、IBL、GTAO、SSGI、SSR
                ↓
水面、透明、烟火、HDR、色调映射
                ↓
主视图空间抗锯齿（计划，可关）→ HUD、字幕、菜单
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

### DX11 设置与最终画面

DX11 是默认渲染后端。画质档位在后端内选择效果。本次显式参数优先，其次是 `left4dead2/cfg/dx11_quality.txt` 中的有效保存值，最后才用内置档 0。显式预设替换整份保存值，单项只覆盖对应字段，随后检查 IBL 对 PBR、SSR 对 IBL 的依赖。命令行不改写用户文件。设置扩展须兼容原 v1 文件，旧档缺少的新字段由预设补齐，坏档整体忽略。

3.5 的时域处理服务于屏幕空间光照，历史有效性取决于表面、视图和尺寸。3.6 计划提前在 C1 接入单帧 [SMAA 1x](smaa.md)，独立于 PBR、探针和光照历史。目标在主视图完成色调映射后处理边缘，再绘制界面，排除反射视图、阴影和 HUD。关闭时直接沿用原输出。尺寸变化、换图和设备重建须验证中间资源释放及重建，不能依靠切换 DX9 规避错误。本轮不并行开发其他抗锯齿算法。按[后处理路线](roadmap.md#36-原生-dx11-后处理与算法复用)复用原生全屏绘制和中间资源，ReShade 仅供离线对照与移植参考，发行包不依赖其运行时。

## 目录与写入边界

**最终只启动一个 x64 客户端。** 关闭游戏，将一个 ZIP 解压到 Steam 的 Left 4 Dead 2 根目录，覆盖 left4dead2.exe，沿用原启动路径。无需安装器、配置路径、迁移存档或复制 Mod。目前仅验证[隔离 ZIP 样板](runtime-paths.md#zip-装配与验收)，不得覆盖 Steam 安装。

### 压缩包里有什么

ZIP 直接从下列四项开始，没有额外的版本目录或游戏名外壳。

~~~text
left4dead2.exe                 替换原入口
bin64/                         launcher、engine、DX11 和配套 x64 运行库
left4dead2/bin64/              x64 client、server、matchmaking
enhanced/packs/                随包资源清单、base/ 通用增强和 maps/ 地图增强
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
    ├── packs/                 base/、maps/ 随包更新，local/ 留给用户成品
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
- **验收**　[C1 本地预览](visual-upgrade.md#c1-预览版并行计划)分别核对四图加载、正常游玩和隔离包重启。没有匹配增强的表面保留用户当前有效材质。3.7 另验全战役、旧 Mod 和新安装默认增强，已有设置继续优先。4.1 的重复加载处理随挂载改造推进，全面性能调优留到阶段 5。详见[验收条件](roadmap.md#第三阶段--全游戏画质升级)。
