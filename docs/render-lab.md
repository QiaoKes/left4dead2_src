# Render Lab 基础版

`./scripts/check-renderlab.ps1` 使用 WARP 离屏运行 [warp.cpp](../tests/renderlab/warp.cpp)。独立探针创建 64×64 的 `BC5_UNORM` 纹理，每个 4×4 压缩块指定两个通道的端点。[lab.hlsl](../tests/renderlab/lab.hlsl) 读取纹理，按冻结 DX9 `common_ps_fxc.h` 的 ATI2N 分支重建法线。CPU 逐像素核对通道顺序、Z 和 Alpha。仅给定单位圆内输入，圆外行为需另行对照。默认写入 `build/test-results/<Run>/frames.bin` 与 `manifest.json`，后者标明 `standalone_bc5`。

`-Hardware` 选择硬件，`-WithTests` 附加渲染 GTest 和 Python 用例。需要启用 `game` 与 `tests`。双端工厂检查要求 `CMaterialSystem::Connect` 使用的五个正式接口和引擎另查的 `DebugTextureInfo001` 全部可用并拒绝旧预览版本。缺少任一正式接口时检查失败。

[Unlit 离屏用例](../tests/render/native_unlit_tests.cpp)在 WARP 设备上读取生产 SM5 表，使用与正式 DLL 相同的输入布局、纹理存储、常量与网格提交。两张纹理按 A、被 Alpha 丢弃的 B、B、A 的顺序绑定，比较内部采样点的 UV、BGRA、Alpha 和恢复后的像素。该用例未调用材质系统和 Present。

独立探针只覆盖离屏设备、BC5 读取和计算结果，无法证明游戏材质等价。2.2 需在设备初始化后按 `DecalModulate_dx9` 的顶点 Alpha、压缩与快速顶点纹理组合对照快照和动态网格。2.4 需把生产法线解码加入离屏对照，另验资源上传和采样。

