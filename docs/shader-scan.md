# 原版资源扫描与组合分析

在隔离目录准备好原版 PC 内容，按[组合审计](shader-migration.md)生成同一次审计报告与 VCS 键表。两个工具只使用 Python 标准库，运行期间无需启动游戏。已有生产表、资源清单和审计结果时可以只重跑分析。

```powershell
python -B scripts/shader_scan.py
python -B scripts/shader_audit.py --vcs build/windows/x64/release/game/hl2/shaders/fxc --keys build/vcs-keys.json
python -B scripts/combo_analyzer.py --audit build/shader-audit.json
python -B tests/renderlab/test_shader_scan.py
```

审计命令可以重复加入 `--log`，上一轮的 `build/campaign-audit.json` 可直接传给分析器。未传日志时 `requested` 为空。修复组合后可用最新的 `--table` 对照原日志。换原版资源或 .inc 时需更新审计及键表。

## 扫描范围

[扫描器](../scripts/shader_scan.py)默认从 `build/windows/x64/release/game` 读取 update、DLC3、DLC2、DLC1、left4dead2 和 hl2，按该顺序取首个同名条目。每层先查独立文件，再查 pak*_dir.vpk。可用 `--game` 指定另一份隔离内容。输出默认为 `build/shader-inventory.json`。

- 解析 VPK v1、v2 的目录、预读、内嵌和分卷记录。读取 VMT、MDL 内容时核对 CRC，目录、已读取材质和模型附 SHA-256。VTF 只计目录项。只读包内数据，文件名不会用于解包写盘。
- 依据 [bspfile.h](../src/public/bspfile.h) 和 [gamebspfile.h](../src/public/gamebspfile.h) 读取 BSP 21 的纹理字符串表、实体模型、静态模型字典及内嵌 ZIP。内嵌材质仅覆盖所在地图。按 [CMapLoadHelper](../src/engine/modelloader.cpp) 从编号 0 起连续读取同名外部 _l_N.lmp，同一块使用最后一次覆盖。依据 [studio.h](../src/public/studio.h) 读取 PC MDL 44～49 的纹理表和搜索目录。地图用全部候选皮肤的材质列表建立可复查的引用关系。
- VMT 支持普通键值和 Patch include、insert、replace。遇到代理、嵌套覆盖、条件或重复键保留 flags。无法解析的文件列入 errors，地图未找到的引用列入 missing_materials 和 missing_models。按地图计数，同一个资源可能被多张地图引用。不能据此判定实际缺材质。动态脚本、粒子系统生成的引用、运行时切换代理和旧 Mod 未模拟。
- 二进制结构错误、CRC 不匹配或压缩 BSP lump 会中止。默认保留单个 VMT 或 MDL 解析失败的报告，`--strict` 使此类诊断和未解析引用返回 2。

## 组合证据

[分析器](../scripts/combo_analyzer.py)输出 `build/combo-analysis.json`。各类证据分开记录，供定位与选取测试样本。

| 字段 | 含义 |
| --- | --- |
| requested、missing_requested | 实机日志请求过的键和当前 SM5 表缺失键。失败的绘制也计入请求 |
| shipped | 原版 VCS 中 .inc 布局匹配的实际数字键，含静态别名 |
| sites、constants | C++ DECLARE、SET 及组合表达式的文件、行号和常量限制 |
| selected、covered | 按已识别选择点筛选出的保守候选及已登记交集 |
| material_hints、referenced_maps | 候选纹理条件匹配的地表样本，以及按同一材质族选取的地图与引用计数 |
| outside_model | VCS 有可比布局但静态模型未包含的实际请求，需要优先排查 |
| unsupported、no_selector、unmapped_families | 没有可比布局的程序、缺少选择宏的程序数、未关联的材质族 |

解析范围限 [stdshaders](../src/materialsystem/stdshaders) 顶层 C++ 源码和头文件。每个可识别的声明块只约束唯一、无条件的整数字面量和布尔值。不同调用点取并集，静态和动态分开求值。未处理条件编译、变量、运行时硬件分级及其他外部表达式时保留未知维度。没有识别出选择点时保留全部 VCS 键。已识别调用点只对解析范围内的模型成立，遗漏的调用路径仍需实机日志校正。VMT 特征匹配只用于排序定位，不据此删除组合。按族分析并不能保证画面等价。

