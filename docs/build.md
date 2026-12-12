# Windows x64 构建与测试

目前可构建 `tier0.dll`、导入库 `tier0.lib` 和独立的 `tier0_tests.exe`。本阶段不需要游戏安装目录、Steam 登录、物理源码或 `src/lib` 子模块。完整客户端仍需单独核对这些依赖。

## 工具链

- Xmake 3.1.3，使用近期的 xmake-repo。首次启用测试时需联网获取 GoogleTest。
- Visual Studio Build Tools 2026 的 MSVC x64/x86 工具和 Windows 11 SDK 10.0.26100.0。验证用编译器为 MSVC 19.52，工程直接传入 `/std:c++23`，并检查 `_MSVC_LANG >= 202302L`。
- 本机 Xmake 解压在用户目录。若已能运行 `xmake --version`，跳过下面这一步。命令只影响当前 PowerShell 会话。

```powershell
$env:Path = "$env:LOCALAPPDATA\l4d2-build\xmake\xmake;$env:Path"
```

## 编译 DLL

从仓库根目录运行。构建产物放在 `build/windows/x64/<模式>/`。只编译 DLL 时不需要测试依赖。

```powershell
xmake f -c -p windows -a x64 -m release --tests=n
xmake -v tier0
```

## 依赖仓库与 Git LFS

`src/lib` 来自 [QiaoKes/left4dead2_libs](https://github.com/QiaoKes/left4dead2_libs)，由主仓库的 Git 子模块指针固定版本。首次检出或从旧地址切换时，在主仓库执行以下命令。已安装 Git LFS 是还原文件的前提。

```powershell
git submodule sync -- src/lib
$oldSkip = $env:GIT_LFS_SKIP_SMUDGE
try {
    $env:GIT_LFS_SKIP_SMUDGE = '1'
    git submodule update --init -- src/lib
} finally {
    $env:GIT_LFS_SKIP_SMUDGE = $oldSkip
}
.\src\lib\prepare-win64.ps1
```

依赖提交 [f8485b4](https://github.com/QiaoKes/left4dead2_libs/commit/f8485b44883de49591bd2d0a166f8bb66efc3d35) 将 `.gitattributes` 恢复为普通文本。以上命令跳过历史 LFS 库，可按需运行 `git -C src/lib lfs pull --include="public/steam_api.lib"` 取回旧 x86 导入库。

已抽查 `src/lib/public/tier0.lib` 为 x86。x64 工程使用 Xmake 的 `add_deps("tier0")` 链接本次生成的导入库，不将整个预编译目录加入搜索路径。接入其他模块时先核对每个库的目标架构。

### 可选的 x64 SDK 检查

准备脚本从 Valve Source SDK 2013 和 Microsoft.DXSDK.D3DX 获取固定版本文件，校验 SHA-256，输出到 `src/lib/win64/`。其中 `lib/` 用于链接，`bin/` 存放运行库，`licenses/` 保留许可说明。先完成准备步骤再运行以下命令。

```powershell
xmake f -c -y -p windows -a x64 -m release --tests=y --sdk_checks=y
xmake build
xmake test
xmake run win64_sdk_tests
```

测试使用项目的 Steam 头文件和 `VERSION_SAFE_STEAM_API_INTERFACES`，验证客户端和服务端初始化入口、上下文所需符号能链接并加载，不调用 Steam 初始化。旧库与新库的导出集合不同，客户端仍需核对接口版本。另两个用例检查 D3DX9 版本及 JPEG 解压结构体兼容性。JPEG 使用 Xrepo 的 libjpeg-turbo 3.1.4.1（JPEG 6 ABI），与引擎的 `JPEG_LIB_VERSION=62` 对齐。

## GoogleTest

```powershell
xmake f -c -y -p windows -a x64 -m release --tests=y
xmake -r -v tier0_tests
xmake test
xmake run tier0_tests --gtest_filter=Tier0.AtomicOperationsCross32BitBoundary
```

将模式替换为 `debug` 即可验证调试版本。配置命令的 `-c` 清除旧配置，构建时的 `-r` 强制重编译。日常迭代可省去这两个选项。需要逐个查看全部用例时运行 `xmake run tier0_tests`。Xmake 汇总中的一个测试项对应一个 GTest 可执行程序，实际用例数看 GTest 输出。

[测试配置](../tests/xmake.lua) 固定 GoogleTest v1.17.0，通过 Xrepo 的原生 Xmake 配方构建，使用 `gtest_main`。测试程序链接本仓库生成的 DLL 导入库。新增用例时优先扩展 [tier0_tests.cpp](../tests/tier0_tests.cpp)，使用标准 GTest 断言和筛选参数。

## 模块差异与复核

源文件清单见 [tier0/xmake.lua](../src/tier0/xmake.lua)。对照 [原始 VPC](../src/tier0/tier0.vpc) 和 [参考 Fork 的 tier0 配置](https://github.com/stephen-cusi/left4dead2_src/blob/24f62787776a038b0f97eaa0375be46762b2bd2a/src/tier0/CMakeLists.txt) 时，注意以下差异。

- Windows x64 复用参考提交的部分数学函数、CPUID、64 位对齐、线程与内存适配。没有引入 ARM64 专用依赖。与原 VPC 一样，`tier0` 不编入 `memoverride.cpp`。
- x64 下关闭旧小块堆和 dlmalloc，使用动态 CRT（Release 用 MD，Debug 用 MDd）。后续模块需保持同一配置下的运行库一致，并验证跨 DLL 分配释放。
- 使用 Windows SDK 资源头。第一阶段关闭 RAD Telemetry 和 ETW，Pentium 4 性能计数器使用现有空实现。保留断言对话框和小型转储，只有 `minidump.cpp` 使用 `/EHa`。
- 在 VS 开发者终端运行以下命令。预期机器类型为 `8664`，映像为 PE32+，测试框架不应出现在 DLL 依赖中。

```powershell
dumpbin /headers build\windows\x64\release\tier0.dll
dumpbin /dependents build\windows\x64\release\tier0.dll
dumpbin /exports build\windows\x64\release\tier0.dll
```
