# DX11 画质功能验收记录

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `dd02170` 或所述提交查阅。当前入口见[基础版索引](README.md)。

Windows x64、MSVC、C++23、Xmake。2026-12-13 的第二阶段只验证了显式声明的刚性道具 PBR，第三阶段的[单层世界材质](#街道庭院单层世界表面)和[无包光照](#无包光照跨战役对照)分别记录。全游戏交付范围见[画质计划](visual-upgrade.md)，测试包生成和四档参数见 `git show dd02170:docs/performance.md`。以下证据目录均相对于本机 `build/perf/`，原始资源和日志不随 Git 分发。

## 实机光照与全战役快检

先按 [Render Lab](build.md#render-lab) 跑离屏和单测。实机只用隔离的 Release 目录，保留原版 VPK、地图和导航，关闭其他客户端。以下命令需要 PowerShell 7、Node 和装有 NumPy、Pillow 的 Python。每轮使用新编号。

~~~powershell
./scripts/stage-campaign-maps.ps1 -MapSource 'D:/Games/Left 4 Dead 2'
./scripts/run-lighting-review.ps1 -Run light01 -Python python
./scripts/run-campaign-review.ps1 -Run full01 -Full -Python python
~~~

第三条仅用于候选构建的全量覆盖。日常先离线重算报告，参数或算法变更优先用 Render Lab，实机只补缺失证据。第一条可选。将示例路径替换为原版根目录，只补齐 57 图对应的 BSP、NAV、LMP 和排除清单。遇到同名异版文件停下，保留原件。后两条均可加 `-PlanOnly`。光照脚本输出计划，战役脚本还检查实际资源。游戏采集串行执行，离线报告可独立重算。

### 3.5 固定曝光与单项对照

编排器（`../scripts/lighting-review.cjs`）复用 Source TestScript 模板（`../tests/runtime/lighting_sources.txt`），按档 0、档 3 各启动一次，每次从街道换到沼泽。使用空增强包目录、1280×720、曝光 1、SMAA 0。两档都用 `-dx11testnograin` 消除随机颗粒，必须同时有本地基线、非安全模式和测试脚本。以日志中的曝光、阴影深度、颗粒关闭和合成回执为准。地图机位与测试灯只存在于测试脚本中。

- 单独采集可用 `-Quality 0` 或 `-Quality 3`，双档只采集可用 `-CaptureOnly`。整档包含材质、探针等启动期状态，必须分别启动。
- 仅在 `-dx11test -localbaseline -insecure -dx11quality 3 -dx11smaa 0` 且增强项齐全时可使用 `dx11_test_gtao`、`dx11_test_ssgi`、`dx11_test_ssr`、`dx11_test_ibl`、`dx11_test_shadow`，取值 0 或 1。关闭 IBL 同时抑制依赖它的 SSR。shadow 只切投影阴影过滤。用 `dx11_test_view 0..14` 切换分项，0 恢复正常画面。`dx11_test_reset_history` 单独清历史。每次变更需在下一次主视图合成收到 `DX11_TEST` 与 `history=0`。
- 自动评审（`../scripts/review-lighting.py`）逐图核对构建、机位、尺寸、哈希和开关恢复。比对点灯、撤灯、手电、横移、转向、切镜与回位。横移和转向只作序列观察。单项统计用相同状态的重复截图估算背景变化，剔除左侧提示区和底部 HUD。手电确认开启后再单独比对阴影过滤。分项 11～13 保持同一视图，在点光和手电确认开启后依次抓取开启、关闭、恢复三帧。扣除恢复残差，再定位重复出现的同向变化，不能按显示亮度推断实际命中率。
- 报告位于 `build/test-results/lighting-light01/report.html` 和 `results.json`。退出 1 表示证据无效，2 表示发现黑白屏等硬错误。退出 0 表示报告可评审。仍需看正常图、最明显的变化区域和运动恢复，记录收益、持平或退化。稀疏截图无法排除逐帧拖影。

### 3.7 批量回归

[战役入口](../scripts/run-campaign-review.ps1)按 14 个战役各启动一次，档 3、SMAA 2、无增强包。用 `map ... coop` 进入首图，后续按顺序 `changelevel`。逐图等加载检查点，取出生与移动转向后两帧，核对位姿、截图、设备、模块和退出码。全量共 57 图、43 次换图、114 帧。每个战役分别保留同一进程的 CPU、最忙 3D 引擎、内存和显存采样，峰值含加载时间。Present 逐窗口保留 P50 与 P99，含垂直同步和换图，不用作稳定帧性能结论。

- 省略 `-Full` 和 `-Campaign` 时只回读现有证据，不启动游戏。可用 `-Campaign 1,3` 先采子集，汇总仍按 57 图检查，缺证时非零退出。创建 `build/perf/campaign-full01.pause` 可在战役边界暂停。移除该标记后用同一编号加 `-Full -Resume` 续跑，保留失败现场，最终重新校验各批证据。更换构建要换编号。
- [战役报告](../scripts/review-campaign.py)生成 `build/test-results/campaign-full01/report.html` 和 `report.json`。黑白屏、缺证和混用构建阻断，移动不足或高饱和洋红区域标为复核。出生点受阻不等于地图加载失败。快速换图不验证安全屋触发和正常合作通关。
- 设置和旧 Mod 在独立 ZIP 上另跑 `check-dx11-profile.ps1`、`check-c1-addon-cycle.ps1`。无画质参数启动仍使用内置档 0，显式档 0 应覆盖保存档 3。保留真实联机、真实订阅与本地样例的边界。

## 第三阶段分项与正常画面复核

本节是[第三阶段通用渲染](visual-upgrade.md#第三阶段通用渲染范围)的复核方法。下文历史编号只证明当时的构建，不能替新增路径签收。每次在隔离目录串行运行，保留同构建、同镜头、同资源与同曝光的正常图。一次只替换一个条件，再在另一战役复核。正常图需单列改善、持平或退化及对应位置。

~~~powershell
pwsh -File scripts/check-visual.ps1 -StockLighting -HighInputs -Scene lighting_sources -Quality 3
pwsh -File scripts/check-visual.ps1 -StockLighting -HighInputs -Scene lighting_sources -Quality 3 -Omit ssgi
pwsh -File scripts/check-visual.ps1 -StockLighting -HighInputs -Scene lighting_sources -Quality 3 -SceneView 5
~~~

以上三条分别用于正常画面、仅关反弹和光源定位。加 `-Swamp` 换到 C3，按需将 `-SceneView` 换成下表编号。分项模式不强制开启对应效果。档 3 可用 `-Omit gtao`、`-Omit ssr` 或 `-Omit shadowfilter` 分别复核。`-Omit pbr` 同时关闭 IBL 和 SSR，不能用来单独归因反射。运动检查选 `lighting_play`，沿用 Director、碰撞和自动曝光。

| 检查对象 | 诊断与判断条件 |
| --- | --- |
| 世界与角色表面 | 分项 2～4（`../src/materialsystem/shaderapidx11/scene_debug.hlsli`）依次看法线、粗糙度和类别。用 `DX11_WORLD_FEATURE` 定位双层、裁剪、SSBump 和平面光照，核对过渡带与投影。用 `DX11_MODEL_INFECTED` 的 `linearMasks` 位 0、1、2 核对主遮罩、细节、伤口。首条日志只代表相应绘制，仍需对动作、肤色、烧灼和贴花做正常画面对照 |
| 动态光与反弹 | 分项 5 对照开灯前、开灯、熄灯。核对 `DX11_MODEL_DYNAMIC` 与 `DX11_WORLD_DYNAMIC`，分开检查刚体、蒙皮和世界受光区。世界增量只在 SSGI 开启且原引擎重建有效平面页时产生，熄灯重建应清除旧区域。分项 12 将反弹放大 16 倍后压缩显示，不能直接计作正常画面增亮 |
| 遮蔽与运动 | 分项 6、9 查看可遮蔽环境项和漫反射接收量，11 查看 GTAO 可见度。核对相机往返、突然关灯、遮挡物移出和切镜，分项 7 检查重投影资格。静态世界可复用历史，移动刷子与模型不应沿用上一帧。可见度下降不代表整块烘焙光都应变暗 |
| 探针与 SSR | 用 `DX11_WORLD_FEATURE probe=1`、`DX11_MODEL_PROBE` 定位候选，分项 8 和 10 核对原反射及其权重。分项 13 是命中置信度，14 是乘置信度的命中辐射，均未计入最终材质权重。将反射物移出画面时应恢复探针。无有效探针、权重为零或粗糙度过高时不应出现替换 |
| 特效与最终输出 | 档 2、3 可在隔离启动参数中加 `-dx11legacyeffects` 对照旧过滤。复用[烟火遮挡](#街道烟火运动遮挡)、[商场玻璃](#商场玻璃与感染者)和 [SMAA](smaa.md) 的取景。检查遮挡物边缘、折射越界、亮点闪烁、明暗适应和 HUD。该开关同时影响粒子、折射及后处理，单独归因仍需相应场景或改动前后构建 |

单元验证见世界材质与光照（`../tests/render/world_lighting_tests.cpp`）、[模型动态光与蒙皮](../tests/render/model_dynamic_light_tests.cpp)和屏幕空间重建（`../tests/render/screen_space_tests.cpp`）。通过这些测试只能确认受测输入下的计算与边界，实机缺少对应绘制时记为未覆盖。

## 无包光照跨战役对照

2026-12-14，Release x64，DX11，1280×720，SMAA 关。[运行命令](build.md#固定视角画面对照)使用独立空包根。下列编号对应 `lighting_sources-vis_<编号>`。每轮四个固定曝光画面和 13 个自动曝光往返画面，光源和人物由测试脚本临时放置。街道实测世界 t10～13、模型 t7 使用线性视图。启动阶段存在部分原生画质命令未识别的提示，以实际纹理绑定和 512×512 投影深度日志为准。

| 地图 | 档 0 | 档 3 | 仅关 SSGI | 仅换回旧阴影 | 分项 5 |
| --- | --- | --- | --- | --- | --- |
| C1 街道 | 7f077a3cfa | 9648bd0c73 | 523162169a | 77609c724b | 1a1ddc1e72 |
| C3 沼泽 | b7a922ecc1 | f4030d8555 | 971c9b495a | 3cf645730a | 3b2e5a9b13 |

~~~powershell
python scripts/compare-lighting.py 7f077a3cfa 9648bd0c73 --html
python scripts/compare-lighting.py b7a922ecc1 f4030d8555 --html
python scripts/compare-lighting.py 9648bd0c73 523162169a
python scripts/compare-lighting.py 1a1ddc1e72
~~~

- **动态光传递。** 两图分项 5 都记录刚体和蒙皮各至少一次 `sources=1`。固定框 [550,275) 至 [676,570) 含少量背景，点亮前、点亮、熄灭的红通道均值分别为 8.99 → 34.71 → 8.97、8.67 → 30.39 → 8.80。数值是调试图的八位码值。只能据此确认点光进入了可供 SSGI 使用的动态漫反射缓冲。正常图本来就有直接光，不能把开灯增亮全部归给反弹。
- **正常画面。** 取点光开启前的 `light_before`，跳过底部 120 行，在其余区域划分 10×10 像素块，先对每块 RGB 取均值，再算两档均值的绝对差。街道中位数 0.19、P95 0.64，沼泽中位数 0.29、P95 1.03，范围 0～255。上述位置大部分画面差异很小，仍有动态背景和提示文字，不能作为画质评分。
- **阴影。** WARP 测试（`../tests/render/screen_space_tests.cpp`）沿深度阶跃每次前进半纹素，新过滤可见度为 1/3、1/2、2/3，旧值为 1/3、2/3、2/3。实机的 `area=1/0` 确认切换。另加 `-NoGrain` 请求关闭胶片，旧版与新版分别为街道 `f89e98dca5/22fcd3db25`、沼泽 `db603d0ecd/fe5a4f711e`。角色动作、曝光和背景波动仍存在。当前常规截图不足以认定两图的阴影或间接光都肉眼明显改善。
- **运动和切镜。** 街道档 0/3 为 `pbr_temporal-vis_3730d77872/d511aaeee9`，沼泽为 `pbr_swamp-vis_7077eff7ae/973ff7341e`。沼泽沿用原生水面设置。另跑 `./scripts/check-visual.ps1 -StockLighting -HighInputs -Scene lighting_play`，加 `-Swamp` 切换地图。酒店 `21f74ac71f`、沼泽 `b3b95c7117` 保留 Director、碰撞、HUD 与自动曝光，前进约 117、85 单位，转身 149°、143°。脚本只检查实际位移、转角和五帧输出，不能替代逐帧拖影检查或真人合作。

## 街道植被与角色光照

在隔离 Release 目录运行以下两条命令。先核对日志中的后端、五次相机位置、结束标志和退出码，再人工对照截图。相机固定，队友编号、姿态和朝向会变化，不能把逐像素差当作画质结论。

~~~powershell
pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 0
pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 0 -Dx9
~~~

证据路径为 `build/perf/street_lighting-vis_<后缀>/`。使用原版资源，未挂增强包。修复后 DX11 为 f83650b280，手动 DX9 为 a6b0936a4e。两端各 5 张图，退出码均为 0。DX11 墙面与字牌干净，树篱和 HUD 保留。两个日照机位的衣裤均不再出现大片镜面亮斑，手电切换仍可见。两端的手电光斑和场景亮度仍有差异。

- **Vannah 西墙**　272ad6ade9 的 sign_west 可见草片覆盖招牌和实墙。原版 detail/detailsprites_overgrown 使用半透明 UnlitGeneric，未要求忽略深度。DX11 原先沿用了 UI 的禁用深度状态。现在透视、非加色且未指定忽略深度的半透明普通无光照绘制读取场景深度，不写深度。正交 HUD 仍走原路径。早期尝试的 r_drawdetailprops 在当前客户端不可用，未作为证据。
- **日照下的角色**　9d1e0d8f35 的 palm_east 和 palm_street 可见裤腿和上衣出现大片镜面亮斑。临时绘制日志中 Coach、Rochelle 身体的 normal=0、base=0，切线有效，Phong 增益仍为 1.4 和 2.5，边缘参数为 30。缺少法线 alpha 时着色器使用了全白遮罩。现按 mat_phong 和实际绑定判断，普通模型没有法线且未选主色 alpha 时跳过这项高光。感染者独立分支、曝光和手电强度未改。诊断打印已移除。
- **复验边界**　survivors_a/b 对照手电切换，palm_east 和 palm_street 对照太阳直射。仅覆盖本机低着色配置下的原版场景。未验证高档材质、特殊 Mod 或截图中的感染者残骸。

## 街道烟火运动遮挡

[18 帧短场景](../tests/runtime/smoke_occlusion.txt)沿用 `smoke_fire` 的街道室内机位，固定曝光为 1，将两组原版粒子放在同一视野内。先拍空景与仅有遮挡物的对照，再让无碰撞售货机横向移出、移回各五步。最后移除遮挡物，关闭并恢复粒子。使用原版资源，售货机在这个测试中由脚本生成，实测有一次 `Late precache`。这不代表原战役出现了额外预缓存。

~~~powershell
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 0 -Dx9
python tests/runtime/smoke_occlusion_test.py
python scripts/measure-smoke-occlusion.py 57c6b9c9e5 bee288b4be
~~~

复读工具（`../scripts/measure-smoke-occlusion.py`）需要 Pillow 和 NumPy。输入 `build/perf/smoke_occlusion-vis_<后缀>/` 的后缀。核对脚本、相机、退出码、后端和六个模块摘要，DX11 还须记录粒子深度淡化。1280×720 图中取火焰区 (728,315) 至 (810,445)，统计 R > 120、R−B > 70、G > 44 的暖色像素比例。两次部分遮挡须落在 10%～65% 之间，完全移开、移除和重新开启后均至少 35%。遮挡差是完全遮挡时相对仅有售货机一帧的最大 RGB 平均绝对差，关粒子残差相对空景，两者上限均为 12。烟区取 (570,145) 至 (700,225)，关粒子前后平均绝对差至少为 2。阈值只适用于该机位，粒子随机运动不作逐像素比较。

| 后端与后缀 | 出程部分可见 | 全开 | 回程部分可见 | 遮挡差 | 关粒子残差 | 烟区变化 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| DX11 档 3 `57c6b9c9e5` | 38.59% | 95.60% | 39.10% | 0.330 | 0.100 | 30.855 |
| 手动 DX9 `bee288b4be` | 39.73% | 95.06% | 39.52% | 0.464 | 0.270 | 23.202 |

两轮退出码均为 0，各 18 张图，完全遮挡后火焰区暖色比例均归零。两端恢复图中烟柱与天花板相交处仍可见水平截边。在 (400,90) 至 (900,220) 内，按相邻行 R−B 上升超过 10 的像素计数，恢复帧最大单行分别为 225 和 141，空景与关粒子时均为 0。这个读数仅定位截边，不能凭一次随机采样比较严重程度。后续还需检查烟柱深度淡化、连续运动和逆光。

### 烟柱深度淡化对照

原版 `fire_01.pcf` 和 `fire_fx.pcf` 的 `smoke_medium_01` 都使用 `particle/smoke1/smoke1`。在 `d09ae07108`，显式 `-dx11traceparticles` 记录主视图首次成功提交的材质参数，最多 96 种。烟柱为 `depthblend=0 scale=50 snapshot=0 fade=0`，火焰 `fire_env_fire` 则为 `depthblend=1 scale=16 snapshot=1 fade=16`。仅见首次火焰淡化日志无法证明烟柱采样了场景深度。

隔离测试包（`../scripts/smoke-fade.cjs`）先按游戏挂载顺序核对原版 VMT 和 VTF 均来自 `left4dead2/pak01_dir.vpk`，CRC 分别为 `f53b4a1a`、`d6b3affb`。每个包只含一份 VMT，保留原有贴图和混合参数，开启深度淡化并指定 12 或 24 单位。只在本地隔离场景手动挂载，不改变默认路径、低档和旧 Mod。

~~~powershell
node scripts/smoke-fade.cjs
node scripts/smoke-fade.cjs --verify
node --test tests/runtime/smoke-fade.test.cjs
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -ParticleTrace
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeFade 12
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeFade 24
python scripts/measure-smoke-occlusion.py d09ae07108 8c54bbbbb1 e3a6934756
~~~

三轮应使用同一构建。复读时输入三组后缀，核对 VPK 实际来源、烟柱淡化距离、火焰仍为 16 和遮挡恢复。排除空景、仅有售货机与关粒子帧，每轮取 15 帧。天花板区域缩至 (400,90) 至 (900,165)，避开售货机顶部，逐帧统计上述单行跳变峰值，再比较峰值中位数和最大值。同时报告烟区对关粒子帧的平均绝对差中位数，防止只靠减淡烟柱降低截边读数。

| 档 3 样板与后缀 | 单行峰值中位数 | 最大值 | 烟区响应中位数 | 遮挡差 | 关粒子残差 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 原版 `d09ae07108` | 119 | 216 | 23.661 | 0.324 | 0.184 |
| 12 单位 `8c54bbbbb1` | 2 | 94 | 23.311 | 0.346 | 0.153 |
| 24 单位 `e3a6934756` | 0 | 11 | 23.951 | 0.348 | 0.175 |

三轮六个模块摘要一致，54 张截图，均退出 0。两种测试包都记录 `snapshot=1`，恢复图中顶端过渡更柔和。24 单位的最大单行跳变覆盖最少，烟柱仍清晰，选作下一轮候选。局部仍可见天花板轮廓，单场景不能证明所有交叠或运动镜头均已解决。VPK 仅用于验证，不随预览包挂载。

### 烟柱侧视与同名旧 Mod

在上述测试包核验通过后，依次运行以下三轮。每轮保留原有 18 帧，移除售货机后追加[侧视脚本](../tests/runtime/smoke_side.txt)的 9 帧。眼位为 (2278,5152,510)，角度为 (−1,−14,0)。两次关闭粒子截图后均等待 0.35 秒再开启，避免截图实际执行时已经恢复绘制。

~~~powershell
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeOblique
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeOblique -SmokeFade 24
pwsh -File scripts/check-visual.ps1 -Scene smoke_occlusion -Quality 3 -SmokeOblique -SmokeFade 24 -SmokeLegacy
python tests/runtime/smoke_occlusion_test.py
python scripts/measure-smoke-occlusion.py ef57215a3f 408b1d848b 65996a5eac
~~~

侧视取 (410,130) 至 (950,260)，按相同方法统计 6 帧连续采样和 1 帧重新开启后的单行跳变。两次关闭粒子的平均绝对差上限为 2。以第二张关闭图为基准，7 帧响应中位数和重新开启后的响应均须至少为 2。正视和侧视分别比较，各自取景范围不同。

第三轮用独立的只读清单按顺序启用 `legacy.vpk`（12 单位）和 `candidate.vpk`（24 单位）。显式 `-vpk` 优先级更高，这一轮不使用该参数。清单挂载前可能预读原版，挂载成功后每次读取同名 VMT 均须命中旧包，并记录候选包被覆盖。复读同时核对烟柱实绘淡化距离 12、火焰 16、清单和两包运行前后的摘要。该样例只覆盖本地同名 VMT 换序风险，真实 Workshop 订阅和预览包挂载仍需另验。

| 档 3 样板与后缀 | 正视跳变中位数 / 最大值 | 侧视跳变中位数 / 最大值 | 侧视烟区响应中位数 | 侧视恢复响应 | 侧视关闭残差 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 原版 `ef57215a3f` | 99 / 216 | 86 / 123 | 4.339 | 4.766 | 0.002 |
| 24 单位 `408b1d848b` | 0 / 3 | 3 / 32 | 4.602 | 4.393 | 0.002 |
| 同名旧包 `65996a5eac` | 0 / 31 | 6 / 47 | 4.720 | 4.139 | 0.001 |

三轮均为 DX11 档 3、SMAA Ultra，六个模块摘要一致，共 81 张图，退出码均为 0。完全遮挡时火焰区暖色比例均为 0。第三轮挂载后 6 次读取均命中旧包，候选包被覆盖，源文件摘要未变。目视对照三轮 `side_restored`，原版烟柱顶部有两条水平硬边，24 单位时过渡更柔和，烟柱仍清晰。候选组 `side_4` 顶部仍有一段平直轮廓。保留 24 单位作为候选。

### 烟柱往返取景与酒店亮天空

~~~powershell
./scripts/check-visual.ps1 -Scene smoke_occlusion -SmokeSweep
./scripts/check-visual.ps1 -Scene smoke_occlusion -SmokeSweep -SmokeFade 24
./scripts/check-visual.ps1 -Scene smoke_roof
./scripts/check-visual.ps1 -Scene smoke_roof -SmokeFade 24
python scripts/measure-smoke-occlusion.py 667a8679cd 1eb521f0f7 54d8a3fe68 923ba8be09
~~~

街道在前述侧视后增加 13 个机位。每步沿 Y 减少 3 单位，偏航增加 1°，先记录无粒子背景，再打开粒子向前和返回。每轮共 66 图。烟柱上方区域逐视角减去背景，统计红蓝通道差的垂直跳变。原版去程中位和峰值为 89 / 217，回程 118 / 209。24 单位去程为 2 / 4，回程 2 / 6。最弱一帧仍有 2.512 级平均绝对差。离散机位不代表高速运动。

[酒店屋顶](../tests/runtime/smoke_roof.txt)每轮 11 图。原版与 24 单位组在亮天空前的烟区响应中位数为 19.843、13.882，火区为 69.767、65.142。烟区撤除残差 0.001、0.005，恢复响应 24.774、30.820。两组均可见烟火，画面包含原场景远处粒子，随机形态不同，不能据此断言浓度不变或已验证直射逆光。保持独立候选，未修改全局材质优先级。

#### 正对酒店太阳

~~~powershell
./scripts/check-visual.ps1 -Scene smoke_roof -SmokeSun
./scripts/check-visual.ps1 -Scene smoke_roof -SmokeSun -SmokeFade 24
python scripts/measure-smoke-occlusion.py a1963750a0 e23871a627
~~~

[太阳对照](../tests/runtime/smoke_sun.txt)在原 11 图后增加 11 图。酒店更新实体中的 env_sun 俯角 −12°、偏航 30°，服务端方向为 (−0.847101, −0.489074, 0.207912)。从 (610, 5632, 3080) 朝 (−12°, −150°) 观察。关粒子后对原有太阳做开、关、开核对，中心 112×112 区域两组开关差均为 57.938，恢复差为零。

开启烟柱后，原版与 24 单位候选的最小响应为 13.784、16.525，中位数 15.142、16.821。两组都能看见太阳前的烟气。此项验证太阳精灵方向的逆光可见性，未测粒子物理光照。候选仍只通过独立测试 VPK 加载。

## 六轮交付

| 轮次 | 实机与构建证据 | 验收范围 |
| --- | --- | --- |
| 1 基础渲染 | `r1-123552`、`r1-124123` | DX9 与 DX11 酒店转街道，感染者动作、蒙皮伤口、手电阴影、HUD、Boomer、粒子、沼泽反射和后处理。显式 VPK 预览覆盖和移除后恢复通过 |
| 2 观测与接口 | `quality-131924`、`quality-133814` | PresentMon、引擎 CPU 分段、VProf、GPU 时间戳和资源统计可用。WPR 无权限，未取得 WPA 调用栈。已完成 RenderDoc 实机抓帧与回放 |
| 3 材质 | `pbr-125757`、`pbr-130725` | 模型 PBR、IBL、ORM、法线、两种粗糙度与缺图回退。保留 6 层探针 mip，现有 mip 近似粗糙反射。没有自动转换旧 VMT |
| 4 场景输入 | `pbr-130436`、`visual-134753` | 主视图输出表面分类、法线和动态光，模型拒绝历史。缩放后首帧 history=0，随后恢复。水面使用独立反射目标 |
| 5 屏幕空间效果 | `pbr-131438`、`pbr-131730` | 可见 AO 遮蔽、手电间接光和椅面 SSR 命中。SSGI 仅反弹已分离的动态漫反射，画外信息仍依赖烘焙光或探针。关闭手电后静帧未见光斑 |
| 6 集成 | `visual-134753`、`visual-135132`、`visual-135730`、`visual-135849` | 酒店、街道、沼泽，材质重载、换图返回、双向缩放和正常退出。修复火焰矩形贴片，双序列烟雾可见。四档各 6 张截图，功能场景均退出 0 |

2.8 验证使用 `build-debug-142923`、`ptr-game.log`、`ptr-tests.log`、`ptr-release-runtime_tests.log` 和 `ptr-release-resource_tests.log`。Debug 与 Release 均通过渲染 24、运行时 14、资源 6 项 GTest，合计每种配置 44 项。Debug 的五对 DLL/PDB 均匹配。游戏实测用隔离 Release。DX9 仅在显式指定时使用。未改动正式安装、Steam 订阅、网络协议、物理和存档格式。

## 四档画面对照

`visual-135849/check.png` 从上到下为 0 至 3 档，从左到右为街道烟火、椅面开灯、关灯。1280×720 窗口、同一覆盖包、固定视角和曝光。队友位置与粒子随机种子会变动，不能用整张截图像素差来判断光照强度。四档均采样 512×512 手电阴影。原图和 `game.log` 位于各 `effects-N` 目录。使用 `tests/runtime/smoke_fire.txt`，挂载 `pbr-coverage`，参数 `-windowed -w 1280 -h 720 -dx11stats -dx11quality N`。日志中部分 `+gpu_level` 等命令提示未知，实际效果以绘制和纹理绑定日志为准。表中统计为整个进程，不能推算可见像素比例。

| 档位 | PBR 材质数 | PBR 绘制 | IBL 绘制 | 场景合成 | 已提交增强 |
| --- | ---: | ---: | ---: | ---: | --- |
| 0 | 0 | 0 | 0 | 0 | DX11 旧光照对照 |
| 1 | 7 | 28314 | 18501 | 0 | PBR、IBL |
| 2 | 7 | 25198 | 16404 | 3326 | 再加 GTAO、SSGI |
| 3 | 7 | 26081 | 16862 | 3124 | 高采样 SSGI、GTAO、SSR、PBR、IBL |

`visual-134753/lifecycle-3` 从酒店到街道再回酒店，重载空调和椅子材质，12 个增强材质有探针。`swamp-3` 验证水面反射目标、深度和流动法线。两组均生成 7 张截图，窗口 1280×720 → 1024×768 → 1280×720。烟火修复前后与 DX9 对照使用 `tests/runtime/smoke_fire.txt`。本轮没有做长时泄漏检测，短时释放与重建成功不能替代该项。

## 同机复核与缺陷修复

- **室外与旧 Mod**　`visual-140815` 两组酒店镜头均退出 0，中灰金属和覆盖包各 3 张图。木板可见环境反射，中灰金属空调正面很暗，切回非金属覆盖后可见原贴图细节。实测 6 层 mip、解码倍率 16，未依据单个暗面调高全局曝光。`visual-141024` 在 3 档挂载传统 VertexLitGeneric 包后，椅子变为青色木纹，移除后恢复棕色。两次均无 PBR 提交。旧 Mod 无需增强字段。
- **HUD 与烟火**　`visual-135132` 两个后端在 `cl_drawhud 0` 时都保留全屏队友栏。游戏使用独立的全屏 viewport，保留原逻辑。`rdoc-141331/frame_frame3844.rdc` 是 RenderDoc 1.47 在 3 档第 1200 次合成后抓取的街道帧，大小 35930833 字节。已检查缩略图，可见烟火、遮挡和 HUD。命令行回放一次退出 0。没有将抓帧轮计入帧率。
- **独立开关**　`visual-141537` 只开 SSGI、只开 GTAO、在 1 档只加 SSR 分别有 2113、2179、2106 次合成。其他屏幕空间效果均为 0。3 档关闭 PBR、GTAO、SSGI 后不再提交 IBL、SSR 或增强合成。每组各 7 张图，均退出 0。
- **时域**　保留切镜后当前帧的深度范围，半分辨率历史采样按代表像素中心定位，两个深度读数分别与重投影预期值比较。`visual-142850/gi-0` 关闭 PBR 单开 SSGI，切镜和回转后约 80 毫秒与 1 秒静帧相比未见旧镜头轮廓，关灯后两张图均无局部反弹。检查不覆盖切镜后每一个瞬间。
- **换图崩溃**　`visual-141537/lifecycle-3` 返回酒店时异常退出 100。隔离目录的 `left4dead2_crash_20261213141953_1.mdmp` 与匹配的 client.map 指向粒子向量插值。读取前帧时将偏移截断为 32 位，导致地址错误。改用与标量路径一致的指针宽度。`visual-142850/lifecycle-3` 同一路线返回酒店后成功截图，正常退出。覆盖 13 个增强材质，106330 次 PBR 绘制、94061 次 IBL。窗口恢复后首个合成帧 10249 拒绝历史，10251 恢复。

- **2.8 候选构建**　`visual-142850` 的生命周期、单开 GI、沼泽、增强全关均退出 0，各 7 张图。沼泽日志确认水面反射目标、深度、流动法线，增强全关无场景合成或 PBR 提交。首次载图和两次换图附近的引擎帧标记间隔分别为 2.417、3.307、2.812 秒，含标记间隔且同时在编译 Debug，不作精确加载时长或性能成绩。
- **最终画面**　`smoke_fire-vis_6a237936ea` 6 张图与 `pbr_temporal-vis_a3253a699a` 9 张图均来自单场景检查脚本。3 档转身、返回、关灯未见前一视角的持续残影。恢复自动曝光 3 秒和 18 秒时椅子和墙面亮度相近，未见持续漂移。烟火边缘正常，两组均退出 0。少数日志仍有临时 HTML 清理失败及 16 字节块空间警告，未伴随本轮检查失败。

### 只跑一个场景

基础版见[街道双端对照](build.md#固定视角画面对照)。下列命令仅适用于增强版。

```powershell
./tests/runtime/new-fixture-vpk.ps1 -Name legacy-props -Source tests/runtime/legacy-props
./scripts/check-visual.ps1 -Scene smoke_fire -Quality 3 -Pack legacy-props
./scripts/check-visual.ps1 -Scene smoke_fire -Quality 3 -Pack stock
./scripts/check-visual.ps1 -Scene pbr_temporal -Quality 0 -Effect gi
```

按需只选一条检查命令。脚本保存独立日志、哈希和截图，检查退出码和结束标记。画面是否正确仍需人工核对。仅使用隔离目录，启动选项见[采集说明](performance.md#前台基准与后台诊断)。

### 街道庭院单层世界表面

先[离线生成](visual-upgrade.md#街道庭院离线试验包)，再按需选择一个对照。固定曝光，依次记录地面、切换手电、重载材质、贴近地面和第二视角。早期四张截图的记录没有近景。角色与贴花可能不同，第一帧的手电初始状态不固定。

```powershell
./scripts/check-visual.ps1 -Scene pbr_world -Pack world -PrecacheTrace
./scripts/check-visual.ps1 -Scene pbr_world -Pack world-gray
./scripts/check-visual.ps1 -Scene pbr_world -ReadOnlyFixture -PrecacheTrace
./scripts/check-visual.ps1 -Scene pbr_world -Pack stock
```

原版试验包 `world` 和 `world-gray` 应出现 `DX11_PBR draw=concrete/concrete_floor_02`、`ibl=1` 和 `kind=world`。只读样例在本轮证据目录创建启用清单及单个青色 VTF 包，替换掉 `-localbaseline`，核对挂载日志和源文件前后哈希。脚本要求 `-ReadOnlyFixture` 与 `-Pack stock` 搭配，不能同时用 `-Pack world`。这次仅验证本地读取和覆盖，真实订阅及增强包与旧换肤的共同挂载需另测。无包时核对地面纹理恢复和无世界 PBR 绘制。这里的 `world` 复用原版基础色，`world-gray` 是反射诊断，青色 VTF 只验证换肤。三者均不能证明[高清资源对照](visual-upgrade.md#同镜头对照)已通过。

#### 自制三档与恢复

完成[三档导出与回读](visual-upgrade.md#自制混凝土三档对照)后，使用同一构建，串行运行原版、六包和卸载恢复。日常复测只选受影响的变体。

~~~powershell
foreach ($pack in 'stock','world-1k-base','world-1k-pbr','world-2k-base','world-2k-pbr','world-4k-base','world-4k-pbr','stock') {
    ./scripts/check-visual.ps1 -Scene pbr_world -Pack $pack -PrecacheTrace
}
~~~

将首尾原版和中间六个变体的十位证据 ID 依次传给 compare-courtyard.cjs（`../scripts/compare-courtyard.cjs`），由 Node 生成 build/perf/courtyard.html。页面直接引用本机截图。检查前后板缝位置、斜视闪烁、光照和重载，角色或手电不同的画面不作逐像素比较。

测试参数 -testfullmip 只对指定贴图忽略全局 mip 跳级，仍遵循硬件和资源限制。-dx11tracetexture 记录申请尺寸与层数。正常启动不启用这两个参数。若未固定最高层，本机 skipMipLevels=1 会将 4096 降至 2048。场景脚本仅在隔离测试中移除游走的普通感染者，避免遮挡。

#### 独立 DDS 同源对照

2026-12-13，Release x64，隔离街道庭院，原生 DX11 画质 3，1280×720。按[独立 DDS 对照](courtyard-surface.md#独立-dds-对照)生成本机 `build/perf/courtyard-dds.html`。固定曝光组均以原版 9d0ff7a014 同一区域为分母。表中邻差为亮度邻差之比，不能直接当作清晰度评分。所有固定组都检查了两处机位、退出码、重载和五张截图。

| 输入 | 证据 ID | 普通均值 | 普通单像素邻差 | 近景单像素邻差 | 近景四像素邻差 | 切换手电后单像素邻差 |
| --- | --- | --- | --- | --- | --- | --- |
| AI 2K VTF 完整试包 | 6c3724323f | 0.993 | 1.375 | 2.684 | 1.698 | 1.378 |
| DDS ORM | 0c8ae4d2ec | 0.993 | 1.363 | 2.844 | 1.856 | 1.365 |
| DDS BC4 | 7f3c9bf613 | 0.993 | 1.361 | 2.847 | 1.854 | 1.361 |
| DDS BC4，Detail 0.36 | 4b39e2188f | 0.989 | 1.155 | 2.720 | 1.707 | 1.158 |

- 同一 AI 主色，VTF 申请 2048²、7 级，独立 BC7 主色上传 2048²、12 级，其余 DDS 为 1024²、11 级。绘制日志确认 BC5、探针、线性 Detail 和对应参数通道，材质重载前后摘要一致。ORM 含独立遮蔽，BC4 路径遮蔽为 1。未做逐级硬件回读。
- 普通距离板缝、裂纹与贴花位置一致，粒状细节更明显，手电切换后保留明暗层次。近景可辨较密的浅色骨料。Detail 强度减半后，近景指标仍越过 1.5 复核线，普通距离收益反而下降较多，暂不采用减半值。下一轮应单独检查主色最高级与法线的贡献。
- 自然曝光移动组原版 e271163b4b、BC4 0fc0f10ce0 各 32 帧。固定区域相邻帧单像素邻差的最大绝对变化为 0.364 和 0.836，曝光、位姿和采样位置均有变化。远近端图像可见地面细节差异，不能证明持续运动无闪烁。保留原版、试包、成品三组，不据此冻结样板。

- 卸包后单独重启，a1342550e1 普通镜头被角色遮挡，弃用。补拍 27ce99192c 无该表面 PBR 绘制，普通、近景、切换手电三个区域的 12 个指标相对原版均为 0.999～1.000（保留三位小数）。同会话热卸载另验。

## 已有性能证据

使用 `scripts/report-quality.ps1` 读取 `quality-131924` 和 `quality-133814`，输出 `report-round6`。原生 2560×1440、上限 300、无垂直同步，预热 30 秒，正式窗口 60 秒。每组一轮有效详细计时，排除 7 轮失焦。采样早于后续粒子与 SSGI 校准，不能当作最终构建成绩。按用户要求暂停长测，不为填表重跑。

| 场景及档位 | 有效帧 | 平均 FPS | 1% Low | 0.1% Low | P50 / P99 / P99.9 毫秒 | GPU 毫秒 | 显存峰值 MiB |
| --- | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 屋顶 0 | 14134 | 235.38 | 97.28 | 45.17 | 4.04 / 6.84 / 17.97 | 1.09 | 737 |
| 屋顶 1 | 13992 | 233.13 | 98.87 | 43.72 | 4.12 / 6.72 / 19.43 | 1.12 | 768 |
| 屋顶 2 | 13871 | 231.04 | 95.81 | 39.83 | 4.04 / 6.77 / 18.99 | 1.83 | 909 |
| 屋顶 3 | 13564 | 225.84 | 91.27 | 42.97 | 4.19 / 7.17 / 19.45 | 2.07 | 937 |
| 尸潮 2 | 9209 | 153.45 | 66.22 | 33.70 | 6.25 / 10.07 / 25.54 | 2.51 | 909 |
| 尸潮 3 | 9303 | 154.88 | 61.95 | 36.33 | 6.10 / 11.73 / 24.07 | 2.84 | 942 |

### 商场玻璃与感染者

~~~powershell
./scripts/check-visual.ps1 -Scene mall_glass -Quality 3
python scripts/measure-mall-glass.py be377d5e74
foreach ($mode in 'ultra','off','dx9') { ./scripts/check-infected.ps1 -Mode $mode }
python scripts/measure-infected.py 8fe0ff72c1 58aad68723 79d2594512
~~~

[商场取景](../tests/runtime/mall_glass.txt)在两处橱窗拍正面、斜面和另一处正面，每处开、关、恢复世界透明层。九次准星查询均命中期望的 hotel_glass001 地图 Patch，原 VMT 来自 left4dead2/pak01_dir.vpk，DX11 纹理 256×256 四级 mip。固定曝光 1，档 3 Ultra，三组中心 96×96 的 RGB 开关平均绝对差分别为 8.517、9.151、7.974，恢复差为 0.531、0.494、0.496，旁侧门区均为 0。开关影响整个透明世界层，不能用这组画面单独评价玻璃反射强度。正面取景较暗，仍需正常路线看环境光。

感染者采集（`../scripts/check-infected.ps1`）沿用隔离目录的 [animation.nut](../tests/runtime/animation.nut)。依次跑 DX11 档 3、DX11 档 0、手动 DX9。八份模块及脚本摘要相同，各轮跟踪同一实体 17 次，前 8 次未燃烧，后 9 次燃烧，移除火焰粒子时仍能看到序列推进及位置变化。两轮 DX11 均记录调色板、伤口裁剪及蒙皮燃烧路径，回看 animation_burn_03 与 animation_fire 可见燃烧覆盖和粒子。跨轮实体、服装及动作随机，只核对路径和连续性，不作跨轮逐像素亮度比较。

## 画质余项和性能待办

画质验收范围见[全战役画质计划](visual-upgrade.md)，当前任务见[下一步](progress.md#下一步)。以下 P0、P1 仅表示第五阶段内部的优化顺序，不触发本轮重测。

- P0 追踪所有档位共有的慢帧。屋顶 0 档 1% Low 低于目标 142.72 FPS，3 档低 52.73 FPS。CPU 渲染段均值分别为 3.06 和 3.36 毫秒，慢帧中可达 30 毫秒以上。分离绘制、Present 和调度等待，保留原始 300 FPS 上限。
- P0 尸潮 2、3 档 1% Low 分别低 77.78 和 58.05 FPS。CPU 渲染段约 5 毫秒，GPU 均值不到 3 毫秒。后续按 QPC 关联模拟、渲染和提交，不根据均值断定瓶颈。保留感染者负载。
- P1 复查 UI/粒子顶点带宽、静态上传、历史缓冲和合成开销。屋顶 3 档 GPU 的 GTAO、SSGI、SSR、合成分别约 0.17、0.17、0.13、0.33 毫秒。补齐优化版符号、调用栈和同构建前台对照，室内及尸潮 0、1 档缺有效长测。
- 画面待复核项包括暗探针方向的物理亮度、头顶姓名字重和更多第三方材质。测试 VPK 只能代表已覆盖的改包类型。原版 Workshop 和自建非 VAC 服由第四阶段并行验证，5.9 汇总本地验收。