需要完整列出未登记的候选时，增加 `--candidates build/unregistered-keys.txt`，仅允许新文件。每行采用[离线迁移工具](../scripts/shader_migrate.py)的 `program:static:dynamic` 格式。候选数量包含大量尚未证明可达的键，先按历史请求、材质族、地图和画质条件缩小范围，避免全量盲编。默认发现实机请求缺键时返回 2。严格模式还拒绝未覆盖候选、模型遗漏、未解析引用和不支持项。普通模式返回 0 只表示请求键已登记或没有请求证据。

## 离线执行高频材质选择代码

先准备上面的清单和含实机请求的审计报告。运行以下命令需要本机 MSVC x64 和 Python 3.10 以上。

```powershell
python -B scripts/material_exec.py --audit build/campaign-audit.json --candidates build/material-candidates.txt
python -B scripts/check-shader-pairs.py --modeled build/material-exec.json --out "build/material-pairs-$(Get-Date -Format yyyyMMddHHmmss).json"
python -B tests/renderlab/test_material_exec.py
```

[执行器](../scripts/material_exec.py)从仓库内的 C++ 代码提取静态、动态组合赋值块，并从 fxctmp9 的 .inc 提取原始索引类，用 [MSVC 驱动程序](../scripts/material_exec.cpp)执行赋值、范围检查和 GetIndex。临时产物在 build 下，VMT 提供数字输入。读取全局挂载中的 VTF 头以辨别基础纹理 Alpha 和细节纹理 SSBUMP，地图内嵌的 VTF 覆盖尚未建模。

输入适配覆盖以下 PC 分支。材质初始化、硬件、雾、灯光和代理状态由有限样本模拟。

- LightmappedGeneric、WorldVertexTransition、VertexLitGeneric、UnlitGeneric、Infected 和 WindowImposter。带 Phong 的通用材质只测关闭 Phong 时的分支。
- Sky 按 HDR 压缩纹理参数区分 RGBS 与普通路径。ShatteredGlass 枚举三种 HDR 模式，并检查环境贴图遮罩。DecalModulate 要求顶点色和顶点透明度同时启用才选顶点透明分支。
- Black、SplineRope、UnlitTwoTexture 和 Shadow。双纹理材质允许纹理或调制改变透明度。PC 版 shadow_ps20b 只允许非延迟路径，延迟参数进入索引拒绝报告。
- [水面、折射与粒子](../scripts/material_effects.py)按原版分支生成多个 Pass。[其他材质](../scripts/material_passes.py)覆盖 Sprite、眼睛、深度、光柱及后处理等分支。SubRect 优先查找地图内的 `$material` 图集，再查全局材质，单列循环和缺失引用。Wireframe 复用未点亮的通用材质路径。
- 屏幕材质按原版 `$pixshader` 规则选择 PS20b。编辑器 addlight 材质缺少投影光源的顶点输入，默认 screenspaceeffect_vs20 不能提供 lpreview1_ps20b 要求的 TEXCOORD2 至 5。此类输入保留在来源诊断中，不生成虚构的配对。

输出中的 `pairs` 保留同一次执行产生的顶点与像素程序键，以及首个材料样本。[签名检查](../scripts/check-shader-pairs.py)逐对核验生产表和 FXC 输入输出签名。程序选择、运行时所有材质状态及画面质量仍需独立验证。

输出 `build/material-exec.json`。历史请求缺少生产登记时返回失败。relevant 和 reproduced 仅比较已建模程序的历史请求。candidates 按 VCS 存在、缺失、不可比分类，记录第一个输入样本。可选的 --candidates 只导出原版 VCS 支持且当前没有登记的键，格式供离线迁移工具读取。候选出现本身不能证明实机故障。

materials 统计已分类的输入记录，包含按 [CMaterial](../src/materialsystem/cmaterial.cpp) 退至 Wireframe_DX9 的旧名称和索引被拒绝的输入。excluded 为零只说明清单已分类。source_issues 分别列出线框回退、索引拒绝、缺失 VTF、接口不匹配及清单内的地图引用。未发现地图引用时仍可能由运行时创建。--strict 还要求没有未复现请求、未登记候选、排除族和来源问题。
