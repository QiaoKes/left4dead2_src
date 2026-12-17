# 原版着色器组合审计与候选迁移

以 `3b18b7c` 的 PC 组合、材质决策和 DX9 读档路径为参照。下列 Python 3.10+ 离线工具仅用标准库。输出留在本地 `build/`，不打包原版 VCS、贴图或源代码。生产查询和组合作用见[着色器清单](dx11-shaders.md)。

## 原版程序覆盖

[目录生成器](../scripts/shader_model_catalog.py)按 PC VCS 静态组、动态掩码和别名提取有效编号。结合 fxctmp9 的 GetIndex 权重按签名、资源类型和编译开关分组，写入[离线目录](../src/materialsystem/shaderapidx11/native_sm5_catalog.lua)。目录只保留编号及校验信息，构建不依赖 Steam。更新基线时去掉 --check 生成并审查目录。

    python -B scripts/shader_model_catalog.py build/windows/x64/release/game/hl2/shaders/fxc --check
    xmake build -j 12 game_runtime
    python -B scripts/shader_vcs_coverage.py --strict

[构建脚本](../src/materialsystem/shaderapidx11/native_sm5.lua)优先保留已有专用组合，新组合共享预编译 SM5。VS 和 PS 通过各自 b6 接收静态偏移与动态编号之和。按阶段、名称和两项编号查表，不在游戏内编译或切换 DX9。新增材质使用已支持的程序与组合时不需要 Mod 专用规则。

[全目录审计](../scripts/shader_vcs_coverage.py)扫描隔离游戏 hl2/shaders 全部 VCS，输出 build/official-vcs-coverage.json。严格模式对缺失、额外编号、未确认布局和不可读文件返回失败。含别名的编号覆盖与实际画面对照分别验收。生产构建只使用原生 HLSL 生成的 dx11_sm5.bin。转译工具仅用于离线分析和画面对照，游戏不读取转译候选。

Infected 使用已审核 VCS 摘要、原始完整字节码和对应的编译常量处理别名。新增单贴图、纯雾与 VS20 光照路径。该族不再读取 b6，禁止对额外静态编号取模。用 python -B scripts/infected_replay.py --out build/native-infected-check 对比原版 DX9 与原生 DX11 的十组离屏读回。

SpriteCard 着色器按输入签名与资源需求编译，PS 的算术开关由 b6 解码。TEXCOORD5 同时要求多种输入的 VS 暂不登记。engine_post_ps20b 按原版 SKIP 枚举，使用 b6 处理线性输入输出、工具去饱和与 TV 伽马。

## 字节码转译调研

对照本机 hl2/shaders/fxc 和 native_sm5_table.h。每个程序独立统计，解析 VCS 别名后按原始字节逐字节去重。相同字节码只是候选，部分原生 SM5 会读取 b6 组合编号，仍需验证绑定及参数含义。

| 程序 | 未注册键 | 与已注册键的 DX9 字节码相同 | 其余去重字节码 | 修正后创建成功 |
|---|---:|---:|---:|---:|
| infected_ps30 | 121152 | 94272 | 430 | 430 |
| infected_ps20b | 14496 | 10656 | 68 | 68 |
| infected_vs30 | 16 | 0 | 4 | 4 |
| infected_vs20 | 208 | 96 | 96 | 96 |

