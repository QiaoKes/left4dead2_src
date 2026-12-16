# PBR 材质规范 v1 与独立增强包

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `a2468fb` 或所述提交查阅。当前入口见[基础版索引](README.md)。

**PBR 是可选的材质输入。** 原版和旧 Mod 即使没有增强包，也按实际生效的着色语义参与[通用光照](architecture.md#通用材质与光照)。本文约定不透明刚体道具、单层世界和[普通蒙皮样板](#普通蒙皮样板)的显式增强。`-dx11quality 1` 启用 PBR 与 IBL，`-dx11ibl 0` 关闭 PBR 探针反射，`-dx11pbr 0` 保留旧材质路径。改变参数后重启客户端。

## 职责边界

| 环节 | 职责 |
| --- | --- |
| 材质作者或离线工具 | 现行 v1 声明与试包使用 VMT/VTF，可装入 VPK。3.1 独立包输出 DDS 和 KeyValues。贴图制作、通道处理、USD 解析及打包全部在游戏外完成 |
| 引擎加载材质 | 按现有挂载顺序解析最终生效的 VMT，检查版本和所需资源，选择已有着色路径，加载并绑定成品贴图。材质重新加载时重新选择 |
| 引擎绘制 | 使用已选着色器、贴图和常量计算光照。禁止逐帧探测增强文件、推断旧参数或生成替代资源 |

游戏启动、地图加载、首次使用及后台线程都不扫描 Mod 做升级，不生成转换缓存，不调用外部工具或 AI 模型，材质系统只读原版资源、addons 和 Workshop。用户设置沿用原路径，可重建索引另存于 [enhanced/cache/](architecture.md#目录与写入边界)。正常资源读取、GPU 上传和 PBR 着色本身仍有成本。

## 统一光照与三类材质输入

下表按实际生效的资源区分输入。共用光照与后处理按表面和视图选择适用的贡献，具体能力见[无包画质对照](visual-upgrade.md#无包画质对照)。

| 输入 | 没有独立增强时 | 可用的增强方式 |
| --- | --- | --- |
| 原版材质 | 保留原图、光照贴图、法线、Phong 与遮罩等已有语义 | 按有效输入改善光照与阴影，可另选匹配的独立成品 |
| 普通 Mod，含高清换肤 | 延续实际生效的贴图、旧参数和专用逻辑 | 按同一规则参与渲染，仅在依赖匹配时使用可选成品 |
| 标准 PBR Mod | 直接验证生效 VMT 中的 v1 声明 | 有效声明优先，不叠加另一份高光 |

高清只描述贴图质量。禁止按分辨率、作者或订阅编号启用 PBR，也不能把旧 Phong 或反射遮罩直接当作 ORM。保留透明、贴花、自发光和专用效果。

## 增强包与旧 Mod

- **已实现的样例**　金属门 VMT（`../tests/runtime/pbr/coverage/materials/models/props_downtown/metal_door02.vmt`）复用原图，添加版本、基础色、粗糙度和金属度。[场景脚本](../scripts/check-visual.ps1)通过 `-vpk` 显式挂载测试包。DX11 材质代码（`../src/materialsystem/shaderapidx11/pbr_material.inl`）读取已绑定的成品输入并交给着色器。只把这个包放进未修改的原版客户端无法获得本项目的 PBR 光照。
- **独立成品**　匹配代码（`../src/materialsystem/pbr_pack.cpp`）已按有效依赖校验受支持的世界与模型输入。独立清单只引用生效的基础资源，成品使用独立路径，不抢占 VMT 优先级。两种输入共用材质对象、通道校验和着色器。通用离线增量生成另行安排。

## VMT 字段

v1 覆盖使用普通二维贴图、默认 UV0 的不透明 `VertexLitGeneric` 刚性道具、普通蒙皮和单层 `LightmappedGeneric` 世界表面。保留原着色器名和完整旧参数，扩展字段只决定 DX11 的增强路径。透明、裁剪、动画纹理、动态材质代理、旋转、偏移、翻转和其他着色器继续走原路径。单层世界表面允许正向轴对齐缩放（`../src/public/materialsystem/dx11_world_uv.h`），基础色、法线和 ORM 共用变换后的 UV，光照贴图独立。模型和独立 bump 变换仍要求单位矩阵。单层世界允许普通单帧二维 $detail 的 mode 0 调制，使用变换后主色 UV 乘 $detailscale。遮罩、SSBump 细节与其他混合模式不进入此 PBR 路径。见[庭院完整样板](courtyard-surface.md)。

| 字段 | 要求与含义 |
| --- | --- |
| `$pbrversion` | 整数 `1` 表示显式启用 v1。当前缺省与 `0` 都不启用原生 PBR。仅未声明任何 PBR 字段时允许查找独立包，显式 `0` 保留旧路径。未知版本回退 |
| `$pbrbasecolor` | 必填。RGB 为 sRGB 基础色，采样后在线性空间计算光照。可显式引用已经合适的原贴图 |
| `$pbrnormal` | 可选。线性 RGB 切线空间法线或 BC5 XY（重建正 Z），模型沿用 Source 切线基，世界表面从位置与 UV 导数重建切线基，RGB 从 [0,1] 解码到 [-1,1] 后归一化。省略时使用几何表面法线 |
| `$pbrprobe` | 仅单层世界表面可选。指定地图局部立方图路径，不带 .hdr 或 .vtf。开启 IBL 时加载，未声明时可用材质已有的有效 `$envmap`。没有可用探针则关闭环境镜面和对应 SSR 权重，保留烘焙光与手电。不要填 `env_cubemap` |
| `$pbrorm` | 可选。线性 RGB 数据，R 为环境遮蔽，G 为感知粗糙度，B 为金属度。各通道均为 [0,1]。R 为 1 表示无遮挡，G 为 1 表示最粗糙，B 为 1 表示金属 |
| `$pbrroughnessmap` | 可选。线性 BC4 粗糙度，与 ORM 互斥 |
| `$pbrroughness` | 未指定 ORM 或粗糙度图时的粗糙度常量，范围 [0,1]，默认 0.5 |
| `$pbrmetallic` | 未指定 ORM 时的金属度常量，范围 [0,1]，默认 0 |

**静态世界探针。** 未定义 `$pbrprobe` 且 `$envmap` 缺省或为动态占位符 `env_cubemap` 时，DX11 主目标的单层 PBR 尝试从当前 BSP 取样。仅限静态顶点和单位模型变换，投影光附加绘制、动态几何和离屏反射跳过。按索引扇形分面，使用面顶点平均位置向观察侧偏移 1 个单位，选取 PVS 中最近、与取样点之间没有不透明世界碰撞遮挡的有效立方图。跳过默认替代图。相邻面只有探针相同时才合并提交。查询结果随地图卸载清空，不借用上一个道具的局部探针。没有样本的地图由加载器单独持有默认立方图，卸载时解除绑定并释放引用。

用 `-dx11tracetexture concrete/concrete_floor_10` 检查每张地图前 96 个不同面中心的 `DX11_PROBE` 位置和来源，`cached` 表示是否命中查询缓存。`source=none` 表示该点没有合格探针。显式指定探针的 `concrete/concrete_floor_02` 不走自动查询。面中心判断不包含动态门和道具遮挡，也没有跨面插值，仍需同机位检查穿墙反光、相邻面接缝、换图和 `-dx11ibl 0` 对照。

**法线方向。** WARP 读回（`../tests/render/pbr_channels_test.hlsl`）与世界着色器共用切线基重建。测试以真实 BC5 XY 输入对照普通 UV、单独翻转 U 或 V、退化 UV 及退化时的光照贴图法线。它只校验引擎的方向约定，第三方贴图的绿色通道仍需对照凹凸细节与光照方向。

ORM 存在时使用三个贴图通道，忽略两个标量。省略 ORM 时环境遮蔽固定为 1，按声明读取独立粗糙度图或直接绑定标量，不生成常量贴图。扩展贴图的 Alpha 在 v1 中不参与计算。保留旧材质原有 Alpha、Phong、自发光和反射遮罩的语义供原路径使用，不把它们自动解释为 PBR 数据。

贴图引用使用相对 `materials/` 的逻辑路径，不带 `.vtf`，以正斜杠分隔。扩展贴图沿用原 VTF 容器，提前准备可直接采样的内容。字段名决定用途，文件名后缀仅为命名建议。变更已有通道语义需要提升版本号。

## 示例

原生 PBR Mod 中的 `materials/models/example/crate.vmt` 保留原材质的基础贴图，另行引用准备好的增强贴图。

```text
"VertexLitGeneric"
{
    "$basetexture"  "models/example/crate"
    "$pbrversion"   "1"
    "$pbrbasecolor" "models/example/pbr/crate_basecolor"
    "$pbrnormal"    "models/example/pbr/crate_normal"
    "$pbrorm"       "models/example/pbr/crate_orm"
}
```

纯非金属样例可省略 `$pbrorm`，显式填写 `"$pbrroughness" "0.65"` 和 `"$pbrmetallic" "0"`。手工编写的道具样例可独立验收。街道样例需先用[离线工具](visual-upgrade.md#街道庭院离线试验包)生成。

## 选择与回退

**当前实现。** 材质回退仅影响当前材质。DX11 使用兼容着色器绘制旧材质，无需加载 DX9 后端或重建设备。

1. 先由既有文件系统确定生效的 VMT，按原规则解析 Patch 和覆盖。只检查该材质的最终字段，不跨包拼接其他同名 VMT 的增强参数。
2. DX9 或关闭 PBR 时沿用原路径。DX11 开启 PBR 且没有原生声明时，按下表校验独立包。禁止依据文件名、原高光参数或遮罩猜测材质类型。
3. DX11 开启 PBR 时，只有版本、材质类型、有效参数、所引用的贴图和着色器变体均可用才启用 PBR。可选字段省略时按表中默认值处理。显式引用的基础色、法线或 ORM 缺失或无效时，整件材质回退，按材质和原因记录一次诊断，不在绘制循环重试。原材质本身损坏时沿用既有错误处理。

当前[街道试验包](visual-upgrade.md#街道庭院离线试验包)用 `-vpk` 显式覆盖同名 VMT，只供固定镜头验证。独立包由清单匹配器（`../src/materialsystem/pbr_pack.cpp`）按有效依赖选择，不要求同名覆盖。

**PBR 输入选择。** 先按原规则确定生效的 VMT、Patch 和 VTF。下表仅在全局 PBR 开启且着色器适用时执行。独立项须自带完整有效声明，禁止跨包拼凑字段。旧材质仍可参与适用的场景光照和后处理。

| 情形 | 选择结果 |
| --- | --- |
| 作者提供有效的原生 PBR | 使用作者声明，不再叠加其他增强 |
| 作者显式关闭、声明不受支持或必需输入损坏 | 保留该作者的旧材质路径，记录异常原因。缺失可选探针按字段约定单独处理 |
| 普通旧材质未声明 PBR | 在来源匹配且有效的候选中，先选用户本地增强，再选随包增强。都不匹配时使用当前旧材质 |
| 仅替换 VTF、换图或卸载 | 按更新后的有效依赖重新选择，保留当前换肤。过期的增强不得盖住新贴图 |

独立包按逻辑路径、来源和内容摘要核对有效 VMT、Patch 链及材质显式指定的 VTF，各项可以来自不同包。除首版五个字段外，依赖枚举（`../src/materialsystem/pbr_pack.h`）还按当前着色器的参数类型识别其他纹理，例如显式环境贴图、Phong 指数图和光照查找表。各纹理都进入材质的重载依赖列表。单独替换其中一张时，旧摘要失配，按顺序继续尝试后续候选。Workshop ID 可用于报告来源，不能单独证明内容匹配。

仅处理 LightmappedGeneric 和 VertexLitGeneric 的直接声明。着色器注入的默认值、未声明为纹理的任意字符串，以及代表场景探针的 `$envmap env_cubemap` 不作为源文件。遇到条件键、代理、显式回退材质、键名首尾空白、重复纹理键、非字符串纹理或无法读取的依赖时，跳过独立增强并保留当前资源。动态别名和代理生成的参数不在本次验证范围内。识别依赖不会让双层、伤口等特殊材质自动取得 PBR 资格。

2026-12-13 隔离 Release 的 PbrPack 用例（`../tests/render/pbr_pack_tests.cpp`）通过 6 项。扩展用例覆盖原五项排序、模拟着色器额外字段、占位探针、缺失和歧义输入。测试使用内存 KeyValues 和模拟读取回调，复杂 Patch 链、实际换肤及同一会话卸载恢复另做实机对照。

离线分析和运行时都须区分“未声明”和“显式填 0”。在 Shader 默认值生效前记录声明状态，不能仅凭初始化后的数值判定。详见[生产与优先级](visual-upgrade.md#资源生产与-mod-优先级)。

## 独立增强包格式

**3.1 首版。** 每个包有一份 KeyValues 文件 `materials.kv`，DDS 路径相对包根目录。清单只描述增强输入，不参与 GAME 覆盖。它与 ZIP 文件清单、插件列表和可重建索引[分别维护](runtime-paths.md#清单和缓存的边界)。下例仅说明结构，摘要为占位值。

~~~text
"Materials"
{
    "version" "1"
    "concrete/concrete_floor_02"
    {
        "source_digest" "<有效 VMT、Patch 和纹理依赖摘要>"
        "albedo"        "concrete/albedo.dds"
        "normal"        "concrete/normal.dds"
        "roughness"     "concrete/roughness.dds"
        "metallic"      "0"
    }
}
~~~

- **身份与选择。** 键为规范化的原材质逻辑路径。摘要按[选择与回退](#选择与回退)覆盖实际生效依赖，离线和引擎共用相同的路径、来源、顺序与摘要算法。只在候选条目命中时校验，挂载变化后使受影响的选择失效。清单版本独立于 VMT 的 `$pbrversion`。整条选择，不跨包借用通道。
- **纹理与通道。** 主色来源二选一。`albedo` 指向按 sRGB 采样的 BC7，或显式写 `"original_albedo" "1"` 复用本次原材质已经加载的单帧二维主色。后一种仍须匹配完整摘要，并提供法线、粗糙度、金属度、ORM 或 Detail 中至少一项。缺少或损坏的 DDS 不会触发复用。原生 VMT 不能通过内部变量启用此选项。可选 BC5 存切线法线 XY，按方向约定解码并重建正 Z 后归一化。粗糙度可来自单通道 BC4、ORM 的 G 或标量。独立粗糙度图和 ORM 不同时声明。缺省法线用几何法线，缺省遮蔽取 1，粗糙度和金属度沿用 v1 默认值。数据图按线性读取。Detail 与探针复用当前适用条件。
- **失败范围。** 路径越界、格式不支持、通道冲突或显式依赖损坏时拒绝该候选并记录原因，按优先级继续选择有效候选，最终保留当前材质。可选探针缺失沿用 v1 的局部处理。禁止静默转码或改动原材质。仅发现同名 DDS 不触发替换。

DDS 解析器（`../src/materialsystem/pbr_dds.h`）按用途检查格式、尺寸和每级压缩块范围，拒绝立方体、数组、体纹理和截断数据。TextureManager 按用途和文件内容复用 CTexture，保留压缩块用于设备恢复。独立主色不更改原 VMT 的映射尺寸。单层世界、刚体和普通蒙皮已有局部样例，不能外推到全部材质与重载路径。

### 受限 USDA 离线导入

导入器（`../scripts/import-pbr.cjs`）使用 Node.js 22，读取一份手工映射和可选的文本图层。运行 `node scripts/import-pbr.cjs mapping.json audit-v1`，在全新目录 `build/perf/import-pbr/audit-v1/` 输出 `materials.kv`、按 SHA-256 命名的原始 DDS 和 `report.json`。所有输入放在映射所在目录内，图层内的资源路径相对该图层。先用空的 `materials` 数组盘点，再逐项确认来源和对应关系。有指定项失败时命令返回非零，保留成功项及失败原因。运行 `node --test tests/runtime/import-pbr.test.cjs` 检查解析和失败路径。

以下为隔离原版实测的刷纹混凝土映射，其他版本须重新核对依赖。按引擎 `-tracevpk` 输出的 `PBR_SOURCE` 记录顺序填写 `dependencies`，保留原始大小写规范化结果、来源和八位十六进制 CRC。顺序为主 VMT、Patch 引用，再按 `$basetexture`、`$bumpmap`、`$detail`、`$envmapmask`、`$selfillummask` 记录贴图，最后按当前着色器参数声明顺序追加其余显式纹理。跳过未填写的可选项。沿用 TextureManager 的路径规范化，保留 `.hdr`，显式 `.vtf` 不重复追加。没有额外依赖的旧清单沿用原摘要，有额外依赖的旧清单须重新采集并打包。工具对每项的 `path\nsource\ncrc\n` 连续计算 CRC32，运行时重新核对。手工指定 DDS 时去掉 `layer` 和 `id`，在条目中加入 `"fields": {"albedo":"a.dds","normal":"n.dds","roughness":0.7,"metallic":0}`。

~~~json
{
    "revision": "723bfb0f129a76c2a916444cf6e56dc3e082d288",
    "layer": "hq_world.usda",
    "materials": [{
        "id": "mat_717B3F9174312EB4",
        "material": "concrete/concrete_floor_10",
        "dependencies": [
            {"path":"materials/concrete/concrete_floor_10.vmt","source":"left4dead2/pak01_dir.vpk","crc":"635dacd5"},
            {"path":"materials/concrete/concrete_floor_10.vtf","source":"left4dead2/pak01_dir.vpk","crc":"24206a42"}
        ]
    }]
}
~~~

仅解析 [723bfb0 的世界图层](https://github.com/xoxor4d/l4d2-rtx-base-mod/blob/723bfb0f129a76c2a916444cf6e56dc3e082d288/mods/l4d2rtx/hq_world.usda)所用的逐行 `RootNode/Looks/mat_*/Shader` 覆盖语法。读取 `diffuse_texture`、`normalmap_texture`、`reflectionroughness_texture`、`reflection_roughness_constant` 和 `metallic_constant`。有粗糙度图时保留常量记录，仅绑定贴图。高度、位移、贴图金属度、连接和未知语义会使对应候选跳过。图层组合、二进制 USD 和任意着色器图不在范围内。以上映射用来说明来源和字段。通用导入器拒绝直接发布 `.n.rtex.dds` 法线，刷纹混凝土成品请通过[专用批处理](remix-alignment.md#原生-dds-批量候选包)生成。原版哈希确认刷纹混凝土对应 concrete_floor_10，庭院目标为 concrete_floor_02。

使用 `"audit": true` 和 `"materials": []` 可逐张检查未映射条目的受支持 DDS，仅写清单和报告。对上述世界图层的 49 次受支持贴图引用逐级核验，按 SHA-256 去重有 35 张，18 个条目中 12 个具有主色且无本工具报告的语义或格式错误。仍须单独核对 Source 材质映射、方向和视觉效果。

庭院打包器（`../scripts/courtyard-pack.cjs`）复用手工入口。先由 DDS 编码脚本（`../scripts/courtyard-dds.py`）提供 `build/perf/courtyard-dds/sample-v1/`，再运行 `node scripts/courtyard-pack.cjs sample-v1 compare-v1`。校验五张成品摘要后生成 `build/perf/courtyard-packs/compare-v1/{orm,bc4,bc4-half}/local/`，分别将其上一级目录的绝对路径传给 `-pbrpackroot`。三包共用主色、法线、Detail 和探针。`bc4-half` 仅把 Detail 系数从 0.72 减到 0.36，供近景过锐复核。BC4 包沿用缺省遮蔽 1，ORM 包另有 R 通道遮蔽，不能将画面差异全部归因于粗糙度压缩。

### Remix 半球八面体法线

[刷纹混凝土的 USDA 声明](https://github.com/xoxor4d/l4d2-rtx-base-mod/blob/723bfb0f129a76c2a916444cf6e56dc3e082d288/mods/l4d2rtx/hq_world.usda#L269-L315)指向 `concrete_rough_brushed_normal_dx_OTH_Normal.n.rtex.dds`。BC5 只确定压缩方式。NVIDIA dxvk-remix 提交 `0a932598` 的[不透明材质采样](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/0a93259830fefeae3985f393ce10731fba05c0eb/src/dxvk/shaders/rtx/concept/surface_material/opaque_surface_material_interaction.slangh)调用[半球八面体解码](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/0a93259830fefeae3985f393ce10731fba05c0eb/src/dxvk/shaders/rtx/utility/packing.slangh)。仅对照数学约定，不引入其运行时、着色器或平台依赖。

离线转换（`../scripts/remix-normal.py`）只处理已审查批次中以 `_normal_dx_OTH_Normal.n.rtex.dds` 结尾的二维 BC5_UNORM。对每级 mip 的线性 R、G 取 `x = R + G − 1`、`y = R − G`、`z = max(0, 1 − |x| − |y|)`，单位强度归一化后把 XY 映射回 [0,1] 并编码成 BC5。不额外翻转 Y。半球格式不表示负 Z，普通 RGB 法线仍可表示负 Z。采样 XY 因量化超出单位圆时，着色器先将 Z 限到零，再归一化。原版 VTF、庭院自制 XY、未确认编码和其他着色器均不经过这条转换。

使用 Pillow、NumPy 和 ispc_texcomp 运行 `python tests/resources/test_remix_normal.py`。测试（`../tests/resources/test_remix_normal.py`）以整数公式独立核对 65,536 组 RG 字节、正负轴、掠射边界、非方形贴图和独立尾级。每级回读与解码后的方向比较，角度均方根超过 5° 即停止发布。对 `concrete_floor_10` 的 2048² 顶级，直接按 XY 解码的角度均方根为 12.91°，转换后为 0.87°，12 级最大 0.89108°。这些数据验证纹理方向的保存精度，仍须实机检验侧光、探针和跨面接缝。

## 2.6 最小验收

先关闭实时 GI，用金属和非金属道具分别验证 ORM 与常量路径。在相同镜头、光源和曝光条件下改变粗糙度，观察环境反射与高光变化，到阶段 5 再测相对旧材质的 GPU 耗时和显存增量。在 DX11 下分别关闭 PBR、移除一张显式引用的增强贴图，均应恢复原材质并保持 DX11。若提供 DX9 对照构建，另行验证其原材质路径。用未扩展的旧 Mod 确认没有额外的 PBR 贴图查找、转换任务或资源写入。复用现有渲染测试和场景，不新增测试框架。

独立切换 GI，核对材质选择与覆盖顺序不变。旧材质继续使用原有参数，场景间接光可能改变最终亮度。与 DX9 对照时关闭所有增强。[2.8 样例](dx11-acceptance.md)保留作回归。3.7 按[无包画面与全战役](visual-upgrade.md#交付与验收)验收，资源覆盖统计仅用于可选包诊断。5.8 分别复测无包与指定成品的[性能目标](performance.md#参考机与目标)。贴图尺寸不参与 PBR 优先级判断。

## 普通蒙皮样板

普通不透明 `VertexLitGeneric` 蒙皮复用原有骨骼调色板、顶点权重和切线变换。只有 v1 材质初始化通过的表面才使用增强像素着色。深度、发光轮廓、透明与裁剪、感染者、伤口数据或贴图、烧灼、血色、调色梯度及带自发光或 `$lightwarptexture` 的蒙皮保留原路径。伤口图缺失时仍按实例数据排除。蒙皮只接受当前实例的探针，手电叠加不重复采样环境光。

离线样板（`../scripts/survivor-pbr.cjs`）只选 Coach、Nick、Ellis 和 Rochelle 的四份身体材质。按挂载优先级核对 VMT、底色与原法线的来源和 CRC，其中 Nick 的底色来自 `update`。对照包复用原底色，粗糙度统一取 0.72，金属度 0，无 DDS。常量用于验证路径，不代表整张身体贴图各部位的实测参数。头部、眼睛、头发和附加状态材质均未进入清单。

```powershell
node --test tests/runtime/survivor-pbr.test.cjs
node scripts/survivor-pbr.cjs body-v1
pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 3
pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 3 -SurvivorPackRoot build/perf/survivor-pbr-body-v1
```

每次制作使用新批次名。街道样板 `660b4df9f1` 留下 5 张图，4 份清单均命中并绘制，普通光照和手电分别记录 `DX11_PBR skinned=`。两条记录均使用全局骨骼调色板，未命中 IBL。日志只证明整场绘制，不能证明每帧可见、批实例骨骼、探针反射或特殊材质的画面质量。

### 身体法线对照

离线制作脚本（`../scripts/survivor-normal.cjs`）只增加四张原版身体法线，复用上面的原色和常量。使用安装了 Pillow、NumPy、ispc_texcomp 和 xxhash 的 Python。每张原版 DXT5 VTF 有 12 级，最大 2048²。转换器（`../scripts/survivor-normal.py`）按原模型着色器读取 RG，逐级直接编码 BC5 XY，保留原有方向和独立尾级。蓝通道和原 Phong 的 Alpha 遮罩不参与转换。没有从遮罩推算粗糙度。

```powershell
node scripts/survivor-normal.cjs body-bc5-v1 python
node scripts/survivor-normal.cjs --verify build/perf/survivor-pbr-body-bc5-v1/local
python tests/resources/test_survivor_normal.py
node --test tests/runtime/survivor-pbr.test.cjs tests/runtime/survivor-normal.test.cjs
pwsh -File scripts/check-visual.ps1 -Scene street_lighting -Quality 3 -SurvivorPackRoot build/perf/survivor-pbr-body-bc5-v1
```

制作时每级解码回读，单位方向夹角的均方根超过 2° 即停止。两次制作的清单、DDS 与 `audit.json` 一致。48 级里最大误差为 1.100821°，来自 Ellis 的 128² 级。验收先核对清单和 DDS SHA-256，再按日志检查四张上传的实际路径、MD5、尺寸、级数、四份绑定、至少三种模型绘制及普通与手电两个蒙皮通道。无本地样板时，Node 会跳过依赖四张成品的回读测试。

同一组六模块摘要下，原版 `74df805af0`、常量包 `660b4df9f1` 和 BC5 包 `f67d33cc9f` 各保留 5 张图。BC5 组上传 4 张、命中并绘制 4 份身体材质，常规和手电均记录 `normal=1 instance_palette=0`（按字段取值），无 IBL。切线方向和高光仍需结合动作复核。单独使用 `survivor-pbr.cjs --check` 只校验原色常量包，BC5 复读另需传入已核对的 `local` 目录。

```powershell
node scripts/survivor-pbr.cjs --check build/perf/street_lighting-vis_660b4df9f1/console.log
node scripts/survivor-normal.cjs --check build/perf/survivor-pbr-body-bc5-v1/local build/perf/street_lighting-vis_f67d33cc9f/console.log
```

### 衣物姿势与投射灯

用街道隔离场景（`../tests/runtime/survivor_motion.txt`）让四个测试模型依次保持治疗动作的八个姿势。只对这些道具关闭客户端自行播放与插值，每次换姿势后等待一秒，依次拍环境光、开灯、撤灯。两组均使用原主色、粗糙度 0.72、固定曝光和 Ultra，唯一材质变量为 BC5 法线。

~~~powershell
./scripts/check-visual.ps1 -Scene survivor_motion -SurvivorPackRoot build/perf/survivor-pbr-body-bc5-v1
./scripts/check-visual.ps1 -Scene survivor_motion -SurvivorPackRoot build/perf/survivor-pbr-body-v1
python scripts/measure-survivor-motion.py <带法线的十位编号> <不带法线的十位编号>
python tests/runtime/survivor_motion_test.py
~~~

配对检查（`../scripts/measure-survivor-motion.py`）要求两轮脚本和六个模块相同，每轮有四件实绘、基础与投射两个通道、96 条动作记录和 24 个固定机位样本。按 Coach、Nick、Ellis、Rochelle 顺序，取 1280×720 图中以 x=250、505、750、1000 为中心，y 从 300 到 459 的 136×160 区域。每人的相邻环境光图平均绝对灰差及各姿势开灯平均增亮至少 0.5 级，撤灯后平均绝对灰差至多 1.5 级。区域包含手臂和背景，只用来排除静止、未受光、姿势错位与重复样本。两轮开灯差分不能单独证明法线方向正确。另看原图的衣褶和连续游玩中的高光。

## 第三阶段扩展约束

- 保留 v1 字段语义和 BSP 光照贴图 UV。禁止由分辨率、旧遮罩或 SSBump 推断 PBR 通道。双层、不支持的细节混合和特殊效果沿用原路径。3.3 扩展地形时分别定义两层输入与混合权重，出现不兼容语义再升级版本号。
- [SSBump 的受限例外](../src/materialsystem/stdshaders/lightmappedgeneric_dx9.cpp)仅对符合条件的单层独立包开放。显式复用原主色，另供 BC5 切线法线，保留原 SSBump 方向权重和 Alpha 反射遮罩，校验对应探针依赖。不得把 SSBump 本身当作切线法线。
- 蒙皮和感染者单独接入。保留原有调色、皮肤、伤口、烧灼、动画代理和透明裁剪。不得为了让着色器命中而直接取消现有特殊材质检查。
- 离线校正原图中烘焙的明暗与高光，允许人工标注和审核。生产清单要记录输入版本、各依赖的来源、成品参数、已知限制及变体。游戏可只读核对挂载和来源，禁止为材质转换扫描或改写原版与 Workshop 内容。
