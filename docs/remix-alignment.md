# RTX Base Mod 离线对齐

## 范围与结果

基准为 [Base Mod 723bfb0](https://github.com/xoxor4d/l4d2-rtx-base-mod/tree/723bfb0f129a76c2a916444cf6e56dc3e082d288/mods/l4d2rtx) 的完整 Git 树和隔离游戏的五个原版 VPK。这里只确认数据身份、直接引用和文件结构。原生 DX11 的 KeyValues 转换、材质覆盖与实机画质需分别验收。未据此改写任何原版或旧 Mod。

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
python scripts/remix-hashes.py --all
python tests/resources/test_remix_hashes.py
~~~

全量模式重建四张完整 CSV 和 build/perf/remix-all-audit.json。缺失或孤立 DDS、哈希歧义、未解 ID 会导致非零退出。五项测试包括固定版本的交叉核验，升级上游时须一起审查差异。省略 --all 仅重建原有高质量层报告 build/perf/remix-hashes.json。上述命令只供离线开发使用。

## 刷纹混凝土实机对照

[离线样板脚本](../scripts/remix-floor.cjs)只处理已审查的 717B3F9174312EB4。先用上面的 --all 生成审计结果，再运行以下命令。重试时更换 sample-v1 及下方目录名。脚本核对固定提交、单层唯一命中、原版 VMT、主色 CRC、地图直接引用和 BSP 内嵌覆盖，再从本地 Git 对象提取 hq_world 和三张原始 DDS。输出只在 build/perf，不进入安装包。

~~~powershell
node scripts/remix-floor.cjs sample-v1
$base='build/perf/remix-floor-sample-v1'
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3 -PbrPackRoot "$base/valid" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3
./scripts/check-visual.ps1 -Scene remix_floor -Quality 3 -PbrPackRoot "$base/retry" -DdsExpected roughness -ExpectPackRetry
~~~

隔离 Release，证据目录为 build/perf/remix_floor-vis_ 加下表后缀。场景使用 c1m2_streets 内高程 384 的地面，在相同曝光下检查普通视角、手电切换、材质重载和近景。最后一张 walk 的可见表面为带标线的路面，不能仅凭 BSP 同名面就把它当作该材质的画质证据。

| 后缀 | 实际结果 |
| --- | --- |
| a5d7154051 | local 命中 crc32:27e2df72。主色 BC7、法线 BC5 和粗糙度 BC4 均为 2048²、12 级。普通视角刷纹较细，近景恢复颗粒与划痕。切换手电有响应，重载后仍命中 |
| 6730837b8b | 同构建无包启动，无该材质独立绑定和 PBR 绘制，原版近景较模糊 |
| 5db74ff7e1 | local 粗糙度文件仅保留 148 字节头，初次与重载均报 unavailable_channel，随后 base 完整命中。相同通道和字节沿用纹理缓存，三张图只上传一次 |

校验按最终清单文件的 SHA-256、运行时通道编号和内容 MD5、尺寸、级数和绘制标志核对。首次故障组 ab5bd9c2a0 的检查误要求 base 再上传相同贴图，修正检查后重跑。此处绘制记录为 ibl=0，未给原版无指定探针的材质强加庭院探针。仍需验证法线方向、独立粗糙度的贡献和合适的反射来源。未据此批量推广其余材质。