保留设备、计时、读回和可选捕获代码。原增强专用 32 项、黄金图、HTML 报告和性能门槛只适用于冻结版本 `a2468fb`。基础版离屏验证结果见[进度页](progress.md#当前状态)。

## 高画质阴影

[NativeShadowPixel](../tests/render/native_shadow_pixel_tests.cpp) 在 WARP 上使用生产纹理存储、采样器和深度偏移计算。验证 NV_NULL 与 D16、D24 配对，深度写入、解绑、清除、读写冲突、遮挡边界以及 PCF、普通采样、Fetch4。测试着色器按构建规则离线编译。实机另从 mat_configcurrent 核实设置，从固定机位核实手电投射和阴影。

## 输入级回放与校验

[输入级回放](../scripts/input_replay.py)向[离屏测试](../tests/render/native_input_replay_tests.cpp)送入几何、纹理、常量和绘制状态，DX9 HAL 使用隔离目录中的原版 VCS，DX11 WARP 使用当前构建的着色器包、输入布局、纹理存储、常量和网格提交。先构建 render_tests。无需启动游戏，需要本机 DX9 硬件设备。样本中包含原版字节码的 packet.bin 只在本地使用。

```powershell
xmake build render_tests
python -B scripts/parity_validator.py --out build/test-results/unlit-check --replay tests/renderlab/fixtures/unlit.json tests/renderlab/fixtures/unlit_quad.json tests/renderlab/fixtures/state.json --program vertexlit_and_unlit_generic
python -B scripts/infected_replay.py --out build/test-results/infected-check
$p='build/test-results/pair-menu04'
python -B scripts/input_replay.py --menu-probes $p --out build/test-results/menu-input
python -B scripts/parity_validator.py --out build/test-results/menu-check --traces "$p/dx9/render-dx9.jsonl" "$p/dx11/render-dx11.jsonl" --color "$p/dx9/main.jpg" "$p/dx11/main.jpg"
```

[统一校验器](../scripts/parity_validator.py)按程序名前缀筛选输入样本，选空报错。可多次追加 `--color 参考图 候选图` 和 `--depth 参考图 候选图`，各自按帧顺序比较。新目录中的 summary.json 记录状态差异、像素统计或输入包与构建摘要。退出码 0 表示选中检查一致，1 为执行错误，2 为检测到差异。默认无容差，画质提升由开发者单独复核。

现有[三角形](../tests/renderlab/fixtures/unlit.json)和[四边形](../tests/renderlab/fixtures/unlit_quad.json)覆盖单纹理 Unlit 的两个变体。[状态样本](../tests/renderlab/fixtures/state.json)还检查 sRGB、混合、寻址边界、索引偏移、深度和模板的跨绘制影响。DX11 读回 D24S8，深度允许 1 个整数码。DX9 通过后续绘制的颜色验证深度和模板。菜单探针根据旧日志生成合成几何和纹理，只验证索引偏移、存储格式和采样假设。

导入 DX9 绘制使用 `input_replay.py --trace 文件 --frame 帧号 --draw 绘制号 --sidecar 配套文件 --out 新目录`。配套 JSON 需要 traceSHA256、frame、draw、size、vertices（xyz、BGRA、UV）、indices、texture（名、宽、高）、rgba 十六进制、mips=1、clearRGBA=[0,0,0,0]、clearDepth=1、clearStencil=0。历史 JSONL 缺少几何和纹理内容，不能单独重建输入。完整场景需要另采配套输入。

[感染者对照](../scripts/infected_replay.py)调用[专用测试](../tests/render/native_infected_tests.cpp)，将本地原版 VS30、PS30 和独立 SM5 包用于相同的 32×32 合成场景。比较基础、血液、细节、伤口、深度裁剪和投影阴影，要求每个通道误差不超过 1/255。输出目录保留散列、双端 BGRA 和 results.tsv。原版字节码仅供本地验证。

NativeShadowPixel 在 WARP 上往返移动遮挡边界，按独立八点采样公式检查 D16、D24、噪声旋转、投影除法、远平面、衰减和三种过滤模式。它验证采样和资源切换，实景中的阴影闪烁仍需连续帧对照。

## 双端采集

只在隔离目录使用。诊断构建和普通构建共用本地输出，先结束当前采样再切换暂存目录。要记录 GPU 命令，先在 `build/tools/renderdoc/RenderDoc_1.47_64` 准备 x64 RenderDoc 1.47 的 renderdoc_app.h 和 renderdoc.dll。只采集文本可省略 SDK。用 PowerShell 7，Python 需 NumPy、Pillow。

```powershell
xmake f -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y --render_capture=y
xmake build launcher_install
./scripts/capture-render-pair.ps1 -Run menu01 -Start 60 -Frames 2 -Gpu
./scripts/capture-render-pair.ps1 -Run light01 -Scene installed_world -Shot installed_world_light -High -Frames 1 -Gpu
```

[脚本](../scripts/capture-render-pair.ps1)依次启动手动 DX9 和默认 DX11。两个进程均使用 `-localbaseline -insecure -rendercapture`，菜单固定同一背景。地图用例在指定的 jpeg 命令前设置 mat_lab_capture_ready，帧开始时才允许采集。Start 为最早帧号。可用 `-Material` 限定大小写敏感的材质名子串。指定镜头后，脚本只运行到该截图完成。已有可复用的 DX9 截图时，使用 `-Dx11Only` 只生成候选端，另行核对参考端配置和镜头。文本窗口从首次命中算起，GPU 窗口从首个符合帧号和镜头条件的帧算起，过滤时需要用标记核对帧号。每次最多 8 帧、4096 次选中提交。记录上限溢出应缩小范围。

输出在 `build/test-results/pair-<Run>`。核对模块摘要、启动参数、截图和日志。DX9 与 DX11 的 JSONL 都记录 Source 侧状态。[对照器](../scripts/compare-render-captures.py)按相对帧配对，按材质、Pass、几何参数和纹理名对齐，输出 `diff.json`。未配对绘制保留在报告中。首个常量差异附寄存器、原始位和 float4。仅比较公共寄存器区间，另列各端长度。索引起点可能因缓冲区分配而不同，结合内容再判断。相同机位仍需复核角色位置、时刻、曝光和贴图。文件不同会触发脚本报错并保留证据。

## 连续帧输入回放

[双端日志对照](../scripts/compare-render-captures.py)可追加 `--material brickwall --shader bump`。先对齐完整序列，再按同一侧材质与 VS 或 PS 名称筛选，忽略大小写。无命中返回 1。JSON 的 firstDifference 记录首个状态或顺序差异。同帧唯一未配对键的 reorderCandidate 只提示可能换序，仍计差异。日志差异和首个颜色差异分别报告。

[Unlit 连续帧](../scripts/sequence_replay.py)追加 `--per-draw` 会在每次提交后额外读回，不改变帧内清除时机。按提交顺序查找首个颜色超差，即便后来被覆盖也会返回 2。report.json 的 firstDrawError 提供帧、绘制、材质、包和读回序号，failed 仍表示帧末空间或帧间超差。report.html 内嵌参考、候选、误差图和局部放大。每次绘制约需宽 × 高 × 12 字节读回文件，仅对选定序列使用。

[图像对照](../scripts/render-diff.py)可追加 `--html build/attachments.html`，配合 `--output` 使用新路径。D24S8 在 planes 下分列深度和模板的空间、帧间误差，firstDifference 是从零开始的输入对序号。仅当两端均有对应附件才能对比。原版 DX9 HAL 回放只读回颜色，DX11 的 D24S8 另按样例预期校验，不能据此判定双端深度一致。

使用上面的采集构建和隔离目录。增加 `-Inputs` 只启动手动 DX9，将几何、纹理和状态写到同一行，支持 2 到 120 帧。每次换新目录。普通双端捕获仍限 8 帧。离线回放先构建 render_tests，默认 WARP，加 `--hardware` 使用原生硬件 DX11。

```powershell
./scripts/capture-render-pair.ps1 -Run fonts -Inputs -Start 1 -Frames 60 -Material __fontpage
$trace='build/test-results/pair-fonts/dx9/render-dx9.jsonl'
python -B scripts/sequence_replay.py $trace --frames 60 --require-motion --hardware --out build/test-results/font-run
python -B scripts/font_reference.py $trace build/test-results/font-run --out build/font-reference.json
./scripts/capture-render-pair.ps1 -Run bodies -Inputs -Start 1 -Frames 60 -Scene installed_world -Shot installed_world_light -Material models/infected/common/l4d2/bpf_
python -B scripts/infected_sequence.py build/test-results/pair-bodies/dx9/render-dx9.jsonl --material models/infected/common/l4d2/bpf_tanktop_jeans04 --frames 60 --hardware --out build/test-results/body-run
```

[Unlit 回放](../scripts/sequence_replay.py)按原始提交顺序执行同帧的选中绘制，保留 RGBA8 单层纹理、重基址索引及原始常量位。菜单触发一次切换。几何和纹理按内容存储，重复图像指向先前帧和绘制。默认逐通道零容差，空间或帧间差超过阈值时返回 2，保留 report.json、误差边界、原始读回和包摘要。即使零容差失败，仍可对符合条件的字体四边形使用[独立线性混合计算](../scripts/font_reference.py)复核。两个结果分别记录。

[感染者回放](../scripts/infected_sequence.py)只验证选中材质每帧的同序号提交，支持指定无蒙皮 VS30 和 PS30 细节分支，保留四槽纹理及 mip 链。地图采集会转动镜头。实际材质和可见性随场景变化，使用实录中的完整材质名，重复材质可指定从零开始的 `--occurrence`。相同序号不保证同一个实体。缺帧、所选绘制不支持、任一帧全黑或整个序列无变化都不能通过。`--tolerance 1` 表示空间及帧间差分各通道最多允许 1 个整数码。

两个回放器每帧从清空的附件开始，未复原完整场景、跨帧历史、实景手电阴影贴图或其他未捕获的 Pass。包内原版纹理和字节码仅供本机测试。结束后按下文恢复普通构建。

## 离线回放与图像对照

### 材质事件回放

使用上文双端采集构建和本机 RenderDoc 1.47。普通双端脚本遇到状态差异会报错并保留输出，先确认进程正常退出、未超预算且帧数正确。单绘制回放从帧起点重放前序命令，并保存该绘制绑定的 PS 二维纹理。下例目录须为新目录。

```powershell
./scripts/build-render-replay.ps1
./scripts/capture-render-pair.ps1 -Run water02 -Scene effects_water -Shot effects_water_shore -High -Gpu -Material water -Frames 3 -Dx11Only
./scripts/replay-render-frames.ps1 build/test-results/pair-water02/dx11 build/water02-replay
python -B scripts/replay_material.py build/test-results/pair-water02/dx11 build/water02-replay --material liquids/water_swamp_m2 --shader water_ps20b --slots 0 1 7 --out build/events-water
python -B scripts/replay_material.py build/test-results/pair-water02/dx11 build/water02-replay --material particle/water_splash/water_splash --shader spritecard_ps20b --slots 0 --out build/events-splash
./scripts/capture-render-pair.ps1 -Run light04 -Scene installed_world -Shot installed_world_floor -High -Gpu -Frames 3
./scripts/replay-render-frames.ps1 build/test-results/pair-light04/dx11 build/light04-replay
python -B scripts/replay_material.py build/test-results/pair-light04/dx11 build/light04-replay --material concrete/concrete_floor_02 --shader flashlight_ps30 --slots 7 --out build/events-shadow
```

[事件工具](../scripts/replay_material.py)核对连续帧、RDC 摘要、唯一绘制标记和输入尺寸。每帧须有对应提交。report.json 单列 RGB 无变化的帧，全部无变化返回 2。visibleFrames 表示绘制当时改变 RGB，后续绘制仍可能覆盖。绑定纹理不保证每个像素都采样该纹理。原始纹理和采集仅留本机。

### 动态对照

按上文启用采集构建。转角限定两个机位，逐帧增加 1°，支持 3～8 帧。烟火场景保留爆发前截图，要求三次实体创建成功且日志无未知粒子。固定 30 步、曝光和颗粒不保证两次运行中的粒子、角色或贴花相同。每组运行后检查 diff.json 和帧数。

```powershell
./scripts/capture-render-pair.ps1 -Run sweepwater1 -Scene effects_water -Shot effects_water_shore -High -Gpu -Material water -Frames 6 -Sweep
./scripts/capture-render-pair.ps1 -Run sweeplight1 -Scene installed_world -Shot installed_world_floor -High -Gpu -Frames 6 -Sweep
./scripts/capture-render-pair.ps1 -Run fx03 -Scene dynamic_fx -Shot dynamic_fx -High -Gpu -Frames 8
foreach ($run in 'sweepwater1','sweeplight1','fx03') {
    ./scripts/replay-render-frames.ps1 "build/test-results/pair-$run/dx11" "build/$run-replay"
}
$water='build/test-results/pair-sweepwater1/dx11'
$light='build/test-results/pair-sweeplight1/dx11'
$fx='build/test-results/pair-fx03/dx11'
python -B scripts/replay_material.py $water build/sweepwater1-replay --material liquids/water_swamp_m2 --shader water_ps20b --slots 0 1 7 --out build/sweep-water
python -B scripts/replay_material.py $light build/sweeplight1-replay --material concrete/concrete_floor_02 --shader flashlight_ps30 --slots 7 --out build/sweep-shadow
python -B scripts/material_temporal.py build/sweep-water --trace "$water/render-dx11.jsonl" --out build/sweep-water/reprojected.json
python -B scripts/material_temporal.py build/sweep-shadow --trace "$light/render-dx11.jsonl" --out build/sweep-shadow/reprojected.json
python -B scripts/replay_material.py $fx build/fx03-replay --material particle/smoke1/smoke1 --shader spritecard_ps20b --slots 0 --out build/events-smoke1
python -B scripts/replay_material.py $fx build/fx03-replay --material particle/fire_burning_character/fire_env_fire --shader spritecard_ps20b --slots 0 --out build/events-fire_burning_character
python -B scripts/replay_material.py $water build/sweepwater1-replay --material particle/water_splash/water_splash_streak --shader vertexlit_and_unlit_generic_ps30 --slots 0 --coverage --out build/streak-review
python -B scripts/replay_material.py $fx build/fx03-replay --material particle/pebble1/particle_pebble_1 --shader spritecard_ps20b --slots 0 --coverage --frames 7135 7140 --out build/burst-review
```

单点复核用 `build/tools/render-replay/replay.exe build/test-results/pair-sweepwater1/dx11/renderlab_capture.rdc build/streak-pixel1 9315 --pixel 591 260`。按本次事件号和目标坐标调整，查看 draws.tsv 的 pixel 行。空记录表示没有该事件的像素历史。仅用于单采样颜色目标。

短时特效的 `--frames` 使用本次 frames.json 中的实际起止帧号，含两端，区间内仍要求每帧都有提交。`--coverage` 需重建 replay.exe，结合顶点着色后的裁剪坐标、绘制前 D24 和 GPU 计数器分类。零通过样本且存在像素着色调用时保留 unresolved。

[时序分析](../scripts/material_temporal.py)用相机矩阵和深度重投影，筛选前后亮度增量差不超过 1、中间与两侧均相差至少 8 的点。仅用作定位线索，水纹、光源和遮挡变化均可能触发。对照截图须另行排除 HUD、角色和贴花。

### 离线工具构建

[构建脚本](../scripts/build-render-replay.ps1)首次使用加 `-FetchHeaders`，下载并校验 [RenderDoc v1.47 回放头文件](https://github.com/baldurk/renderdoc/tree/v1.47/renderdoc/api/replay)。独立工具按该版本头文件用 MSVC C++17 编译，游戏继续用 C++23。只打开本地生成的 RDC。回放不启动游戏。

```powershell
./scripts/build-render-replay.ps1 -FetchHeaders
$p='build/test-results/pair-menu01'
./scripts/replay-render-frames.ps1 "$p/dx11" "$p/sequence"
$exe='./build/tools/render-replay/replay.exe'
& $exe "$p/dx11/renderlab_capture.rdc" "$p/single" 59
& $exe "$p/dx11/renderlab_capture.rdc" "$p/range" 59 1067
python -B scripts/render-diff.py --reference "$p/dx9/main.jpg" --candidate "$p/dx11/main.jpg" --output "$p/menu.json"
```

[连续帧脚本](../scripts/replay-render-frames.ps1)按标记检查连续性，保存 `frames.json` 和每帧的 `draws.tsv`。示例事件号只适用于对应录制，实际从 TSV 按 f、d、p 查帧、绘制和 Pass。单个事件和区间均先重放必要的前序命令，导出首个绘制前和末个绘制后的颜色与深度附件。默认只选最后一次绘制，`--frame` 选择所有绘制。回放只能重现已录制的 DX11 命令。DX9 使用文本和截图对照。

[图像工具](../scripts/render-diff.py)两端分别按帧顺序传入等长文件列表。优先用相同格式的无损 DDS，D24S8 按整数深度和模板分开，浮点附件不裁剪。记录每通道绝对误差、变化像素数、99 分位、最差 64×64 区域和相邻帧变化量的差异。拒绝不同尺寸、不同格式和非有限值。JPEG 仅用于定位。两个 Python 对照器返回 0 表示所比较的内容相同，2 表示检测到差异，1 表示输入或执行错误。

## 高画质战役路线

恢复普通构建后再验收，诊断产物禁止打包。

```powershell
xmake f -y -p windows -a x64 -m release --game=y --tests=y --sdk_checks=y --render_capture=n
xmake build
xmake test -v
./scripts/run-campaign-review.ps1 -Run high01 -Full -High
./scripts/run-campaign-review.ps1 -Run high01
```

日常优先[复用实机日志](shader-migration.md#复用实机日志)，然后用 `./scripts/check-campaign-visual.ps1 -Run focus01 -High -Quick -Maps c6m2_bedlam,c4m5_milltown_escape,c14m2_lighthouse` 在单进程验证感染者深度、窗户和灯塔场景。根据实际失败类型调整地图。全战役脚本不传路线时只离线复核原始日志和图像。使用 `-Campaign 3,4 -High` 可单独跑相关战役，缺其他战役时完整报告仍会提示缺项。中断后同构建用 `-Full -High -Resume`，模块或配置改变应换 Run。每图只留出生和移动转向后两张截图，记录实际位移、深度阴影设置、设备提交、失败、拒绝和进程退出。报告位于 `build/test-results/campaign-<Run>`。检查黑白屏、异常洋红和运动告警。此路线不覆盖完整通关、创意工坊与联网。