优先评估 [MojoShader 的 HLSL 输出](https://github.com/icculus/mojoshader/blob/d4b40d87737d770fd62f256f9e718a65d223504f/mojoshader.h#L692-L695)。在 build/translator-research 内以 MSVC 编译，仅启用 HLSL。对未注册且字节码新出现的 598 个样本调用 MOJOSHADER_parse，D3DCompile 的 vs_5_0 或 ps_5_0，再用 D3D11 WARP 创建对象。原版工具有 16 个 VS20 样本因常量别名宏末尾的分号无法编译。在本地临时副本去掉分号后全部通过。未执行实际绘制，未接入生产包。工具为 zlib 许可，发布前须单独核对原始资产和衍生产物的分发权限。

备选 [Microsoft ShaderConverter](https://github.com/microsoft/D3D9On12/blob/8edda2de8a2118eaeb900a4daaa3a306e4021deb/ShaderConverter/Inc/ShaderConv.h#L868-L907) 需额外的光栅状态、输入布局、签名及 DXBC 封装。[dxbc-spirv](https://github.com/doitsujin/dxbc-spirv/blob/2ecf5bc90a18faf8ed54d2e54f5bb973fdfc445f/tools/dxbc_compiler.cpp#L250-L262) 与 [vkd3d-shader](https://github.com/wine-mirror/wine/blob/wine-11.0/libs/vkd3d/libs/vkd3d-shader/vkd3d_shader_main.c#L2141-L2166) 可作为独立比对来源，经 SPIR-V 生成 HLSL 仍需处理寄存器与阶段接口。三条备选路线仅核对源码。

## 离线转译与绘制验收

[独立 Xmake 工程](../tools/vcs_translate/xmake.lua)使用上节固定版本和 SHA256 校验，prepare.ps1 支持 -Archive 指定本地归档。只对本地可信的原版 VCS 使用。离线程序和生成的衍生文件不随游戏分发。按以下顺序在仓库根目录执行，批处理输出目录必须不存在。

    ./tools/vcs_translate/prepare.ps1
    xmake -P build/vcs_translate vcs_translate
    xmake -P build/vcs_translate vcs_link
    xmake -P build/vcs_translate vcs_draw
    python -B scripts/shader_translate.py --out build/vcs-batch --compiler build/vcs_translate/vcs_translate.exe
    $vs = Get-Item build/vcs-batch/infected_vs30/b5cd294a*.hlsl
    ./build/vcs_translate/vcs_link.exe $vs.FullName build/vcs-batch/infected_ps30 build/vcs-batch/linked
    ./build/vcs_translate/vcs_draw.exe build/vcs-batch/infected_ps30
    ./build/vcs_translate/vcs_draw.exe build/vcs-batch/infected_ps30 ($vs.FullName -replace 'hlsl$','bin') build/vcs-batch/linked

[批处理](../scripts/shader_translate.py)按程序解析 v6 别名，keys.json 用 DX9 字节码摘要关联全部缺失编号。shared 只表示原版字节码和已登记编号相同。inventory.json 保留 VCS 和表摘要，compile.json 记录编译器摘要、计数与失败项。遇到跳过或编译缺口返回 1，详情见各目录 compile.log。v4 两个旧程序共 3 键跳过。另有 morphaccumulate_vs30 常量范围超限、parallaxtest_ps30 的 centroid 插值不受支持、showz_vs11 使用 SM1，均未纳入候选。

[绑定适配](../tools/vcs_translate/binding.h)恢复 b0 浮点寄存器和 b1 整数、布尔寄存器，核对纹理维度和槽位，修正 VPOS 半像素以及骨骼索引的字节顺序与归一化。[阶段链接](../tools/vcs_translate/link.cpp)补齐 VS 输出占用的槽位并用反射检查语义、寄存器和分量。[绘制对照](../tools/vcs_translate/draw.cpp)用 DX9 HAL 和 DX11 WARP 比较 32×32 合成输入，要求每通道差异不超过 2/255、覆盖一致且 RGB 非恒色。纯色也返回失败，需另行设计有效样本。真实 VS 模式使用 DX11 半像素视口和三骨骼输入。签名相同仍可能出现伤口开关错配。生产启用还需确认实际材质选择、压缩顶点格式、深度和混合状态，以及每个 PS 对应的 VS 输出布局。

## 组合审计

有 `--log` 和 `--vcs` 时，`summary.observed_vcs` 分开列出同布局命中、仅数字存在、缺失、无法核实。失败和缺失项记录原始静态索引与 VCS 别名目标。保留历史失败样本，修复后用新表重新判定缺失数。数字存在不能证明采样器和参数含义正确。

### 材质来源复核

[material_review.py](../scripts/material_review.py) 将[扫描](shader-scan.md)与材质分析得到的来源异常关联到地图、模型、VMT 依赖、双端采集和注册键。使用同一批 inventory、exec 和 keys。每个 `--trace` 指向一个非空 JSONL。地图局部覆盖无法消歧时只记 ambiguous_scope。脚本对已采集但未登记的 DX9 组合返回失败，另查 dx9_unverified 和每项原始诊断。未采集到的动态引用不能据此排除。

```powershell
$o='build/parity-audit'
New-Item -ItemType Directory -Force $o | Out-Null
python -B scripts/shader_scan.py --out $o/inventory.json
python -B scripts/shader_audit.py --vcs build/windows/x64/release/game/hl2/shaders/fxc --keys $o/keys.json --out $o/audit.json
python -B scripts/material_exec.py --inventory $o/inventory.json --audit build/campaign-audit.json --vcs $o/keys.json --output $o/exec.json --candidates $o/candidates.txt
$traces=Get-ChildItem build/test-results/pair-*/dx*/render-*.jsonl -File | Where-Object Length -gt 0 | Sort-Object FullName | ForEach-Object { '--trace'; $_.FullName }
python -B scripts/material_review.py --inventory $o/inventory.json --modeled $o/exec.json --vcs $o/keys.json --out $o/review.json @traces
```

### 注册表与日志

构建 `dx11_sm5` 后在仓库根目录运行。可用 `--table` 指定其他配置的 `native_sm5_table.h`。无原版内容时省去 `--vcs`、`--keys`、`--approved`，仍可核对源码和注册表。

```powershell
python -B scripts/shader_audit.py --vcs build/windows/x64/release/game/hl2/shaders/fxc --keys build/vcs-keys.json --approved build/registered-vcs.json
python -B tests/renderlab/test_shader_migration.py
```

给[审计工具](../scripts/shader_audit.py)追加 `--log <game.log> --log <console.log>` 可核对同一次 `-dx11tracepasses` 采集。VS 动态索引 -1 按原生查询路径归零。日志不可读、没有组合记录、实际命中键缺失或冲突、注册表混用阶段、索引越界等情况返回失败。日志命中只证明使用过相应键，渲染提交失败仍由双地图或实机脚本独立检查。

- 报告中的 `missing_details` 为仍未登记的键。`failed_pass_keys` 列出失败绘制涉及的两个阶段，包含首个日志路径、行号和完整组合参数，便于复查修复前的样本。保留值为零的参数，例如地表的 DETAIL_BLEND_MODE=0 仍会采样细节纹理。已有键也可能因为另一阶段缺失而出现在失败列表。
- `build/shader-audit.json` 按 `fxctmp9/*.inc` 的静态与动态 GetIndex 权重和维度范围审计，校验混合进制步长。源映射取自 PC 的 `stdshader_dx9_20b*.txt` 和 `stdshader_dx9_30.txt`。递归跟踪 include，并按 [fxc_prep.pl](../src/devtools/bin/fxc_prep.pl) 过滤 PC、SFM 和 Shader Model 条件。SKIP 只解释受支持的表达式，保留未解析项。缓存约束化简结果，避免完整展开排列组合。
- `allowed` 表示源码独立闭合时的合法数量。公共头引用未声明量时列入 `absent`，单列按零估算的 `projected_if_absent_zero`。不能把投影作为真实覆盖分母。解析失败项见 `problems`，明确违反 SKIP 的注册键见 `excluded_by_rule`。
- [VCS 校验工具](../scripts/shader_vcs.py)依照[格式定义](../src/public/materialsystem/shader_vcs_version.h)和[原版 FindCombo 与块解包](../src/materialsystem/shaderapidx9/vertexshaderdx8.cpp)读取 v6 表、静态别名及 LZMA、bzip2、原始块中的动态编号。只保留索引和文件摘要。`--keys` 输出与 .inc 总量和动态步长匹配的程序，按 `groups[str(aliases.get(str(static), static))]` 查动态编号数组。键值已换算为 GetIndex 偏移。这个文件表示原游戏包内实际存在的键，包含本次未迁移的组合。
- `--approved` 输出原生注册键与上述表的交集，剔除越界和明确 SKIP，格式为 `[[program, static, dynamic], ...]`。可用作下一步生产筛选的输入。此表不包含无法核实的程序，不能自动删除未收录条目。增加 `--strict` 会在仍有冲突或注册键缺少匹配 VCS 证据时返回非零。报告中的 `vcs_warning` 表示同动态步长、更大的静态空间，仅核对数字存在性，不能据此确认参数语义。

### 需人工复核的情况

在隔离 PC 样本中，`depthtodestalpha_ps20b` 和 `depthtodestalpha_vs20` 只有 .inc，未找到清单来源或 VCS。`infected_ps20`、`infected_ps20b`、`infected_ps30` 和 `infected_vs30` 的 VCS 静态空间更大。另有 `showz_vs11` 不在当前编译清单内，`spritecard_vs20` 与三个 `worldtwotextureblend` 像素程序出现未加美元符号的 SKIP 变量。这五项按 VCS 确认数值键。实测 `blurfilter_ps20b` 源规则投影为 14，VCS 有 20，故保留独立统计。不能用 VCS 总数推断 C++ 可达数量，亦不能仅凭字节码存在认定等价。

### Infected 静态空间复核

[专项工具](../scripts/shader_infected.py)从同一 VCS 目录读取四个程序。可重复传入 `--log`，仅统计 `DX11: submitted`。省略日志时仅跑零值、单维开关、手电筒与细节纹理及眼睛发光等对照。按[材质决策](../src/materialsystem/stdshaders/infected.cpp)对应的 .inc 权重解码参数，用 SDK FXC 重编同一份原版 DX9 源码。PS20 按 fxc_prep.pl 使用 ps_2_b 目标并保留 SHADER_MODEL_PS_2_0 定义。

```powershell
python -B scripts/shader_infected.py --log build/test-results/map_5f93d75577cb-shaderapidx11/console.log --out build/infected-cross.json --strict
```

该日志样本与对照合计 46 个不同键。46 个键的 CTAB 名称、寄存器类别、起点、数量及 DCL 声明都相符。去除注释后，仅 4 个对照键指令摘要相同，日志实际提交的 10 个键均不相同。例如 PS30[2940,2] 开启 DETAILTEXTURE、BURNDETAILTEXTURE、EYEGLOW 并取 NUM_LIGHTS=2。报告保留宏、双方绑定、声明、指令摘要及编译警告数。原版字节码仅在内存中解包。仅凭本对照无法区分编译器、编译参数与源码变化的影响，也不能证明像素一致。

| 程序 | .inc 总量 | VCS 总量 | 第一个额外静态偏移与 [0,0] 对照，动态编号均为 0 |
| --- | ---: | ---: | --- |
| infected_ps20 | 320 | 1280 | 缺少 ColorLookupSampler 等绑定 |
| infected_ps20b | 3840 | 15360 | 缺少 ColorLookupSampler 等绑定 |
| infected_ps30 | 7680 | 122880 | 缺少 BaseTextureSampler 和 AmbientOcclusionSampler 等绑定 |
| infected_vs30 | 32 | 64 | 顶点声明和环境光、灯数常量不同 |

以上总量含动态编号。额外高位不可直接取模，`higher_offsets` 保留各倍数偏移的样本。布局不同、绑定或指令不一致时 `--strict` 返回 1，本次符合预期。该工具不会放宽主审计的 `--approved` 条件。

## 复用实机日志

每次修复先核对受影响的键和阶段接口。直接复用已有的失败日志和提交日志，避免因补充组合反复启动所有地图。以下命令按当前生产表重新检查历史路径。

```powershell
$logs=(Get-ChildItem build/perf/campaign-visual-nativehq02-c*/console.log).FullName
$flags=foreach ($log in $logs) { '--log'; $log }
python -B scripts/shader_audit.py @flags --out build/observed.json
python -B scripts/check-shader-pairs.py --out build/pairs.json @logs
```

[配对检查](../scripts/check-shader-pairs.py)以唯一程序和组合为单位，读取 FXC 生成头文件中的签名，逐项比较 PS 使用的分量与 VS 输出的语义、索引、寄存器和类型。输出文件须为新路径。仅覆盖日志中成对出现的绘制，空 PS 的深度路径另验。对缺少的程序、不同输入和输出均保留首行位置。无法证明纹理实际绑定、网格和像素等价。再按每类风险选择代表地图。只有正式冻结或明确要求时才重复全路线。

## 离线迁移

Windows SDK x64 FXC 从 PATH 或 Windows Kits 定位。使用[迁移工具](../scripts/shader_migrate.py)仅生成隔离候选，默认样例包含清屏、屏幕复制、无光照、胶片颗粒等 VS 和 PS。可指定多个 `程序名:静态偏移:动态编号`，无后缀时为零。建议传入上一步原版键表。

```powershell
python -B scripts/shader_migrate.py --keys build/vcs-keys.json
python -B scripts/shader_migrate.py --keys build/vcs-keys.json --out build/clear-check bufferclearobeystencil_vs20:1:0 bufferclearobeystencil_ps20b
python -B scripts/shader_migrate.py --keys build/vcs-keys.json --batch build/shader-audit.json --jobs 4 --out build/missing-check
python -B scripts/shader_migrate.py --keys build/vcs-keys.json --batch build/registered-vcs.json --family bufferclearobeystencil --jobs 4 --out build/clear-check
```

`--batch` 可以重复指定，接受审计报告的 `missing` 数组、形如 `[["program",0,0]]` 的 JSON 键表或组合分析器输出的逐行 `program:static:dynamic` 文本（扩展名 `.txt`）。合并命令行和文件中的键后去重。指定空清单会输出零项，避免误跑示例。`--family` 可重复指定，精确匹配去掉 `_vs20`、`_ps20b` 等阶段后缀的程序名。`--jobs` 限定并行编译数，默认最多 8 个。大清单先按程序族筛选。

`summary` 汇总选中数、编译数、缓存命中数、失败数和唯一字节码数量，`families` 分族统计。`candidates` 仅保留成功项。失败键留在 `errors`，同一批的其他程序继续执行。清单在批次结束后一次写入，生产包只读取 Xmake 的注册表和 FXC 头文件。候选目录与生产包独立。

`build/shader-candidates/manifest.json` 记录依赖、原始键、寄存器、待核对 SKIP、候选源码和 DXBC。输入源码、依赖、编译参数及 FXC 摘要决定缓存键，复用前核对字节码摘要。内容相同的 DXBC 只保留一份。失败写入 `errors` 并返回非零。

转换范围包括常用简单结构、标量与向量 c 寄存器、分离的纹理和采样器、二维与立方体采样、显式梯度、VS 输出位置、PS 目标和无雾无色调映射的 FinalOutput。复用[原生公共定义](../src/materialsystem/shaderapidx11/sm5/source.hlsli)处理裁剪、像素中心和 Alpha 测试。复杂宏、矩阵数组、未映射寄存器和特殊输出仍需专项迁移。候选保持原版插值语义，接入前需配对反射 VS/PS 接口、验证常量布局和资源绑定、通过离屏像素及双端场景对照。脚本不会修改生产 SM5 表，也不会启动游戏。
