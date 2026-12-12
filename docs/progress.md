# 开发进度

## 当前状态

截至 2026-12-12，[第一阶段 1.1](roadmap.md) 的首个模块 `tier0` 已在本仓库编译、链接并通过独立测试。命令见 [构建与测试](build.md)。尚未构建完整游戏。

| 工作项 | 状态 | 证据或待解决问题 |
| --- | --- | --- |
| 技术选型与文档 | 已完成 | [技术路线](roadmap.md) |
| 参考 Fork 调研 | 已完成静态检查 | [参考提交 24f6278](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a)，未独立复现构建 |
| Xmake 与 tier0 | 已验证 | Windows x64、MSVC 19.52、C++23，Debug 和 Release 均生成 DLL 及导入库，两个配置的 6 个 GTest 用例均通过 |
| 后续依赖 | 部分完成 | Steam API x64、D3DX9 和 JPEG 的独立检查已通过。真实 Steam 会话、其他第三方依赖与物理实现仍待核实 |
| x64 DX9 客户端 | 未构建 | 下一步接入 tier1，逐步验证基础库的链接与运行时兼容性 |
| Mod、性能与真实 Steam 联机 | 未验证 | 分开记录本地资源加载、Workshop、好友大厅及原版服务器结果 |
| DX12 | 未开始 | 等待可复现的 DX9 运行基线 |

## 下一步

1. 对照原始 VPC 和参考 Fork 核对 tier1 依赖、编译宏和内存分配策略。
2. 接入 tier1 的 Xmake 目标，验证与 tier0 导入库链接。使用现有 GTest 配置补充容器和跨模块内存测试。
3. 同期核实物理实现来源和 Steam 接口版本。随后接入 vstdlib 和 mathlib，再通过 tier2、vpklib、filesystem_stdio 验证读取本地 VPK。

## 开发记录

### 2026-12-12 · Windows x64 外部依赖

- **变更** 依赖分支 `codex/win64-dependencies` 的 `f8485b4` 提供 Steam API 和 D3DX9 准备脚本。全新检出已通过脚本验证。主工程增加可选的 [GTest 检查](../tests/win64_sdk_tests.cpp)。
- **验证** 见 [构建与测试](build.md)。开启 `--tests=y --sdk_checks=y` 后，Debug 和 Release 均通过 6 个 tier0 用例与 3 个 SDK 用例。`dumpbin /imports` 确认测试程序导入 `steam_api64.dll` 和 `d3dx9_43.dll`。未验证 Steam 登录、服务器、Workshop 或游戏画面。
- **剩余依赖** `dumpbin /headers` 确认旧 jpeglib、D3DX9、fileextd、mss32 和 binkw32 库是 x86。后续核对 fileextd 的系统 SDK 替代方案、Miles 和 Bink 的实际需求。Protobuf 需匹配生成代码与运行库版本，先核实哪些客户端目标需要它。IVP 和 VPhysics 仍缺实现。

### 2026-12-12 · 1.2 客户端编译范围初查

- **规模** 静态统计参考分支 `24f6278` 的 `src/**/CMakeLists.txt`，排除专服启动目标、空渲染后端及 ARM64 专用 minimp3，计 56 个库或程序定义。包含 Steam 占位库、protoc 和嵌套 Shader 目标。该数量只用于估算范围，尚未核实最小链接闭包。
- **基础库** 对照参考分支的 `src/tier1/CMakeLists.txt`，Windows 清单有 37 个 C++ 源文件，依赖 tier0 和 Rpcrt4。优先验证容器的 64 位元素对齐、符号表与位流兼容性。
- **依赖检查** 执行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 后，用 `dumpbin /headers src/lib/public/steam_api.lib` 确认机器类型为 `14C (x86)`。参考工程使用 `NO_STEAM` 和 `stub_steam`，无法证明真实 Steam x64 可链接或联机。

### 2026-12-12 · 统一仓库地址

- **变更** 根目录 README 的递归克隆命令指向 `QiaoKes/left4dead2_src`，与本地 origin 一致。子模块使用 `QiaoKes/left4dead2_libs`。

### 2026-12-12 · 系统工具链和依赖仓库

- **系统安装** 使用 WinGet 安装 Visual Studio Build Tools 2026、MSVC x64/x86 和 Windows SDK 26100。`vswhere` 检测到两个组件，Build Tools 版本为 18.13.12503.80。WinGet 提示重启，未重启。安装日志中 DCAT 更新注册同步遇到访问拒绝，编译与链接未受影响。
- **依赖** [子模块配置](../.gitmodules) 已切换为 `QiaoKes/left4dead2_libs`，锁定提交仍为 `3bd99127aac44bdfc7ad235840b7a8f47c285880`。已还原 LFS 属性文件和样本 `public/tier0.lib`，`dumpbin /headers` 确认为 x86，其余对象按需下载。
- **验证** 无需指定便携 SDK，Xmake 自动选择系统 VS 2026。按 [构建与测试](build.md) 分别重编译、运行 Debug 和 Release，两种配置均通过所有 6 个 GTest 用例。

### 2026-12-12 · 1.1 首个 x64 DLL 与 GoogleTest

- **变更** 新增根目录及 tier0 的 Xmake 配置。参考 Fork `24f6278` 适配指针宽度、对齐、CPU 查询和原子操作，处理 C++23 兼容问题，使用 SSE 控制浮点异常。x64 采用动态 CRT，暂不启用旧小块堆、dlmalloc、ETW 和 RAD Telemetry。
- **测试** 按项目要求统一使用 GoogleTest v1.17.0，移除临时独立测试入口。用 `xmake test` 运行测试目标，用 `xmake run tier0_tests` 核对 6 个用例，覆盖高位地址对齐、64 位原子操作、内存分配、线程局部整数、浮点控制与取整。
- **验证** Xmake 3.1.3、MSVC 19.52、Windows SDK 10.0.26100.0。首次使用用户目录工具链，配置时追加 `--sdk="$env:LOCALAPPDATA\l4d2-build\Contents"`。已核对 `/std:c++23`、`_MSVC_LANG=202302`、PE32+、AMD64 和导出符号。
- **范围** 仅验证了 tier0 及其测试程序。没有引入参考分支的离线 Steam 实现，未运行客户端、Mod 或联机测试。

### 2026-12-12 · 建立项目基线

- **决策** 采用 Xmake 管理主工程，以 C++23、Windows x64、原生 DX9 为第一阶段，后续直接开发 DX12。保留原版 Mod 与 Steam 联机作为兼容目标。
- **调研** 本仓库基线为 `c6e36f8`。参考分支 `port/woa-arm64` 增加了 x64 DX9 客户端预设、物理实现和测试。其默认 C++14 与离线 Steam 配置和本项目目标有差异。
- **检查** `git submodule status` 显示 `src/lib` 未初始化。`Get-Command xmake,cl` 在当前终端未定位到可执行文件，尚未确认系统安装情况。
- **验证范围** 仅完成静态检查及文档整理。未运行本仓库的编译、游戏、性能或联机测试。

## 后续记录模板

按日期倒序添加。相同日期的相关工作可合并。

```markdown
### YYYY-MM-DD · 阶段与任务

- **变更** 涉及的模块、提交或专题文档，必要时写明决策原因。
- **验证** 环境、实际命令或操作、结果及关键指标。
- **阻塞与未验证项** 复现条件和影响范围。
- **下一步** 一个可执行任务及其通过条件。
```
