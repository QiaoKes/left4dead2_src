# RTX Base Mod 离线对齐

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `a2468fb` 或所述提交查阅。当前入口见[基础版索引](README.md)。

本文归档可选包的来源审计与历史试验。RTX Remix 仅供视觉参考或获准素材的离线导入。表中候选、机位和复核建议不构成引擎开发任务，C1 范围按[预览签收](visual-upgrade.md#c1-预览版并行计划)执行。

## 范围与结果

基准为 [Base Mod 723bfb0](https://github.com/xoxor4d/l4d2-rtx-base-mod/tree/723bfb0f129a76c2a916444cf6e56dc3e082d288/mods/l4d2rtx) 的完整 Git 树和隔离游戏的五个原版 VPK。基础审计确认数据身份、直接引用和文件结构。当前已离线生成 22 项主色替换和 8 项原版主色复用候选，分为两个原生 DX11 包，材质覆盖与实机画质需分别验收。未据此改写任何原版或旧 Mod。

| 清单 | 读取方法 |
| --- | --- |
| [86 个材质 ID](remix-identities.csv) | 按哈希查原版路径、包、CRC、mip、图层及所有直接 VMT 候选。用文本类型打开 hash 和 crc32，保留前导零。 |
| [111 份 DDS](remix-dds.csv) | 每个输入引用占一行，按 dds 去重。记录 Git blob、宽高、mip、DXGI、字节数和来源节点。 |
| [27 个 USDA 文件](remix-layers.csv) | 从 mod.usda 遍历文件引用，记录每层网格、灯光、输入和依赖。 |
| [466 个输入赋值](remix-inputs.csv) | 用 layer、line、prim、hash、input 回查原值。空哈希表示局部命名节点或灯光。 |
| [高质量层简表](remix-materials.csv) | 仅含 hq_world 和 hq_props 的 29 项，完整映射以第一张表为准。 |

- 7,325 张原版 VTF 中有 7,010 张单帧二维 DXT 可扫描。按 66,499 段 mip 的压缩字节匹配，XXH3-64 唯一命中 79 个 ID，其中 73 个为 mip 0，6 个普通感染者为 mip 1。其余 7 个 ID 唯一命中水面 VMT 名称。没有未解项或同 ID 多个原版命中。
- 71 张 VTF 有直接 `$basetexture` 引用，另 7 张为水流图 `$flowmap`，屋顶 `buildings/building_roof_02` 为 `$basetexture2`。同一张 VTF 可被多个 VMT 共享。表中仅列文本直接引用，未展开 Patch、代理和 Mod 覆盖，禁止对候选批量套用同一增强。`717B3F9174312EB4` 命中 `concrete/concrete_floor_10`，不能套到庭院的 `concrete/concrete_floor_02`。
- 111 个 DDS 共 271,775,580 字节，逐一核对 Git 对象 SHA-1、DX10 头、二维布局与完整 mip 字节数。DXGI 80、83、98 分别对应 38 张 BC4、40 张 BC5、33 张 BC7。136 个直接 DDS 引用无缺失、无孤立文件。57 个哈希节点直接引用 DDS，其余节点可仅覆盖参数或通过其它节点引用。手电筒和推车袋等局部节点保留原路径。
- 26 个文件从 mod.usda 可达，另一个 l4d2rtx.usda 是编辑器入口。树中有 5 个 Mesh 和 18 个灯光定义，尚未建立 Source 实体替换关系。外部依赖是两个 AperturePBR 着色器模块和编辑器捕获文件，以原始层为准。原生运行时不加载这些模块。
- 7 个 ID 各出现于两个文件。入口的子层顺序是 _highquality、_compatibility、z_temp。脚本按当前 ASCII 导出的声明和缩进记录每条赋值，未执行 USD 合成。移植前需复核同名输入的图层强度、默认值、色彩空间及通道。例 `00000000218A488A` 的透射测量距离在 comp_water 为 6，z_temp 为 10，不能按扫描先后覆盖。

## 水面身份

依据 [兼容层二次绘制](https://github.com/xoxor4d/l4d2-rtx/blob/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e/src/components/modules/model_render.cpp#L1404-L1405) 和 [string_hash32](https://github.com/xoxor4d/l4d2-rtx/blob/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e/src/utils/utils.cpp#L359)，对去掉 materials/ 与 .vmt 的小写正斜杠路径计算 FNV-1a 32 位，补零到 16 位十六进制。仅匹配 comp_water 中的 ID。七个命中 VMT 均可经自身的流图字段反查另一条 XXH3-64 记录，七个水面共同引用 64×1、23 fps 的动画法线。仅复用离线命名规则，DX11 无需二次绘制钩子。

## 复验

使用 Git、Python 3.9 以上和支持 XXH3 的 xxhash。克隆位于 build/perf/references/l4d2-rtx-base-mod，按 HEAD 读取，无需检出。部分克隆首次读取可能经 Git 补取缺失对象。原版只读路径为 build/windows/x64/release/game 下的 update、left4dead2_dlc3、left4dead2_dlc2、left4dead2_dlc1、left4dead2，按此顺序选择同路径首项并核对 CRC。

~~~powershell
# 本机示例。其他环境将 $py 改为已有依赖的 Python 解释器路径。
$py="$env:USERPROFILE/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe"
$env:PYTHONPATH="build/tools/courtyard-codec;build/perf/hash-libs"
& $py scripts/remix-hashes.py --all
& $py tests/resources/test_remix_hashes.py
~~~

全量模式重建四张完整 CSV 和 build/perf/remix-all-audit.json。缺失或孤立 DDS、哈希歧义、未解 ID 会导致非零退出。五项测试包括固定版本的交叉核验，升级上游时须一起审查差异。省略 --all 仅重建原有高质量层报告 build/perf/remix-hashes.json。上述命令只供离线开发使用。

## 原生 DDS 批量候选包

批量脚本（`../scripts/remix-batch.cjs`）固定上述提交，按审查清单（`../scripts/remix-reviewed.json`）绑定原版 VMT、VTF 和实际纹理依赖。复用单层导入器与 VPK 校验。只处理全局 Looks，排除 hq_props 的推车局部网格。允许 comp_world 在已有粗糙度或金属度图时提供同通道后备常量，原值留在审计中。仅烟灰缸允许空高度图与零位移。主色按 sRGB 采样，法线及其他数据图按线性采样。没有增加运行时 USD 解析或转换。

先执行上节的全量审计。以下使用 Node 22.18、带 Pillow、NumPy 和 ispc_texcomp 1.0.1 的 Python。每次使用全新名称。必须指定实际的 Python 解释器，避免 Windows 商店占位程序。缺少编码器时不生成包，以免把半球八面体法线当成普通 XY 数据。

~~~powershell
node scripts/remix-batch.cjs sample-v1 $py
node --test tests/runtime/remix-batch.test.cjs tests/runtime/remix-floor.test.cjs tests/runtime/import-pbr.test.cjs tests/runtime/remix-evidence.test.cjs
& $py tests/resources/test_remix_orm.py
& $py tests/resources/test_remix_normal.py
& $py tests/resources/test_remix_masks.py
& $py scripts/remix-masks.py
~~~

完整包的 22 项包括 14 个世界材质、8 个模型材质。111 张上游 DDS 中复用 60 张，30 张逐字节保留。16 张 BC5 按[半球八面体法线](pbr-materials.md#remix-半球八面体法线)离线转换为 XY，保留全部 180 级原始 mip 的尺寸和顺序，逐级角度 RMS 最大 1.97862°。另 14 张 BC4 由离线工具（`../scripts/remix-orm.py`）保留每级原始 mip，按 R=255、G=粗糙度、B=金属度合为 7 张线性 BC7 ORM。没有额外 AO 数据。反解 77 级 mip，逐级逐通道的 8 位 RMSE 最大 8.28779，通过上限 10。去重后共 53 张 DDS、109,061,108 字节。此前 v2、v3 及 m2-stock 版本仍直拷 BC5，只供复核历史绑定。

输出根目录为 build/perf/remix-batch-sample-v1。source 保留 Git 对象副本、映射、normal-report.json 和 orm-report.json。inventory.json 按 ID、原始 DDS 列出结论和原因，319 项赋值可定位到 ID，另 147 项单列在 localInputs。每个源 DDS 只统计一次。references 逐条关联源层、行号、节点、目标包及输出文件，ORM 还标注 G 或 B。136 条引用中 72 条进入主色替换包，2 条进入原版主色包，62 条保留明确的暂缓原因。仅在输出复读、格式、尺寸、摘要和通道校验通过后，将 staging 改名为 local。local/materials.kv 和 local/report.json 供隔离验收。无自动挂载，未将外部资源纳入发布。

### 未迁移清单

| 待办 | ID 数 | 尚未使用的 DDS 数 | 验收前置条件 |
| --- | ---: | ---: | --- |
| 反射遮罩、基础 Alpha 遮罩、栅栏透明、代理和 SSBump | 8 | 0 | 分别保留原遮罩、深度与裁切、代理更新和特殊法线语义 |
| 感染者 | 18 | 17 | 保留皮肤、服装混合、面罩透射与实例变化 |
| 水面与流图 | 14 | 1 | 保留流动、64 帧动画及透射，解决跨层参数冲突 |
| 贴花、覆盖层和粒子 | 8 | 6 | 复核深度偏移、透明、位移和粒子裁切 |
| 共享主色、第二主色与含位移的混凝土 | 4 | 11 | 各 VMT 分别确认，共享贴图不得跨着色器套用 |
| 窗玻璃与自发光 | 3 | 4 | 确认透射及自发光遮罩、强度与曝光 |
| 推车网格及匿名节点 | 1 | 12 | 确认模型与子材质关系，含无全局 ID 的手电筒与推车袋 |
| 合计 | 56 | 51 | 尚未交付 |

反射遮罩检查（`../scripts/remix-masks.py`）只读五个原包，复核具备直接主色引用的道具 VMT，按 VPK CRC 检查后解码 mip 0。花盆、毛巾架、电梯按钮和屋顶风机的反射图分别有 18、81、386 和 482 种 RGB，三个 toilet VMT 共用 501 色反射图，酒店镜面主色 Alpha 有 120 种取值。均不能用统一的反射强度精确表达，暂缓追加这几项标量。已经导入的两种睡袋和电梯零件有独立 ORM，还需用原版遮罩对照细节，不能据存在 ORM 即判定效果相同。

### 原版主色复用

原版主色候选（`../scripts/remix-stock.json`）单独生成在 stock/local 下，挂载根目录为 stock，不影响根目录的 22 项替换包。stock-candidates.json 保留原版主色身份，source/stock-mapping.json 记录离线映射。脚本核对唯一直接引用、原版 VPK 与有序依赖摘要、无标志单帧二维 DXT1，保留实际分辨率与 mip 数。carpet004 可共享已导入的法线和粗糙度，另七项只追加 comp_world 的标量。包括货架杂物、酒店窗框、挂袍、空调、屋顶管道、电箱和破损天花板模型。最后一项的模型 VMT 使用 tile/tile_ceiling_01c.vtf，不能从同名材质推断路径。此包只包含两张 DDS 和清单、报告，未复制或重编码原版主色。

显式 original_albedo=1 与 albedo 互斥，必须有来源摘要并提供法线、粗糙度、金属度、ORM 或 Detail 中的至少一项。在全部依赖摘要匹配并完成原 $basetexture 加载后，沿用其有效的单帧二维 sRGB 纹理。不得把缺失 DDS 自动解释为使用原版。需以独立材质包验证原版主色一致、粗糙度和法线可见，再测挂载优先级、贴图单独覆盖、材质重载、重进和撤包，过期摘要或不支持的通道应完整回退。

### 酒店实机选点

从 c1m1_hotel 的 BSP 世界面、静态道具变换、节点与叶簇定位。14 个世界目标全部直接引用，c1m2_streets 直接引用其中 6 个。两图均未嵌入这 22 项的 VMT 或纹理依赖。下列为 noclip 后的 setpos_exact 和 setang_exact，按眼高 62 计算。前三条目标视线在 BSP 中均未穿过实心叶，仍须以绑定、绘制和同视角截图判断遮挡、照度与材质响应。

| 地点 | 位置 | 角度 | 目标 |
| --- | --- | --- | --- |
| 睡袋房 | 1870 5448 2474 | 38 -99 0 | carpet003b、两种睡袋、衣物 |
| 金属货架 | 2210 6280 2666 | 17 90 0 | carpet003b、shelves_metal |
| 电梯井 | 2168 5784 2650 | 0 -90 0 | metal_door_02，面中心 2168 5712 2712 |
| 走廊 | 1728 6560 2666 | 42 90 0 | carpet003 |
| 大厅地毯 | 1180 5271 2666 | 45 90 0 | carpet004，摘要 crc32:c8041e2b，另可试 1490 5922 2666 或 564 5908 2666 |
| 电梯木墙 | 1904 5826.6875 1194 | 0 180 0 | wood_int_09，面中心 1832 5826.6875 1256 |
| 电梯内侧 | 1928 5834 1186 | 13 180 0 | elevator_rail001 的扶手，使用 elevator_parts001 |
| 电梯面板 | 2244 5780 2458 | 0 -90 0 | elevator_buttons001 同样使用 elevator_parts001，区别于 props_equipment 的另一款按钮 |
| 货架杂物 | 2117 6300 2666 | 22 90 0 | shelves_metal2 的 shelves_stuff |
| 客房空调与挂袍 | 462 5941 2666 或 944 5760 2648 | 39 -90 0 或 10 0 0 | 分别对应 ac_wallunit 和 robe_hanging |
| 屋顶电箱与管道 | 477 5893 2833 或 480 5805 2916 | 0 180 0 | 分别对应 fairgrounds_electric_box001 和 pipes_rooftop |

后五行是备用机位，依据模型材质表、BSP 位置和视线采样选取，未逐一拍摄。不要将电梯模型原点当作扶手表面，西侧扶手距模型原点约 93 单位。

挂袍独立取景（`../scripts/check-c1-robe.ps1`）保留 c1quick 的原镜头作为烟雾遮挡对照。酒店 BSP 的静态道具表有 7 件 `robe_hanging.mdl`，实际材质为 `models/props_downtown/hanging_robe`。原镜头朝向 (1016, 5760, 2729.22)。新脚本先拍 (1868, 7672, 2735.97) 的正面 north 和斜面 angle，再拍 (1868, 7032, 2734.89) 的 middle 与 (1655.65, 5763.28, 2736.57) 的 west。原四个视点朝挂点下方约 26 单位取景，对中心和周围八点的 BSP 叶节点采样均未碰到实体墙。该检查无法排除道具、动态烟尘或手电遮挡。

在同一份隔离预览安装上依次执行以下命令。加 `-CheckOnly` 只校验安装、BSP、清单与 ZIP 并打印场景。实拍保留原有粒子和自动曝光，关闭第一人称模型，画面下方仍有队友 HUD。每个角度相隔一秒拍两次。脚本核对实际眼位和角度、增强版挂袍摘要和绘制参数、空包无增强。复核 `build/perf/install-<Run>/<Variant>-robe_<id>` 中的同名照片时，要求两次都看清肩线、腰带、下摆和邻近墙面，先排除烟雾、裁切和手电光斑不一致，再比较材质。绘制日志只说明整段场景出现过该材质。

~~~powershell
./scripts/check-c1-robe.ps1 -Run c1smaa14 -Variant enhanced
./scripts/check-c1-robe.ps1 -Run c1smaa14 -Variant stock
~~~

#### 挂袍肩线与下摆

首轮 north、angle 和 west 过暗。middle 的轮廓清楚，但手电主要照到腰带。补同一眼位的 shoulder 与 hem，分别向上 14°、向下 11°，偏航角均为 94°。在 c1focus15 依次对照空包、完整组合、单件标量（`../scripts/c1-robe.cjs`）、金属度归零和粗糙度改为 0.72。三份单件包由驱动在各自归档中离线制作，保留原主色和依赖。原版地图和预览包不变。

~~~powershell
foreach ($v in 'stock','enhanced','scalar','dielectric','cloth') {
    ./scripts/check-c1-robe.ps1 -Run c1focus15 -Variant $v
}
$o='build/perf/install-c1focus15'
python scripts/measure-c1-robe.py "$o/stock-robe_a02080eaf9" "$o/enhanced-robe_56f8a95907" "$o/scalar-robe_30f85ffc94" "$o/dielectric-robe_431bf52201" "$o/cloth-robe_4129ccc6f9"
node scripts/c1-materials.cjs robe01 --tile hdr01 --surface soft-v1 --survivor bc5-v1 --robe cloth
~~~

区域测量（`../scripts/measure-c1-robe.py`）以两帧的灰度统计肩线、正面、下摆和右袖。右袖取 shoulder 的 (720,459) 到 (732,475)，右下不含。五组 P99 依次为 145、224.17、225、173.17、146。正面 P99 依次为 128、182、182、152.21、130。增强组袖口有一道过亮的窄反光，归零金属度后减弱，继续提高粗糙度后接近原版。cloth 肩部均值 105.67、下摆 96.39，原版为 105.46 和 95.71。五组四区域的帧间平均绝对灰差最大 1.20。此处只校准挂袍，不向其他材质推广。robe01 清单 SHA-256 为 cbe684087a7e06aed22dcf51876733c605425785237e9c6a51380bc52cecdc30，和 survivor01 相比仅改变挂袍两个标量，其余 54 项和 50 张 DDS 相同。


日志核验（`../scripts/remix-evidence.cjs`）检查指定包的来源摘要、上传时的 DDS 通道、内容 MD5、宽高和 mip 数，复读成品核对 SHA-256。只有选包之后的绘制才会核对通道标志、标量和模型或世界类型。输出按整个会话去重，不能证明某次截屏实际可见，也不能单凭日志验收画质。

~~~powershell
$pack='build/perf/remix-batch-sample-v1'
./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -PbrPackRoot $pack -DdsExpected roughness
./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -PbrPackRoot "$pack/stock" -DdsExpected original
./scripts/check-visual.ps1 -Scene remix_batch -Quality 3
# 复读本轮结果。新一轮使用实际的包和日志目录。
node scripts/remix-evidence.cjs build/perf/remix-batch-m2-xy/local build/perf/remix_batch-vis_bc6a88438e/console.log
node scripts/remix-evidence.cjs build/perf/remix-batch-m2-xy/stock/local build/perf/remix_batch-vis_4bb45ae1f7/console.log
~~~

旧 v3 隔离记录 59ccc85dfc 中 44 个通道文件已上传，19 项绑定，17 项绘制。木墙和电梯零件仅见绑定，金属架及两种睡袋未见绑定。修正法线编码、HDR 子块及机位后，m2-xy 的 bc6a88438e 已复读 53 份 DDS，22 项均绑定和绘制。4bb45ae1f7 的原版主色包复读 2 份 DDS，8 项均绑定和绘制，carpet004 在重载前后均命中 crc32:c8041e2b，绘制记录含 BC5、独立粗糙度与 5 级探针。两组均从酒店换到街道，每组采集 11 张，含同视角重载。两个包的法线、粗糙度有共享，不可将 53 与 2 相加作为去重总数。

### 双图画面对照

三组的 hashes.csv 一致。以 75a58323ef 无包截图作对照，逐一检查两包的 11 张同名图片。以下数值使用 1280×720 原始 JPEG，以 Pillow 转为 8 位 L 后按左上角为原点裁取矩形，右、下边界不含。只说明该镜头的亮度和局部纹理变化，不能代替运动或材质验收。

| 截图 | 无包与候选差异 | 验收意见 |
| --- | --- | --- |
| hotel_props | 22 项包的蓝绿睡袋褶皱减弱。绿色睡袋 (938,236,1014,274) 水平相邻像素绝对差的均值从 1.42 降至 0.35，蓝色 (555,420,750,477) 从 1.63 降至 0.90 | 复核贴图、mip、原反射遮罩和手电响应，暂缓通过 |
| hotel_shelves | 22 项包的中层板变暗，中心出现三角形明暗分界。右半块 (681,386,747,423) 平均灰度从 20.87 降至 15.58 | 换角度检查反射及切线，避开随机拾取物 |
| hotel_metal | 手电照到的门面出现更集中的高光和划痕，外围更暗 | 可核对响应，仍须补斜视和自然光 |
| hotel_original、hotel_original_reload | 8 项包保留 carpet004 格纹，重载前后无明显跳变。22 项包右侧烟灰缸偏亮偏青，重载后 (1172,160,1200,211) 平均灰度从 8.78 升到 29.97 | 不据此确认地毯法线收益，单查烟灰缸反射 |
| street_brushed | 22 项包刷纹变细，中距磨损对比下降。(398,320,896,530) 平均灰度从 49.73 降到 44.32 | 近景与通常游玩距离分开验收 |

hotel_wood 有动态烟雾，hotel_carpet 大部分被碎片和家具遮挡。street_probe 可看覆盖层边缘，中央垃圾堆遮住地面。street_probe_alt 近黑且有随机蓝光。street_plaster 的手电光斑位置和大小不一致，另有队友入镜。这些机位保留为诊断，不用于单独判定材质改善。三组都可见队友 HUD，须排除其对整帧差分的影响。

### 四项道具主色对照

道具诊断脚本（`../scripts/remix-props.cjs`）从已经完成法线转换的同一批次选取两种睡袋、金属架、立式烟灰缸。两组都只挂这四项，周围地毯和衣物保持原样。第一组复用原主色，第二组保留替换主色。生成时核对全部原版依赖、XY 转换记录和输出 SHA-256，逐字节复读两组共有的四张 BC5 法线及四张 BC7 ORM。此处不增加已移植 ID 数量。

~~~powershell
node scripts/remix-props.cjs sample-v1 original
node scripts/remix-props.cjs sample-v1 reference
node --test tests/runtime/remix-props.test.cjs
& $py tests/resources/test_remix_compare.py
./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -PbrPackRoot build/perf/remix-props-sample-v1 -DdsExpected props
./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -PbrPackRoot build/perf/remix-reference-sample-v1 -DdsExpected props
& $py scripts/remix-compare.py 271ee0fe3d 145564b505
~~~

两组挂载根目录分别为 build/perf/remix-props-sample-v1、build/perf/remix-reference-sample-v1，重复运行需换用新批次名。核验用各自的 local 目录及对应 console.log 调用 remix-evidence.cjs。只有两组均命中四项，且只改变主色，才适合判断褶皱和反射变化是否与主色有关。

本轮使用 m2-xy。271ee0fe3d 原主色、145564b505 替换主色分别上传 8、12 张 DDS，四项均已绑定和绘制，均有 IBL。两组的 hashes.csv 相同，与双图三组相比 engine.dll、client.dll 已变化，不能混为同构建。区域测量（`../scripts/remix-compare.py`）复核模块摘要、退出状态、截图对应的眼位与角度，确认未改动的地毯区域均为平均灰度 25.08、水平相邻绝对差均值 2.46。

| 道具 | 原主色 | 替换主色 | 结论 |
| --- | ---: | ---: | --- |
| 绿色睡袋横向差值 | 0.89 | 0.34 | 原主色保留了更多褶皱 |
| 蓝色睡袋横向差值 | 1.42 | 0.91 | 原主色的缝线和暗部纹理更容易辨认 |
| 货架右中层平均灰度 | 15.06 | 15.58 | 两张均有三角形明暗分界，单换主色无法解决 |
| 烟灰缸局部平均灰度 | 15.26 | 29.97 | 换回原主色明显压低亮度，边缘仍偏青 |

两种睡袋、货架和烟灰缸均保留原版。下文的原主色、法线、ORM 与探针对照用于解释当时的差异，保留作回归样例。

### 四项道具的反射与细节复核

运行 `& $py scripts/remix-prop-audit.py`。此离线复核（`../scripts/remix-prop-audit.py`）只读隔离原包、m2-xy 的转换记录和已归档画面。需要 Pillow、NumPy、xxhash 及 Node。按原包优先级复核 12 份依赖的 VPK 路径和 CRC，再用主色对照脚本（`../scripts/remix-props.cjs`）复读 271ee0fe3d、145564b505 的选材、上传和绘制。两组分别上传 8、12 张 DDS，四件均有 IBL 绘制。另将旧构建 75a58323ef 无包与 bc6a88438e 整批替换单独成对，分组核对模块与机位。两代构建之间不作单变量归因。

| 材质 | 原版遮罩与候选 ORM | 画面证据与取舍 |
| --- | --- | --- |
| 绿色 sleeping_bag1 | 原反射遮罩 256×128，灰度 0～237、145 级。候选粗糙度和金属度均值 0.622、0.095 | 右上睡袋在原主色下能分辨更多细褶，换主色后横向差值从 0.89 降至 0.34。保留原版，下一组沿用原主色并单独验证反射遮罩 |
| 蓝色 sleeping_bag2 | 原反射遮罩 256×128，灰度 0～236、148 级。候选均值 0.513、0.027 | 前景蓝布中央压线和翻边在替换后变淡，横向差值从 1.42 降至 0.91。保留原版，复核翻边与缝线在手电下能否辨认 |
| shelves_metal | white50_ref 为 16×16 纯色 RGB (101,102,101)，原 HDR 子块饱和度 0.2。候选均值 0.481、0.613 | 右侧中板暗带与左邻灰度在原主色下为 7.75、17.37，替换后为 8.00、17.74。旧构建无包为 22.52、21.14，整批替换为 8.00、17.74。保留原版。固定原主色撤法线后暗带仍在，撤 ORM 后消失。继续按下文分离通道并核对探针反射。当前画面不能确定为切线接缝 |
| ashtray_stand001 | VMT 用底色 Alpha 作 Phong 遮罩，共 228 级，未声明 envmap。原法线全图 RGB (129,128,255)。候选均值 0.369、0.385 | 右缘均值从原主色 RGB (14.60,22.36,17.17) 变为 (24.02,38.16,30.63)，两组均偏绿。旧构建无包为 (10.36,9.32,6.69)。保留原版，优先对照遮罩与探针贡献，单独压低主色亮度仍会留下偏色 |

货架沿 y=394～413、x=722−2(y−400) 每行向右取 6 像素，左邻平移 −24。烟灰缸沿 y=165～225、x=round(1257−0.9(y−155)) 每行向右取 5 像素。坐标沿用上节截图，排除瓶子、发光拾取物和 HUD。遮罩统计取原始 mip 0，ORM 均值取候选 mip 0 的 G、B 通道除以 255，包含未使用的 UV 区域。四项法线逐级转换记录的最大角度均方根误差依次为 1.82°、1.98°、0.36°、1.73°。当前着色器（`../src/materialsystem/shaderapidx11/pbr_common.hlsli`）按 RGB 读取主色，ORM 改变粗糙度、漫反射和镜面反射。复用原主色不能恢复原 Phong 的 Alpha 遮罩，ORM 均值也不能直接换算成原反射强度。本轮没有改包或重跑实机。

在同一 m2-xy 批次下用 四道具脚本（`../scripts/remix-props.cjs`） 的 shelf-no-normal 和 shelf-no-orm 模式各生成一份独立包。保持原主色，只从货架撤掉指定纹理，其他三件与 original 组一致。按上文 props 命令替换包根，分别跑 remix-props-m2-xy、remix-shelf-no-normal-m2-xy 和 remix-shelf-no-orm-m2-xy。条带测量（`../scripts/measure-remix-shelf.py`）复读三组脚本、模块、机位、通道与绘制记录。

~~~powershell
python scripts/measure-remix-shelf.py ee81d1e6fe a89f0e1e0e c223507898
~~~

暗带与左邻平均灰度依次为 7.750 / 17.333、8.100 / 17.458、22.433 / 22.275。20 行中暗带更暗的行数为 20、20、9。撤 ORM 后着色器使用遮蔽 1、粗糙度 0.5 和金属度 0，不能区分这三项贡献。继续保留原版。

#### 货架 ORM 分通道

使用同一个已审核的 m2-xy ORM，逐级解码并重编全部 11 级。保留一份全通道重编码对照，其余三份各只替换一个输入通道。安装编码依赖后在未占用的 remix-shelf-orm-v1 路径运行。工具检查输入摘要、每级尺寸、输出以及另外三件道具的内容。

~~~powershell
$env:PYTHONPATH=(Resolve-Path build/tools/courtyard-codec).Path
python scripts/remix-shelf-orm.py
node scripts/remix-shelf-orm.cjs --build
foreach ($v in 'recode','ao','roughness','metallic') {
    ./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -DdsExpected props -PbrPackRoot "build/perf/remix-shelf-orm-v1/$v"
}
python scripts/measure-shelf-orm.py ee81d1e6fe a65b3f6824 8bf617a74a 08afe99298 86f2fd2730
~~~

| 输入 | 暗带 | 左邻 | 左邻减暗带 | 暗带较暗的行数 |
| --- | ---: | ---: | ---: | ---: |
| 原输入 | 7.750 | 17.333 | 9.583 | 20 |
| 重编码 | 7.742 | 17.367 | 9.625 | 20 |
| R 遮蔽 255 | 7.742 | 17.342 | 9.600 | 20 |
| G 粗糙度 128 | 8.583 | 11.875 | 3.292 | 20 |
| B 金属度 0 | 22.400 | 24.383 | 1.983 | 13 |

区域测量（`../scripts/measure-shelf-orm.py`）先比较重编码与原输入，后面三行各自对照重编码。粗糙度固定后主要是左邻变暗。金属度归零后暗带与左邻均变亮，暗带增幅更大。两个通道均影响亮度差。BC7 有损，三个目标通道的顶级解码范围分别为 247～255、126～132 和 0～2，其他通道也有轻微波动。原 R 已接近满值，此组不测试大范围遮蔽变化。保留原版货架，换角度确认探针反射变化后再评估局部材质。

#### 货架探针与屏幕空间反射

~~~powershell
foreach ($mode in 'off','probe','full','confidence') {
    ./scripts/check-visual.ps1 -Scene remix_batch -Quality 3 -DdsExpected props -PbrPackRoot build/perf/remix-props-m2-xy -ShelfReflection $mode
}
python scripts/measure-shelf-reflections.py 60e44f706c 07a5126fd2 a7301e83bb 6b5dc9af0c
~~~

固定原主色、BC5、ORM、曝光和手电，眼位从 (2194,6280,2728) 沿 X 每次移动 8 单位，到 2226 后原路返回。每轮 16 张图，含 9 张往返。对照相同位置的右侧搁板区域，三轮成图的往返最大平均灰差分别为 0.117、0.124、0.221。五个位置只开探针相较全关改变 1.06～1.43 级，补上 SSR 后相较只开探针改变 1.29～9.56 级。仅比较同一机位的区域，不将相邻机位视作同一组纹素。

| 中间机位首次经过 | 斜带 | 左邻 |
| --- | --- | --- |
| 无 IBL 和 SSR | 6.375 | 5.567 |
| 仅 IBL | 7.683 | 6.825 |
| IBL 与 SSR | 7.758 | 17.333 |
| SSR 置信度显示灰度 | 1.617 | 184.617 |

按上文两条各 120 像素的取样带复查。斜带与左邻的反差主要来自左邻在 SSR 开启后变亮，斜带仍接近探针结果。模式 13（`../src/materialsystem/shaderapidx11/scene_composite.hlsl`）显示的低置信度区域与斜撑轮廓对应，调试视图绕过 SMAA，显示灰度不代表线性置信度。该结果不足以断言反射射线错误。继续保留原版货架，不对全局反射作补偿。

## C1 四图组合包与覆盖

组合脚本（`../scripts/c1-materials.cjs`）从上述 m2-xy 的 22 项中保留 18 项，追加 stock 的 8 项和[庭院](courtyard-surface.md) channels-v1 的 bc4-half 一项。两个睡袋分别保留原版褶皱和缝线。金属架按[反射对照](#货架探针与屏幕空间反射)保留原版。立式烟灰缸保留原版，待消除偏青边缘。四项都移除全部增强通道。合计 16 个世界材质、11 个模型材质，去重后 45 张 DDS。

前置输入为隔离开发树的五组 pak01 和四张 BSP。按前文完成全量审计与庭院 sample-v1 采集。以下前两行仅用于缺少对应输入的新工作区，已有同名输入时直接从第三行开始。预览包每次用新名称，脚本拒绝覆盖。

~~~powershell
node scripts/remix-batch.cjs m2-xy $py
node scripts/courtyard-pack.cjs sample-v1 channels-v1
node scripts/c1-materials.cjs sample-c1
node --test tests/runtime/c1-materials.test.cjs tests/runtime/remix-evidence.test.cjs tests/runtime/import-pbr.test.cjs
~~~

输出到 build/perf/c1-materials-sample-c1。仅 local 供挂载。sources.json 记录输入报告摘要、材质取舍和清单 SHA-256。coverage.json 记录 BSP 与机位脚本摘要、逐图 VMT 链、纹理来源、CRC、尺寸和每项依赖复核。review.csv 按跨图射线命中数和面积排序，每图每根一行。对已有包且尚无报告的目录使用 `node scripts/c1-materials.cjs v2 --audit`，只补两份报告。此次 v2 和独立重建 a3-verify 的 coverage.json 字节相同。

| 包 | materials.kv 的 SHA-256 | 探针处理 |
| --- | --- | --- |
| v1，复刻加 `--fixed` | `cea1e190eb6f01e45026e342c81c6eaf935395dcb8058d749401345b0190f7a4` | concrete_floor_02 固定街道探针，仅留对照 |
| v2，默认 | `d2658f80a92cb85394dd067a8353f7d3256f0794c7b03902210296d29c784af9` | 去掉该行，交由当前地图选探针。街道有 214 个面，中庭也有 20 个面。两包 DDS 不变 |

按本图内嵌 PAK 优先，再按 update、DLC3、DLC2、DLC1、本体查找。逐图重算所有 27 项有序依赖摘要，四图均匹配。以下按 BSP 材质字符串表去重，沿 Patch 找到非 tools 的 LightmappedGeneric 与 WorldVertexTransition，四图去重得 301 个根。直接引用只计世界模型上路径与清单完全相同且有面的项。未将派生 Patch、子模型或 11 个模型材质计入直接引用。

| 地图 | 原引用 | 世界变体 | 世界根 | 包内直接引用项 | 直接引用面 / 候选世界面 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 酒店 | 227 | 205 | 108 | 15 | 4026 / 7997 |
| 街道 | 224 | 195 | 150 | 8 | 926 / 4779 |
| 商场 | 269 | 244 | 98 | 1 | 366 / 9549 |
| 中庭 | 267 | 246 | 83 | 3 | 217 / 4325 |

从[快验脚本](../tests/runtime/c1quick.txt)取固定机位，眼高估计为 62 单位，每处向世界凸面投射 17 × 9 条射线，取最近正面。主色均来自 left4dead2/pak01_dir.vpk。未模拟道具或子模型遮挡、位移曲面和透明混合。机位、面数和摘要只能筛选复核对象。

商场 1 号贴墙，保留作近景。新增 hall 位于 (2464, -160, 36)，角度 (9, -90, 0)，朝底层长廊。执行 `node scripts/c1-materials.cjs hall-v1` 后，build/perf/c1-materials-hall-v1 下的报告包含该机位，清单与 v2 相同。下表商场按 0、1、hall 顺序列出射线命中条数，中庭按 0、1 顺序。

| 图与根材质 | 变体 / 面 | 逐机位命中 | 主色尺寸、CRC32 | 保留原版原因 |
| --- | ---: | ---: | --- | --- |
| 商场 buildings/carpet002 | 1 / 169 | 79 / 0 / 0 | 512² e011ad7c | 先核对绒面方向、重复和暗部，不能套用 carpet003 |
| 商场 plaster/plaster_int_18 | 1 / 529 | 34 / 0 / 18 | 512² 6c863b74 | 复核涂层色调和颗粒 |
| 商场 concrete/concrete_ext_13 | 8 / 146 | 0 / 82 / 0 | 512² 06e3cc82 | 保留 SSBump 和地图变体 |
| 商场 tile/tile_int_04 | 6 / 104 | 0 / 30 / 0 | 512² f5bbb522 | 保留 SSBump 和地图变体 |
| 商场 props/metallockers003b | 1 / 530 | 0 / 25 / 0 | 256 × 512 860e344a | 先检查金属和漆面分区 |
| 商场 tile/tile_mall_floor00 | 6 / 512 | 0 / 0 / 57 | 512² 3f5c0b39 | 同一主色跨图使用，需分别保留两图探针及 SSBump |
| 商场 tile/tile_mall_walltrim00 | 11 / 387 | 0 / 0 / 18 | 256² f849a29a | 保留本图 Patch，另查共用主色的 cheap 版本 |
| 中庭 tile/tile_mall_floor00 | 18 / 229 | 50 / 91 | 512² 3f5c0b39 | 保留 SSBump 和本图探针 |
| 中庭 wood/mall_woodtrim00 | 20 / 176 | 2 / 21 | 512² 434d0e36 | 须逐一核对 Patch 的探针 |
| 中庭 plaster/plaster_ext_02 | 1 / 176 | 4 / 11 | 512² eeab90f0 | VMT 存在复杂字段，需手工核对 |
| 中庭 wood/wood_ext_05 | 1 / 53 | 3 / 3 | 512² a5a78ee4 | 先检查木纹比例和接缝 |

已解析的世界纹理路径均能找到 VTF。商场两种玻璃的 17 个变体和中庭上述灰泥共 18 条复杂记录，详见 coverage.json 的 complex 字段。静态解析未验证条件键和嵌套字段的运行时效果。下述地砖试验验证同一根材质的地图 Patch 和探针依赖，不代表新增 24 种材质。

复读 build/perf/install-c1preview03 的隔离记录，两组均有四图标记、C1_QUICK_END 和退出码 0，模块摘要相同。增强组 7169f50022 的 v2 清单上传 45 张 DDS，27 项均见绑定和绘制。空包组 231344c565 无 DX11_PBR 绘制。这次采集早于 hall，只说明分开启动的两组差异。仍需另验新增机位、运行中停用恢复及正常战役通行。

~~~powershell
$dir='build/perf/install-c1preview03'
node scripts/remix-evidence.cjs "$dir/Game Root/enhanced/packs/local" "$dir/enhanced-c1_7169f50022/console.log"
~~~

### 商场地毯 carpet002 缺口

按五组原版 VPK 优先级复读，`materials/buildings/carpet002.vmt` 位于本体 pak01_011.vpk，CRC32 为 `b58e7b69`。LightmappedGeneric 仅指定同名主色、carpet 表面类型和 l4d2 关键词。主色位于 pak01_007.vpk，CRC32 为 `e011ad7c`，VTF 7.4、512²、单帧 DXT1、10 级 mip、标志 0。以 left4dead2/pak01_dir.vpk 为来源按 VMT、VTF 顺序得到 `crc32:36e6d2c8`。五组中仅这一份 VMT 直接引用该主色，没有同 CRC 的其他 VTF。商场有 169 个世界面，酒店另有 4 个，中庭仅见材质表引用。

用 VTF 分级读取器（`../scripts/remix-hashes.py`）逐级计算压缩块哈希，顶级 XXH3-64 为 `A183A37153139AFA`，XXH64 为 `B3F6CD7E33630878`。全部 20 个结果均未命中固定提交 723bfb0 的 [86 个材质 ID](remix-identities.csv)。同法复核 carpet003、003b、004、005、005b 均能命中。上游[地毯通道](remix-dds.csv)只给 003 和 005 指定中心纹样法线与粗糙度，给 003b、004、005b 指定另一组。002 缺少两组中任一组的绑定依据。

暂留原版，不沿用酒店地毯的主色、法线、粗糙度或兼容层常量。待取得可核验的 002 同源图层或原始制作用图，再检查纹样位置、方向、重复尺度和跨图效果。本次未生成单验包。

### 商场与中庭地砖的独立试验

地砖工具（`../scripts/c1-tile.cjs`）只处理两张已核对 SHA-256 的 BSP。商场 6 个 Patch 共 512 个面，中庭 18 个 Patch 共 229 个面。按完整的 `maps/<地图>/tile/tile_mall_floor00_<坐标>` 名字生成 24 条记录。没有为根 VMT 或共用主色的 cheap 版本注册替换。v2 预览包仍保持原来的 27 项。

按以下顺序逐项计算来源摘要。每个地图内嵌文件均以 `maps/<地图>.bsp` 为来源，三个原版依赖均取 left4dead2/pak01_dir.vpk。

| 顺序 | 文件 | 校验依据 |
| --- | --- | --- |
| 1 | 本图内嵌的坐标 Patch VMT | 直接引用名、Patch CRC 与本图路径 |
| 2 | tile/tile_mall_floor00.vmt | CRC32 2c5047e1，LightmappedGeneric |
| 3 | tile/tile_mall_floor00.vtf | CRC32 3f5c0b39，原版 DXT1 主色 |
| 4 | tile/tile_mall_floor00_height-ssbump.vtf | CRC32 9fa6cd60，DXT5、标志 0x08002000，保留原版定向光权重和反射遮罩 |
| 5 | maps/本图/c坐标.vtf | 24 个 LDR 探针均为 32²、6 级、CRC32 c01abb64 |
| 6 | maps/本图/c坐标.hdr.vtf | 24 个 HDR 探针均为 32²、6 级、格式 24，CRC32 各异 |

[LoadCubeMap](../src/materialsystem/shadersystem.cpp)按 HDR 模式选择同名 .hdr.vtf。只校验 LDR 会漏掉独立覆盖 HDR 的情况。对具体 maps/ 探针，纹理依赖遍历（`../src/materialsystem/pbr_pack.h`）在原 LDR 后追加 HDR。两者均需匹配。商场 hall 的 3734_-707_8 使用 HDR dbb1a61a，六项摘要 `crc32:f84f490f`。中庭两机位对应 -4462_-3711_65，HDR 21bd9ae1，摘要 `crc32:22ca9cb3`。

离线法线提取（`../scripts/c1-tile-normal.py`）按 ShadeWorld（历史文件 `a2468fb:src/materialsystem/shaderapidx11/world.hlsl`） 把原版 SSBump 的 RGB 权重乘以三个基向量并归一化，只将切线方向 XY 编码为 BC5。保留 512² 到 1² 的全部 10 级，逐级反解 BC5，与该级原始权重得到的单位方向比较。顶级角度 RMS 为 0.28044°，最差级为 0.55723°，最大单像素误差 1.558593°。这只衡量方向编码误差，不能证明滤波或实机观感一致。原 alpha 顶级取值覆盖 0 至 255，继续作为反射遮罩乘原 tint 0.125。包仅声明 original_albedo 和 normal，保留原主色，不提供外部探针、推测粗糙度图或金属度图。粗糙度 0.5 和金属度 0 为引擎默认值，未做物理标定。

沿用上文的 Node、Python、xxhash、Pillow、NumPy 和 ispc_texcomp 环境。每次指定新名称。hdr01 与 hdr02 分别重建，audit.json 字节相同。独立挂载根为 build/perf/c1-tile-hdr01，清单 SHA-256 为 `d727afa66d6501f716a122514e5ff103fabf23de14d25e546bd9ed8495f4e0e3`，唯一一张 DDS 为 `280d9072101d88e9e1d3c06680c37babea2af7487e21798dbf9c1ca0a0caa2e7`。早期 pilot01 只含五项依赖，留作不匹配对照。

~~~powershell
node scripts/c1-tile.cjs mask01 $py
& $py tests/resources/test_c1_tile_normal.py
node --test tests/runtime/c1-tile.test.cjs tests/runtime/c1-materials.test.cjs tests/runtime/remix-evidence.test.cjs tests/runtime/import-pbr.test.cjs
~~~

mask01 在 `audit.json` 的 `normal.levels[].reflectionMask` 中逐级记录 Pillow 解码后按行排列的 Alpha 字节 SHA-256、不同值数量、两端计数和乘 tint 后的统计。顶级 262144 个纹素有 254 种值，其中 2715 个为 0，39 个为 255。按 PbrReflectionMask（`../src/materialsystem/shaderapidx11/pbr_channels.hlsli`） 计算的单通道均值为 0.038023848。用均值替代整层遮罩时 RMS 误差为 0.012432489，这是所有常量能达到的最小误差。直到 1² 该误差才降为零。此值反映纹素差异，不能据此推算屏幕亮度或 GPU 过滤误差。与 hdr01 逐字节比较，normal.dds 和 local 下三个文件一致，去掉新增统计后两份审计内容一致。

带 -tracevpk 和 -dx11stats 实机采集后，把实际挂载的 local 与对应 console.log 传给 `node scripts/c1-tile.cjs --match $local $log`。检查器重读 BSP、清单和 DDS，按序比较六条 PBR_SOURCE、PBR_DIGEST 和 PBR_PACK，并要求两个重点 Patch 都有 DX11_PBR 绘制记录。整段日志中的绘制次数不能换算为画面覆盖率。

首次隔离记录 build/perf/tile_2557931f 使用 hdr01，双图 7 张截图，退出码 0。逐条复核 24 × 6 条来源及 24 个摘要全部匹配，单张 BC5 仅上传一次。24 项均绑定后报 unsupported_material，增强绘制为 0，检查器拒绝通过。商场 hall 可见扶梯左侧和前景地砖。中庭 0 号被展车遮挡较多，优先复核 1 号左下方地砖。

诊断组 d58215fe 显示原 SSBump 尚未成为纹理。补齐加载后，ce71f026 双图结束并退出 0。以下命令核对 24 项六条来源与绑定、1 张上传和 10 项实际绘制，其中商场 4 项、中庭 6 项。两处重点均记录 BC5、IBL、5 级探针和 16 倍 HDR 比例。其余 14 项只确认绑定。

~~~powershell
node scripts/c1-tile.cjs --match build/perf/c1-tile-hdr01/local build/perf/tile_ce71f026/console.log
~~~

与首次回退组对照，1280 × 720 截图中商场 hall 扶梯左侧 (325,474) 至 (572,619) 的平均灰度为 149.02 和 148.88，中庭 1 号左下 (223,535) 至 (428,594) 为 58.06 和 58.08。按 Pillow 的 L 灰度取左上含、右下不含的矩形。地砖缝线仍可辨认，未见成片过亮。两次模块摘要不同，仅用于排查明显异常，仍需同构建开关包与移动视角验收。

### 51 项组合包与逐图判据

默认命令仍产生原来的 27 项和 45 张 DDS，`--tile hdr01` 在末尾追加 24 个地砖 Patch，去重后为 46 张 DDS。`--surface` 可独立替换庭院样板，输入为 build/perf/courtyard-packs 下对应版本的 soft/local。三种组合都去掉固定街道探针。`--fixed` 只供 27 项旧版对照，不能与两项扩展同时使用。

~~~powershell
node scripts/c1-materials.cjs tile01 --tile hdr01
node scripts/c1-materials.cjs tile-soft01 --tile hdr01 --surface soft-v1
node scripts/c1-materials.cjs tile-soft02 --tile hdr01 --surface soft-v2
~~~

| 输出名称 | materials.kv 的 SHA-256 |
| --- | --- |
| tile01 | `88ba07b7f98556e9c2922de8aabd26fafad770f92bb57e1942c053c2647cd9f3` |
| tile-soft01 | `7e657696c821fab6e72b987b62045a575b9162521f1cebba3b0bce5c1dfa32d7` |
| tile-soft02 | `80fc21bf78b49e87031c9339f7edbcf3982c1165de9ec19672a823fad1ff4973` |

每图只复核全局 27 项及本图 Patch。coverage.json 将其他地图的条目单列为 otherMaps，不记为缺失。本图 Patch 须有实际世界面、两级 VMT 链、原版主色、SSBump 和同坐标两种探针。review.csv 将这些路径标为 pack_patch。以下数值来自三个组合包的离线复验。新增 Patch 跨图仅对应一个世界根。

| 图 | 已核摘要 / 其他地图 | 直接引用根 / 变体 | 其中地砖面 | 直接引用面 / 候选世界面 |
| --- | ---: | ---: | ---: | ---: |
| 酒店 | 27 / 24 | 15 / 15 | 0 | 4026 / 7997 |
| 街道 | 27 / 24 | 8 / 8 | 0 | 926 / 4779 |
| 商场 | 33 / 18 | 2 / 7 | 512 | 878 / 9549 |
| 中庭 | 45 / 6 | 4 / 21 | 229 | 446 / 4325 |

快验后执行 `node scripts/c1-materials.cjs --match $local $log`，路径必须对应实际挂载目录与该次日志。默认版要求 27 项均绑定、绘制并上传 45 张 DDS。扩展版要求 51 项均绑定、46 张 DDS 上传、原 27 项全部绘制、24 个 Patch 的六项来源和摘要全部匹配、商场 hall 与中庭两个重点材质均实际绘制，拒绝地砖回退。其余未绘制的已绑定 Patch 逐项列在 boundOnly，不假定固定机位能覆盖整张地图。

隔离目录 install-c1preview07 挂载 tile-soft01 的 0f824f5f86 组已完成四图，15 张截图，退出码 0。复读 46 张 DDS 上传，51 项均绑定，37 项见绘制。24 个 Patch 全部通过来源核对，商场 4 项和中庭 6 项绘制均有 IBL，另 14 项仅绑定。

~~~powershell
$dir='build/perf/install-c1preview07'
node scripts/c1-materials.cjs --match "$dir/Game Root/enhanced/packs/local" "$dir/enhanced-c1_0f824f5f86/console.log"
~~~

### 地砖补充路线

独立双图场景（`../tests/runtime/c1_tile_route.txt`）复用 install-c1preview07 的 tile-soft01，主线 15 图不变。商场 7 个机位经过扶梯、转角、上下层走廊和警报室，中庭 13 个机位查看各层油桶、店面和展车加油口。驱动（`../scripts/check-c1-tile-route.ps1`）在独立目录保存截图、脚本、日志和 route.json。检查器（`../scripts/c1-tile-route.cjs`）按每次归档的 scenario.txt 核对机位顺序、眼高和角度，复核每个 Patch 的六项来源、绑定和绘制。未绘制项列入 boundOnly 并以非零退出。

~~~powershell
node scripts/c1-tile-route.cjs --plan
node --test tests/runtime/c1-tile-route.test.cjs tests/runtime/c1-tile.test.cjs tests/runtime/c1-materials.test.cjs
pwsh -NoProfile -File scripts/check-c1-tile-route.ps1 -Run c1preview07
$dir='build/perf/install-c1preview07'
node scripts/c1-tile-route.cjs "$dir/Game Root/enhanced/packs/local" "$dir/tile_dce9c642c2/console.log"
~~~

16fa059627 与调整后的 dce9c642c2 均退出 0，各 20 张截图。两次均见商场 6 项和中庭 18 项绘制，补齐主线快验只绑定的 14 项。24 条记录合计关联 741 个世界面，未逐面验证像素。初版警报室被机柜挡住，调整至 (845, -5150, 540) 后可正视警报箱。中庭升降梯旁初版左下有白边，调整至 (-4012, -3005, 540) 后能看到暗处油桶。update 下的 NAV 16/14 分别有 6334、1838 个区域。实体补丁中的关警报按钮和 pour_target 位于 (988, -5176, 584.22) 和 (-4826, -3555, 70)。这些机位使用自由视角，不验证正常跑图、按下按钮或倒入燃油。

商场 2775_-2876_-71 和中庭 -4989_-4432_336 各只有 3 个窄面，中庭 -2251_-4853_608 唯一的地砖面在围网后。三处向上的面与同高 NAV 无重叠，保留邻近观察角度。mall_corner 受门框和柱子遮挡，atrium_shop 隔着围网，atrium_storefront 有木板和提示遮挡。它们只作材质命中证据。比较地砖画质优先看 mall_hall、atrium_top_east 及加油口左侧。

### 可选的四件幸存者服装

在已完成[四件身体材质的离线审计](pbr-materials.md)并生成 survivor-pbr-body-bc5-v1 后，可给普通 C1 包追加 `--survivor bc5-v1`。组合前复核独立包清单、四组 VMT、主色与原法线来源及 2048²、12 级 BC5 内容。保留原主色和粗糙度 0.72。该选项与地砖、庭院表面可分别启用，历史固定探针包除外。未带地砖时共 31 项、49 张 DDS，带地砖时为 55 项、50 张 DDS。

~~~powershell
node scripts/c1-materials.cjs survivor01 --tile hdr01 --surface soft-v1 --survivor bc5-v1
$dir='build/perf/install-c1preview11'
node scripts/c1-materials.cjs --match "$dir/Game Root/enhanced/packs/local" "$dir/enhanced-c1_275221180f/console.log"
~~~

survivor01 清单 SHA-256 为 `dd1762fb3338b04720749ab0de528e0f9f729de2f8a92dd82a8a6ca1f51e8d36`。四图适用项 31、31、37、49，均匹配原资源依赖。模型不计入 301 个世界材质根。快验仍要求原 27 项全部绘制、24 项地砖绑定并核对来源，另要求四件服装绑定、至少三件模型绘制及基础蒙皮法线生效。引擎按基础和投影通道分别记录首次蒙皮绘制，只能按通道确认。若记录投影则要求法线开启且 IBL 关闭。地砖补充路线也接受此包，判据仍只覆盖 24 项地砖。

隔离快验 275221180f 退出 0，55 项绑定、50 张 DDS 上传、41 项绘制。其中原 27 项、地砖 10 项、服装 4 项，余下 14 项均为地砖。基础蒙皮首条为 Nick，投影首条为 Rochelle，均有法线且 IBL 关闭。此结果只说明会话内绘制，服装近景和手电对照仍看独立样板。

### 55 项候选的两次绘制记录核对

汇总检查器（`../scripts/c1-preview-audit.cjs`）从原始日志重算绑定和绘制，核对两个归档的 ZIP、清单、导入报告和各自测试脚本摘要。它还重读四图 BSP 和 VPK，逐图核对适用项及依赖。命令只读原包与隔离归档。

~~~powershell
$dir='build/perf/install-c1preview11'
node scripts/c1-preview-audit.cjs build/perf/c1-materials-survivor01 "$dir/enhanced-c1_275221180f" "$dir/tile_a2f7f8912b"
node --test tests/runtime/c1-preview-audit.test.cjs tests/runtime/c1-tile-route.test.cjs tests/runtime/c1-materials.test.cjs tests/runtime/c1-tile.test.cjs
~~~

快验 41 项与补充路线 24 项地砖按完整材质名相交 10 项，新增 14 项恰为快验全部仅绑定项，合并共 55 项。补充路线 24 项都有 IBL 绘制。下表的适用项包含全局模型，世界面只统计 BSP 世界几何，新增列只统计快验未绘制的地砖 Patch 所关联的面。不能从这些面数推算屏幕面积或逐面可见性。

| 地图 | 适用项 | 直接引用世界面 / 全部世界面 | 地砖快验 + 新增 | 新增关联面 |
| --- | ---: | ---: | ---: | ---: |
| 酒店 | 31 | 4026 / 7997 | 0 + 0 | 0 |
| 街道 | 31 | 926 / 4779 | 0 + 0 | 0 |
| 商场 | 37 | 878 / 9549 | 4 + 2 | 119 |
| 中庭 | 49 | 446 / 4325 | 6 + 12 | 119 |

第一次补充路线 4e6f0e5ac2 虽有 24 项地砖绘制，中庭切图后日志里 noclip ON 早于实际解除暂停。10 个机位眼高偏低 3.96875，atrium_middle_east 的 Y 另偏移 12。汇总保留 11 个偏移记录并退出 1。仅把中庭解除暂停后的 Test_Wait 从 5 调至 18，a2f7f8912b 中解除暂停先于 noclip ON，20 个机位均按原 0.05 容差通过。上述并集使用后者。两件睡袋的褶皱与缝线、货架斜向暗带和烟灰缸青边仍按[四项道具复核](#四项道具的反射与细节复核)保留原版，均不在 55 项分母中。

## 刷纹混凝土实机对照

离线样板脚本（`../scripts/remix-floor.cjs`）只处理已审查的 717B3F9174312EB4。先用上面的 --all 生成审计结果，再运行以下命令。重试时更换 sample-v1 及下方目录名。脚本核对固定提交、单层唯一命中、原版 VMT、主色 CRC、地图直接引用和 BSP 内嵌覆盖，再从本地 Git 对象提取 hq_world 和三张原始 DDS，按与批量工具相同的步骤重编码法线。输出只在 build/perf，不进入安装包。

~~~powershell
node scripts/remix-floor.cjs sample-v1 $py
$base='build/perf/remix-floor-sample-v1'
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3 -PbrPackRoot "$base/valid" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3 -PbrPackRoot "$base/retry" -DdsExpected roughness -ExpectPackRetry
~~~

以下为重编码前的隔离 Release 记录，证据目录为 build/perf/remix_floor-vis_ 加下表后缀。场景使用 c1m2_streets 内高程 384 的地面，在相同曝光下检查普通视角、手电切换、材质重载和近景。最后一张 walk 的可见表面为带标线的路面，不能仅凭 BSP 同名面就把它当作该材质的画质证据。

| 后缀 | 实际结果 |
| --- | --- |
| a5d7154051 | local 命中 crc32:27e2df72。主色 BC7、法线 BC5 和粗糙度 BC4 均为 2048²、12 级。普通视角刷纹较细，近景恢复颗粒与划痕。切换手电有响应，重载后仍命中 |
| 6730837b8b | 同构建无包启动，无该材质独立绑定和 PBR 绘制，原版近景较模糊 |
| 5db74ff7e1 | local 粗糙度文件仅保留 148 字节头，初次与重载均报 unavailable_channel，随后 base 完整命中。相同通道和字节沿用纹理缓存，三张图只上传一次 |

校验按最终清单文件的 SHA-256、运行时通道编号和内容 MD5、尺寸、级数和绘制标志核对。首次故障组 ab5bd9c2a0 的检查误要求 base 再上传相同贴图，修正检查后重跑。此处绘制记录为 ibl=0，未给原版无指定探针的材质强加庭院探针。仍需验证法线方向、独立粗糙度的贡献和合适的反射来源。该次实机结论仅适用于这一个材质。
