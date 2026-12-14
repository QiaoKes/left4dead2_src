# 庭院完整材质样板

> 增强版历史资料。以下内容对应冻结前的实现，源码与命令请在 `dd02170` 或所述提交查阅。当前入口见[基础版索引](README.md)。

本页保留 C1 庭院的离线制作、画面诊断和历史结果，供定位同类回归。机位、参数和阈值只适用于这份夹具。C1 已冻结资产范围，不再逐件套用此流程。通用渲染按[无包画质对照](visual-upgrade.md#无包画质对照)验收。

## 从原版到完整表面

1. **确定原版下限。** 固定地图、表面、世界尺度、贴花和受光条件，取无遮挡的普通、近景、斜视和手电切换画面。记录原始 VMT、VTF、Patch、压缩和 mip 的来源及摘要。来源已被换肤覆盖时保留玩家选择，显式试包不承担通用匹配。
2. **单独试主色。** 按[分档](visual-upgrade.md#高清资源选材)选尺寸，检查板缝、裂纹、色调和重复周期。庭院同名 VTF 从 512² 变 2048² 时，用 UV 缩放 4 恢复原尺度。独立 DDS 保留原版 VTF 映射尺寸，沿用原 UV，不能再乘 4。保留原版 512 及以下 mip 的版本与全链重算分开检验。必须记录引擎实际驻留的顶级尺寸。
3. **只增加 Detail。** 在相同主色上叠加围绕 0.5 的线性细节数据。庭院用 1K、mode 0、scale 1、factor 0.72。高频来自同一贴图与邻域均值的差，在 512 级改用对应原版纹理。检查中距离颗粒是否自然，单独排查过锐、摩尔纹和跨级突变。木纹和砖缝需要重新确定尺度与方向。
4. **再加材质响应。** 离线脚本（`../scripts/ai-floor-surface.cjs`）从局部明暗估计相对高度并计算切线法线，另写线性 ORM，R 为遮蔽、G 为粗糙度、B 为金属度。混凝土金属度为零，粗糙度限制在 0.56～0.88。颜色无法唯一确定高度或粗糙度，需用侧光检查污迹是否被错误凸起，必要时手工遮罩。局部探针只适用于当前场景。无高度位移。切换手电检查光斑、接缝和反射，缺少变化时可用常量。
5. **判断候选。** [庭院基线](visual-upgrade.md#庭院画质基线)用于筛查该候选的普通距离细节、近景过锐和运动闪烁。需要归因时分别关闭法线或 ORM。保留未通过项及其重载、换图和撤包证据，不将单一候选的参数推广到其他材质。

## 隔离复现

本节复现现有 VMT/VTF 试包。独立包按[相同镜头](visual-upgrade.md#同镜头对照)检查独立 DDS 包，复用本页的验收条件。两种输入分组挂载，避免同名覆盖干扰。

先按[AI 制作流程](visual-upgrade.md#原版贴图的离线-ai-增强)准备 slabs-2k。以下以首次导出为例，重试换新名称。所有组使用同一构建与 3 档，未改默认配置。

~~~powershell
node scripts/ai-floor-surface.cjs slabs-2k pilot-v1
$run='build/perf/ai-floor-surface/pilot-v1'
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -ReferenceRoot build/perf/ai-floor-export/slabs-2k/mount -Surface base
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -ReferenceRoot "$run/detail/mount" -Surface detail
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -ReferenceRoot "$run/full/mount" -Surface full
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardMotion
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardMotion -ReferenceRoot "$run/full/mount" -Surface full
./scripts/measure-courtyard.ps1 0553645e83 de305e6a1c
node scripts/compare-surface.cjs 0553645e83 329b842c58 ac679e431d de305e6a1c 869fb9dff2 60c8b3af76
~~~

最后两行替换为本机证据 ID。对照页生成器（`../scripts/compare-surface.cjs`）按上面六组顺序接收 ID，写入 build/perf/courtyard-surface.html。固定曝光四组强制主色顶级，普通与切换后的手电初始状态需看图确认。移动两组取消强制顶级和固定曝光，沿 32 个位置逐步接近，保留实测位姿。插值有差异，只看变化趋势，不能当作同帧像素差或真实帧率录像。

## 独立 DDS 对照

先确认隔离目录的原版依赖与 pilot-v1 一致。制作端 Python 需 Pillow 和 ispc_texcomp 1.0.1。已有 sample-v1 可直接核验 encode.json 和五个文件，再从打包开始。每次新建输出换一个名称。所有命令在仓库根运行，先结束构建，再逐次运行游戏。

~~~powershell
python scripts/courtyard-dds.py pilot-v1 sample-v1
node scripts/courtyard-pack.cjs sample-v1 compare-v1
$packs='build/perf/courtyard-packs/compare-v1'
$vtf='build/perf/ai-floor-surface/pilot-v1/full/mount'
./scripts/check-visual.ps1 -Scene pbr_world
./scripts/check-visual.ps1 -Scene pbr_world -ReferenceRoot $vtf -Surface full
./scripts/check-visual.ps1 -Scene pbr_world -PbrPackRoot "$packs/orm" -DdsExpected orm
./scripts/check-visual.ps1 -Scene pbr_world -PbrPackRoot "$packs/bc4" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene pbr_world -CourtyardMotion
./scripts/check-visual.ps1 -Scene pbr_world -CourtyardMotion -PbrPackRoot "$packs/bc4" -DdsExpected roughness
node scripts/compare-surface.cjs --dds 9d0ff7a014 6c3724323f 0c8ae4d2ec 7f3c9bf613 e271163b4b 0fc0f10ce0
./scripts/measure-courtyard.ps1 9d0ff7a014 7f3c9bf613
./scripts/measure-courtyard.ps1 e271163b4b 0fc0f10ce0 -Motion
~~~

六组 ID 按上面命令的顺序替换。可再用 bc4-half 目录代替 bc4 拍一组固定对照，作为第七个 ID 传给对照页生成器。对照页为 build/perf/courtyard-dds.html，支持分屏和逐帧查看。固定镜头要求普通与近景位置和角度误差各不超过 0.01，建议同时检查重载、手电切换和室内镜头。移动报告保留每帧位姿、固定屏幕区域的均值和邻差。移动时地面采样点、曝光与插值均会变化，不能把单帧邻差或两帧之差直接当作闪烁量。只对比无遮挡的区域。

### 分开检查主色最高级与 Detail

在 2K 主色上只移除最高一级 BC7 数据块，更新 DDS 的宽高、线性大小和级数，得到 1K 对照。保留 1K 到 1×1 的每个压缩块，法线、粗糙度和探针不变。两个尺寸各测无 Detail 和 0.36，前者省略 Detail 贴图与参数。原版单独运行。以下命令使用 PowerShell 7，重试时给打包和盲评输出换新名称。

~~~powershell
node --test tests/runtime/courtyard-pack.test.cjs tests/runtime/import-pbr.test.cjs
node scripts/courtyard-pack.cjs sample-v1 isolate-v1
$packs='build/perf/courtyard-packs/isolate-v1'
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3
foreach ($v in '2k-plain','1k-plain','bc4-half','1k-half') {
    ./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -PbrPackRoot "$packs/$v" -DdsExpected roughness
}
./scripts/blind-courtyard.ps1 -Run detail01 -Stock 03859e5b52 -Candidate a038b3d2e5,2d357b355b,d7fee6adce,6038049150
./scripts/blind-courtyard.ps1 -Run motion01 -Stock e271163b4b -Candidate 0fc0f10ce0 -Motion
~~~

匿名对照脚本（`../scripts/blind-courtyard.ps1`）接收本机同构建截图编号。最后一行示范较早的一对运动证据，两项需一起替换。脚本复用 measure-courtyard.ps1（`../scripts/measure-courtyard.ps1`） 核对模块、机位、曝光模式和启动参数，在 build/perf/blind-运行名/ 下按随机顺序写出原尺寸局部图。各图从上到下为 A、B、C 等，行顺序在同一次运行中不变。floor 左右为手电切换前后，close 和 reload 另图。运动每页从左到右四帧，取 (600,390) 284×180。先记录观察和排序，再查看 key.json 与数值。检查完整原图、遮挡及日志中的命中情况，不能只看裁切区域。

2026-12-13 的固定曝光对照采用同一隔离 Release 构建，shaderapidx11.dll 的 SHA-256 前缀为 0F7028B3。原版 03859e5b52 作分母。表中每格依次为 [delta1 和 delta4 的比值](visual-upgrade.md#庭院画质基线)。

| 主色与 Detail | 实机编号 | 普通 | 近景 | 切换手电后 |
| --- | --- | --- | --- | --- |
| 1K，无 | 2d357b355b | 0.952 / 0.951 | 1.358 / 1.096 | 0.956 / 0.954 |
| 2K，无 | a038b3d2e5 | 0.952 / 0.951 | 2.601 / 1.564 | 0.955 / 0.953 |
| 1K，0.36 | 6038049150 | 1.155 / 1.116 | 1.544 / 1.254 | 1.158 / 1.119 |
| 2K，0.36 | d7fee6adce | 1.155 / 1.116 | 2.723 / 1.708 | 1.158 / 1.119 |

五组随机排序后，普通、近景、手电和重载综合首选 D，揭盲为 **2K、Detail 0.36**。普通视角两档的主要差别来自 Detail。近景去掉 Detail 后 2K 的两项邻差仍触发复核。观察到 2K 保留了小骨料轮廓，1K 边缘偏软，原版近景有明显方块。较早同构建的 9d0ff7a014、7f3c9bf613、4b39e2188f 单独隐藏标签复评，0.72 的细颗粒比 0.36 密，普通视角略有砂噪感。只据此选下一轮候选，保留近景预警。

另查 5efbee6d86 的 2K、0.36 自然曝光移动序列，32 个采样位置的裂纹、板缝和骨料随接近逐渐放大，未看到明显跳变。该次没有同构建原版运动组，实测俯角有六对相邻帧重复。运动报告的 PitchStep 为相邻采样的实测俯角差，PitchError 为相对脚本目标（37 度加帧号）的偏差。遇到停顿、跨步时先核对机位，再判断纹理变化。旧组 e271163b4b 与 0fc0f10ce0 只比较原版和 0.72，不能替代 0.36 的对照。逐帧截图无法排除实时闪烁，仍需检查斜视运动、侧光、贴花、换图及卸包恢复。

### 法线与粗糙度单通道对照

固定同一 2K 主色、Detail 0.36、探针和曝光。flat-half 仅撤下法线，constant-half 仅将 BC4 换为最高级逐像素解码均值 0.719755，绘制日志显示 0.720。离线打包器按 BC4 两种端点顺序计算调色板，读出 3 位索引，不重新编码贴图。

~~~powershell
node scripts/courtyard-pack.cjs sample-v1 channels-v1
$dir='build/perf/courtyard-packs/channels-v1'
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -PbrPackRoot "$dir/bc4-half" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -PbrPackRoot "$dir/flat-half" -DdsExpected flat
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -PbrPackRoot "$dir/constant-half" -DdsExpected constant
./scripts/blind-courtyard.ps1 -Run channels01 -Stock 34e6bcb4c9 -Candidate 2c647bec24,16d44606c5,7f09053ca0
~~~

| 组别 | 证据后缀 | 普通 delta1 | 近景 delta1 | 手电切换后 delta1 |
| --- | --- | --- | --- | --- |
| 原版 | 34e6bcb4c9 | 4.68 | 1.23 | 4.41 |
| 完整通道 | 2c647bec24 | 5.40 | 3.35 | 5.11 |
| 不绑定法线 | 16d44606c5 | 5.41 | 3.35 | 5.11 |
| 常量粗糙度 | 7f09053ca0 | 5.41 | 3.34 | 5.11 |

盲评第二行的原版近景最模糊，其余三行在当前光线下难以可靠排序。日志核实法线及粗糙度各自开关生效。上述空间差值无法判断法线方向和镜面分布，保留完整通道，下一轮用低角度侧光和不同观察方向复查。

### 运动与同会话重载

集成构建以 2K、Detail 0.36 为候选。以下后缀对应 build/perf/pbr_world-vis_，换图场景使用 dds_lifecycle-vis_。所有对照在隔离 Release、DX11 档 3 运行。以下命令用 PowerShell 7，盲评编号需替换成本次输出。

~~~powershell
$dds='build/perf/courtyard-packs/isolate-v1/bc4-half'
$pack=@{PbrPackRoot=$dds; DdsExpected='roughness'}
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardMotion
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardMotion @pack
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardOblique
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -CourtyardOblique @pack
./scripts/blind-courtyard.ps1 -Run oblique01 -Stock b1b93aebcc -Candidate ca31ec7393 -Motion
./scripts/check-visual.ps1 -Scene dds_lifecycle -Quality 3 @pack
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3
./scripts/check-visual.ps1 -Scene pbr_world -Quality 3 -PackReload @pack
./scripts/measure-courtyard.ps1 34e6bcb4c9 9177cd26e7 -Reload
~~~

- **接近**　原版 fd182e8c67 与增强 e6096b5a82 各 32 帧。匿名对照的第二行在接近时仍有骨料边缘，揭盲为增强。实测俯角分别有 6 和 5 对相邻帧重复，只作趋势参考。
- **斜视横移**　原版 b1b93aebcc 与增强 ca31ec7393 各 32 点。俯角 19°，每点等待 0.25 秒，实测位置和角度与目标各分量误差均小于 0.01。匿名逐帧看板缝随镜头连续移动，增强颗粒更清晰。区域平均 delta1 从 6.46 到 9.51，最大相邻帧平均亮度变化分别为 0.437、0.423。该组检查稳定机位间的变化，仍需实时连续运动、侧光及贴花验证。
- **换图**　e01ddb42d5 先把 1280×720 切到 1024×768 再恢复，街道到酒店后返回街道，再手动重载。三次选择均命中 crc32:ba497290，BC5、BC4、Detail 和五级探针均有记录。初次 f6ab6bfc60 缺 Detail 跟踪参数，已补参数重跑。分辨率切换不能证明设备丢失后的完整恢复。
- **同局撤包**　9177cd26e7 只对证据目录里的副本移走和还原清单，并分别重载 _02。固定地面区域 delta1 依次 5.40、4.68、5.40，另启原版 34e6bcb4c9 为 4.68。撤包时未出现增强绑定，恢复后再次命中。此项没有改动真实订阅或玩家目录。


### 庭院投射侧光和贴花

场景（`../tests/runtime/courtyard_light.txt`）在街道庭院固定眼位 (2300, 4760, 526)、俯角 37°、朝向 115° 和曝光 1。每组取 8 张固定图，随后恢复自动曝光，用 `+moveright` 连续横移，并在 32 次取样后释放按键。使用隔离 Release 和 PowerShell 7，统计脚本需要 Pillow 与 NumPy。命令末行的编号替换为本轮输出。

~~~powershell
./scripts/check-visual.ps1 -Scene courtyard_light -Quality 3
$dir='build/perf/courtyard-packs/channels-v1'
./scripts/check-visual.ps1 -Scene courtyard_light -Quality 3 -PbrPackRoot "$dir/bc4-half" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene courtyard_light -Quality 3 -PbrPackRoot "$dir/flat-half" -DdsExpected flat
./scripts/check-visual.ps1 -Scene courtyard_light -Quality 3 -PbrPackRoot "$dir/constant-half" -DdsExpected constant
python scripts/measure-courtyard-light.py --require-effects 9e8e21a56d d04171ff43 ed969362a8 92a20de77b
~~~

- **贴花**　从 (2256, 4852, 464) 向下发出 `info_projecteddecal`，距离 17。客户端取射线末端作为贴花中心，必须落在地面 Z=448 的 4 单位容差内。用 `r_printdecalinfo detail` 核对材质、面、裁剪顶点和批处理，再用 `r_cleardecals` 清除临时贴花。比较 `surface_before`、`surface_decal`、`surface_clear`。
- **动态光和投射光**　先比较 `surface_side`、`surface_reload` 和 `surface_side_off`，单独检查动态光照页及重载。随后从西侧 (2190, 4852, 471) 俯角 19° 投射 `env_projectedtexture`，比较 `surface_project` 和 `surface_project_off`。这种投射光走直接光照着色，客户端显式初始化远端衰减距离，避免读取未初始化值。
- **判读**　量化脚本（`../scripts/measure-courtyard-light.py`）用 1280×720 画面中心 [480,800) × [240,480) 区域，共 76,800 像素。相对各自基线，RGB 最大通道差达到 12 且撤去后降到 4 以内记为可逆变化。连续运动另取 [480,800) × [440,600) 统计相邻帧平均亮度变化，记录实际位移。不同运行间的运动速度和位置可能不同，统计不能替代局部闪烁、贴花边缘和高光方向目检。

修复前原版 `0fa0189876` 和增强 `42af8068e2` 均有临时贴花计数 0→1→0，中心变化均为 0 像素。增强 `612c5c05eb` 进一步确认贴花落在 `concrete/concrete_floor_02` 的 2821 号面，已裁剪为四顶点，Alpha 255，但快照顶点格式为 0，BSP 批处理直接跳过。`e44bcabb69` 尝试在 Release 使用开发变量 `r_drawbatchdecals`，命令未生效，不能作为即时模式对照。

修复后保留原有批处理，只在 DX11 的 DecalModulate 快照缺少声明时采用即时网格布局（历史文件 `dd02170:src/materialsystem/dx11_decal.h`）。同一面显示 `format=524293 cached=1`。增强组可见暗红贴花跨过板缝，撤去后地面恢复。脚本加 `--require-effects` 会要求动态计数 0→1→0、各项可逆像素至少占区域 0.1% 且多于撤去后的残留，旧组 `612c5c05eb` 会因贴花无变化被拒绝。原版 `685fbd03cb` 在撤去投射光时偏航约 0.66°，不参与比较。

| 组别 | 运行编号 | 贴花可逆像素 | 动态光可逆像素 | 重载后可逆像素 | 投射光可逆像素 | 横移 X 距离 | 最大相邻帧亮度变化 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 原版 | 9e8e21a56d | 18,912 | 72,732 | 72,735 | 625 | 56.75 | 1.425 |
| 完整通道 | d04171ff43 | 18,873 | 72,079 | 71,926 | 979 | 54.06 | 1.068 |
| 去法线 | ed969362a8 | 18,892 | 72,018 | 72,060 | 976 | 62.54 | 1.381 |
| 常量粗糙度 | 92a20de77b | 18,871 | 72,026 | 71,953 | 950 | 52.38 | 0.737 |

四组的六个模块摘要相同，均有 32 个不同横移位置。清除贴花或关灯后，区域内均无最大通道差仍达 12 的像素。完整通道、去法线和常量粗糙度的投射光平均最大通道差分别为 2.648、2.662、2.652。已验证贴花可见、投射光可逆及运行时切换通道，三者的统计差异仍不足以判定高光形状和法线起伏优劣。需要从另一侧掠射并核对局部纹理的亮暗反转，暂不冻结。

### 庭院反向掠射和手电

反向场景（`../tests/runtime/courtyard_reverse.txt`）沿用上述眼位，取地面中心 (2256, 4852, 448)，分别从东西两边水平相距 66、高 12 的位置以 10° 俯角投射。每次只开一盏，撤走后取基线。合作开局手电已亮，第一次切换变暗，第二次恢复。保持默认 mip，前七张固定曝光，随后恢复自动曝光横移。以下命令使用 PowerShell 7，需准备前述 channels-v1 三组本地资源。

~~~powershell
foreach ($v in 'full','stock','flat','constant') { ./scripts/check-courtyard-reverse.ps1 -Variant $v }
python scripts/measure-courtyard-reverse.py --matrix 0160b52db4 173297ee32 8046f24433 500fbf88d1
~~~

量化脚本（`../scripts/measure-courtyard-reverse.py`）核对六个模块摘要、场景脚本、通道日志和 DDS 文件摘要。下面四组在雾修复前同一构建采集，shaderapidx11.dll 摘要前缀为 6B03B3EB。固定区域沿用 [480, 800) × [240, 480)。每次切换后最大通道差至少 12、恢复后至多 4 才计入可逆像素。四组恢复后均无最大通道差仍达 12 的像素。

| 对照 | 编号 | 西侧可逆像素 | 东侧可逆像素 | 手电可逆像素 | 横移 X 距离 | 共同路段最大亮度步差 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 原版 | 173297ee32 | 4,089 | 5,971 | 23,188 | 50.40 | 1.956 |
| 完整 | 0160b52db4 | 5,159 | 6,397 | 23,209 | 131.26 | 1.946 |
| 去法线 | 8046f24433 | 4,855 | 6,302 | 23,294 | 60.84 | 1.898 |
| 常量粗糙度 | 500fbf88d1 | 5,219 | 6,369 | 23,246 | 54.84 | 1.885 |

比较每个像素的开灯亮度与前后基线均值之差，再用完整组减去对应对照组。西、东两向相对去法线组的亮度差 RMS 分别为 0.939、0.862，相对常量粗糙度组为 0.544、0.560。将区域分成 4×4 小块，要求两侧亮度差均值的绝对值都至少为 0.5。去法线对照有 60 块达标，其中 54 块随照射方向反转。常量粗糙度对照只有 1 块达标，没有反转。这个统计支持局部法线起伏能改变受光，不能判定粗糙度贴图一定优于常量。

四组均有 32 个不同的横移位置。完整组后段有倒地角色进入取样区。只在共同路段 X=2264～2308 内按 4 单位间隔线性插值地面区域平均亮度，不插值图像。完整组该路段相邻截图最大间隔为 10.88 单位，其余组至多 2.891。数据只用于比较亮度趋势，无法排除帧间闪烁。

庭院预览沿用独立 DDS 的原 UV、线性细节强度 0.36、BC5 法线、BC4 粗糙度和零金属度。其他单层不透明表面可复用分通道对照方法。混凝土数值、人工估计的起伏和庭院探针不移植到其他材质。普通距离盲评与完整路线复查仍待完成。

### DX11 投射光与雾

检查 C1 开局角色、商场道具和酒店门面后，核对着色器发现旧材质的 BSP 与模型分支将投射光直接叠加到已混雾的画面，远处可能过亮。PBR 分支此前已经衰减。现在两种路径都用相同的透射率（历史文件 `dd02170:src/materialsystem/shaderapidx11/fog.hlsli`），在投射光输出（`../src/materialsystem/shaderapidx11/lighting_split.hlsli`）处仅衰减可见的追加光，避免重复加雾色。用于其他接收面的动态漫反射保留原值。已补 WARP 对照（`../tests/render/pbr_channels_test.hlsl`），覆盖水平距离、最大浓度、水下深度、完全遮蔽、Alpha 和动态漫反射分离。四组反向场景不能替代新构建远雾实机复查。

### 转身回看、贴花与浓雾

转身场景（`../tests/runtime/courtyard_turn.txt`）沿用反向采集器，普通距离与近景恢复自动曝光和默认 mip。先看地面，再创建贴花。从朝向 115° 开始，每次转 5°，依次经过 155°、75° 并回到 115°。每步等待 0.12 秒并保留实际位姿。32 张转向图内有 15 组重复角度，静止后再拍一次，清除贴花，随后移至眼高 464、俯角 78° 的近景。最后恢复普通眼位和固定曝光，分别在地图原雾和强制浓雾（0～32 单位，最大浓度 1）下切换手电，并撤销覆盖。每组共 42 张，不能当作连续逐帧录像。

~~~powershell
./scripts/check-courtyard-reverse.ps1 -Turn -Variant stock
./scripts/check-courtyard-reverse.ps1 -Turn -Variant full
python scripts/measure-courtyard-turn.py 2ae53e6396 f28781d412
~~~

检查器（`../scripts/measure-courtyard-turn.py`）核对六个模块、两套场景脚本、所有机位与截图顺序。贴花必须落在 BSP 2821，动态数量依次为 0、1、1、0。回正后贴花需要保留，清除后需恢复。浓雾区域内手电开关的平均绝对亮度差和撤雾残差均不得超过原雾开关差的四分之一。额外检查左侧警戒栏下 [0, 176) × [208, 304) 的地图血迹，若偏离中央雾色亮度中位数超过 8 的像素多于 16 个则拒绝。

投射光雾修复后首次采集原版 `2c13935bdb` 与完整组 `ee606f064d`，中央手电亮度差从 6.016 和 6.060 降到 0，但左侧仍有 3,261 和 3,262 个血迹像素穿雾，两组均被新增条件拒绝。原因是 DecalModulate 与 Spritecard 的 MOD2X 共用路径，未应用[原版贴花渐隐曲线](../src/materialsystem/stdshaders/decalmodulate_ps2x.fxc)。现在贴花独立绑定模型矩阵和场景雾，未平方的雾系数从 0.1 增至 0.8 时，贴花按四次曲线渐隐至 MOD2X 中性灰，保留粒子原有混合行为。

贴花雾修复后，shaderapidx11.dll 摘要前缀为 5B9D2BF4。完整组 `f28781d412` 通过全部 42 张检查，雾内两种手电状态均为 0 个异常像素。普通光照下手电开关平均绝对亮度差为 6.059，浓雾下为 0，撤雾恢复差为 0.180。转身前后贴花可逆像素为 20,873 和 20,852，15 组同角度回看最大平均绝对亮度差为 0.329。

原版 `bb7ae8005d` 的转身和近景机位合格，最后五张实际俯角 35.478°、朝向 116.451°，偏离目标，整组拒绝。后续转身采集增加 `-nomouse`，隔离外部鼠标输入，不放宽 ±0.01° 容差。此开关只影响测试进程。

启用 `-nomouse` 重拍的原版 `2ae53e6396` 与完整组 `f28781d412` 通过同构建全量对照。原版雾内两种手电状态均为 0 个异常像素，手电亮度差从 6.011 降至 0，撤雾恢复差为 0.214，转身前后贴花可逆像素为 20,877 和 20,868。15 组回看的最大平均绝对亮度差分别为 0.318 和 0.329。沿用普通与近景区域（`../scripts/measure-courtyard.ps1`），完整组相对原版的平均亮度比为 0.987 和 0.994，delta1 比为 1.821 和 5.447，delta4 比为 1.088 和 3.066。两者的平均亮度接近，近景高频增加超过复核线，需检查颗粒是否过锐。重复角度亮度接近也无法排除转向途中短暂残影。

若仅诊断最后五张之前的静止与转身阶段，可运行 `python scripts/measure-courtyard-turn.py --surface-only bb7ae8005d f28781d412`。输出 `fogChecked=false`，不得用于签收雾和手电。

### 分离近景高频与普通距离细节

保持 5B9D2BF4 同构建、原始 UV、自动曝光、默认 mip、BC4 粗糙度与探针。原版不挂包。用完整组分别对照去法线和去 Detail，在无 Detail 的两组间再比较 2K 与移除顶级的 1K。1K 来自直接截取 2K DDS 的尾部，不重编码。对照日志必须命中正确的 BC5 与 Detail 状态。转身检查器增加 `--bands`，校验不同组中按内容摘要命名的 DDS 所共有和替换的通道，拒绝混入别的法线或粗糙度。各组只相减指定两次测量，不能把差值相加当成独立贡献率。

离线滤波脚本（`../scripts/courtyard-soft.py`）读取 sample-v1 清单，核对试制 VTF 与已编码 BC7 的 SHA-256。先将 sRGB 主色还原到线性空间，按纹素中心和周期边界双线性放大相邻低一级。以放大值为基准，仅保留一部分高频差，再回写 sRGB。仅重新压缩声明的级别。打包器（`../scripts/courtyard-pack.cjs`）校验文件头、修改范围和原封不动的低级字节，沿用原包的 BC5 法线、Detail 0.36、BC4 粗糙度与探针。该流程只在 build/perf 写新包，不改变运行时。

- soft-v1 只处理 2K，保留相对 1K 的 20% 差值。解码后顶级 delta1 从 15.846 降至 6.582，平均亮度从 134.084 变为 135.582。原 1K 及以下 11 级字节不变。
- soft-v2 在 1K 上先对同一张图做 2×2 线性均值作为低频参照，保留 25% 差值，再对 2K 保留相对新 1K 的 6% 差值。避免直接混合细节位置不同的原版 512。顶级 delta1 降至 2.768，平均亮度为 136.213。原 512 及以下 10 级字节不变。

需先准备 sample-v1 和 channels-v1，安装上文的 Python 编码依赖及 NumPy。试包名必须未使用，复测更换输出名和 `-SoftRun`，量化命令替换成当次编号。

~~~powershell
python scripts/courtyard-soft.py sample-v1 soft-v1
python scripts/courtyard-soft.py sample-v1 soft-v2 --two-levels
node --test tests/runtime/courtyard-pack.test.cjs
python tests/runtime/courtyard_soft_test.py
foreach ($v in 'stock','full','plain','flat','tail') { ./scripts/check-courtyard-reverse.ps1 -Turn -Variant $v }
foreach ($r in 'soft-v1','soft-v2') { ./scripts/check-courtyard-reverse.ps1 -Turn -Variant soft -SoftRun $r }
python scripts/measure-courtyard-turn.py --bands 2ae53e6396 f28781d412 a38f65ccb5 fd0550c8d8 27dee6b57e 2df1557037
python scripts/measure-courtyard-turn.py --bands 2ae53e6396 f28781d412 a38f65ccb5 fd0550c8d8 27dee6b57e 95b75093b6
~~~

下表为实机区域的绝对亮度邻差，各列按 delta1 / delta4 记。表中与离线顶级统计的取样范围、光照和过滤不同。

| 组别 | 编号 | 普通距离 | 近景 |
| --- | --- | ---: | ---: |
| 原版 | 2ae53e6396 | 6.554 / 7.869 | 1.249 / 4.304 |
| 2K 完整 | f28781d412 | 11.937 / 8.561 | 6.806 / 13.199 |
| 2K 去 Detail | a38f65ccb5 | 9.856 / 7.320 | 6.529 / 12.147 |
| 2K 去 BC5 | fd0550c8d8 | 11.819 / 8.470 | 6.806 / 13.195 |
| 1K 去 Detail | 27dee6b57e | 9.856 / 7.320 | 3.344 / 8.507 |
| soft-v1 | 2df1557037 | 11.938 / 8.562 | 3.562 / 9.478 |
| soft-v2 | 95b75093b6 | 11.806 / 8.537 | 1.920 / 5.746 |

普通距离加 Detail 后两项邻差增加 2.081 和 1.240，增加 2K 主色顶级只改变 0.000 和 0.001。近景则由主色顶级贡献明显差异，两项增加 3.185 和 3.640，BC5 变化仅 0.001 和 0.004。BC5 在侧光下可见方向响应，不能根据邻差小决定移除。soft-v1 保留普通距离的纹理层次，近景细颗粒邻差下降约 48%，均值为原版的 1.001 倍。看图可见板缝仍在，小骨料边缘变软。近景两项仍超过原版的 1.5 倍，需复核，不能仅凭降幅认定交付。

开发树改版后，第二组用 `./scripts/check-courtyard-reverse.ps1 -Run c1persist06 -Turn -Variant soft -SoftRun soft-v2` 从原隔离 ZIP 复测。采集器校验 ZIP 摘要和解包文件，退出后复查安装清单与哨兵。六个模块 SHA-256 与之前的开发构建逐项相等，场景脚本与机位亦相同。两版均通过各 42 张对照，15 组回看最大平均绝对亮度差分别为 0.327、0.323，浓雾内手电差和血迹残留均为零。Node 和 Python 离线测试各 4 项通过。

soft-v2 近景两项邻差为原版的 1.537 和 1.335 倍，普通距离为 1.801 和 1.085 倍。实看近景中小骨料轮廓偏软，保留为滤波较强的对照。C1 四图组合优先采用 soft-v1，移除仅供庭院对照的固定探针，按现场 BSP 取样。此选择仍需普通距离与近景盲评，也不代表其他材质应使用相同增益。

### 自动曝光横移

在同一份隔离样板内，原版使用空包，soft 只加载 soft-v1。保持 Ultra、自动曝光和默认 mip。取景脚本（`../tests/runtime/courtyard_motion.txt`）依次拍普通距离、俯视近景、横移起点和连续移动的 32 张样本。

~~~powershell
./scripts/check-courtyard-reverse.ps1 -Run c1focus15 -Motion -Variant stock
./scripts/check-courtyard-reverse.ps1 -Run c1focus15 -Motion -Variant soft
python scripts/measure-courtyard-motion.py fad2d81798 202bf3d9df
python tests/runtime/courtyard_motion_test.py
~~~

测量脚本（`../scripts/measure-courtyard-motion.py`）核对 ZIP、六个模块、脚本、实际曝光和相机轨迹。两组在 X=2260～2308 的共同区间按每 4 单位插值统计，区域灰度均值的最大相邻变化分别为 1.439 和 1.393。普通距离、俯视近景的一像素差分分别为原版的 1.677、2.849 倍。近景接缝两侧能分辨浅色和深色骨料，未见沿缝亮边。

另取 x=480～799、y=440～599 的地面，分 20 个八行横条，减去每条均值，在下一帧左右各 48 像素内寻找均方误差最小的平移，再对相邻像素做亚像素拟合。两组各有 30 对，位移中位数均为向左 11 像素。原版与 soft 的条带平均绝对残差中位数为 0.844 和 2.181 灰阶，P95 为 2.375 和 2.952。用平均残差除以平均水平相邻像素差后分别为 0.252 和 0.257。增强组绝对变化较大，和纹理本身的对比度上升有关。配准误差、采样及压缩也会贡献残差，仍需正常行走时观察颗粒和闪烁。

#### 地面步行与视角起伏

~~~powershell
./scripts/check-courtyard-reverse.ps1 -Run c1studio17 -Walk -Variant stock
./scripts/check-courtyard-reverse.ps1 -Run c1studio17 -Walk -Variant soft
python scripts/measure-courtyard-motion.py 442e8c78cd 601a382934
~~~

横移前关闭 noclip，恢复地面碰撞，用 +speed 和 +moveright 采 48 帧。原版与 soft 分别有 26、25 次服务端水平速度达到 85±0.5，最后 16 次均达标，峰值均为 84.998。共同区间的最大 X 间距为 2.333、2.290，区域均值最大相邻变化 1.331、1.310。普通和近景的一像素差分为原版的 1.676、2.850 倍。

| 原版 / soft | 水平配准 | 先补偿眼高再水平配准 |
| --- | --- | --- |
| 31 / 32 对的条带残差中位数 | 2.483 / 4.422 | 1.573 / 3.647 |
| P95 | 5.316 / 7.788 | 3.624 / 4.983 |
| 相对残差 | 0.527 / 0.531 | 0.361 / 0.426 |

按地面 Z=448、俯角 19° 和每帧实际眼高估算逐行垂直位移，最大 0.619 / 0.630 像素。补偿会引入线性重采样，可能平滑高频。soft 仍有较大残差，需在正常播放时检查近景颗粒和闪烁。此处只验收横移取样，未冻结参数。

### 来源与回退复测

样例生成器（`../tests/runtime/courtyard-overrides.cjs`）创建全新隔离目录，两份 Patch 共用相同包名和主 VMT，只给后一份被包含文件追加注释。显式关闭样例也提供匹配摘要，防止用摘要失配掩盖优先级错误。使用上面的变量。

~~~powershell
node tests/runtime/courtyard-overrides.cjs sample-v1 patch-v1
$p='build/perf/overrides-patch-v1'
./scripts/check-visual.ps1 -Scene pbr_world -ReferenceRoot "$p/patch" -PbrPackRoot "$p/patch" -DdsExpected roughness
./scripts/check-visual.ps1 -Scene pbr_world -ReferenceRoot "$p/changed" -PbrPackRoot "$p/patch" -DdsExpected fallback
./scripts/check-visual.ps1 -Scene pbr_world -ReferenceRoot "$p/disabled" -PbrPackRoot "$p/disabled" -DdsExpected fallback
./scripts/check-visual.ps1 -Scene pbr_world -ReferenceRoot $vtf -PbrPackRoot "$packs/bc4" -DdsExpected native
./scripts/check-visual.ps1 -Scene pbr_world -ConflictFixture -PrecacheTrace -NoSoundPrecache -PbrPackRoot "$packs/bc4" -DdsExpected fallback
~~~

核对 PBR_SOURCE 的 VMT、包含文件和 VTF 实际来源。修改包含文件时应看到 source_mismatch。显式关闭和原生声明应跳过清单。冲突样例还要验证只替换 VTF 的包先命中、另一包被遮盖、缺失和截断分开报告、挂载前后哈希相同。卸包恢复需再次运行不带任何包参数的原版对照。

## RTX Remix 参考分析

2026-12-13 只读核对两个项目，没有运行外部二进制或移植素材。主仓库在 build/perf/references/l4d2-rtx，配套仓库采用部分克隆，只读取选定对象。

- [兼容层 1fc8ded](https://github.com/xoxor4d/l4d2-rtx/tree/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e) 是 Win32 x86、D3D9 与定制 DXVK Remix 路线。[世界绘制](https://github.com/xoxor4d/l4d2-rtx/blob/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e/src/components/modules/model_render.cpp#L606-L616)把相应网格的位置、法线、两套纹理坐标与世界矩阵交给固定功能管线，供 Remix 接管。检查 102 张 VTF 文件头，100 张是 128² 标记图，2 张为 8² 效果图。未发现按此流程批量放大原版贴图的证据。
- [街道配置](https://github.com/xoxor4d/l4d2-rtx/blob/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e/assets/l4d2-rtx/map_configs/c1m2_streets.conf)单设天空亮度、体积雾颜色、视距淡出和 Bloom。[场景配置](https://github.com/xoxor4d/l4d2-rtx/blob/1fc8ded63a8491e9c1972eb2940d6cebbc20ad9e/assets/l4d2-rtx/map_settings.toml)还处理可见性、雾与锚点。镜头中的明暗层次和远景辨识度会受这些设置影响。
- [配套资源 723bfb0](https://github.com/xoxor4d/l4d2-rtx-base-mod/tree/723bfb0f129a76c2a916444cf6e56dc3e082d288) 用 USD 图层分开配置世界、道具、灯光、自发光、水等。[刷纹混凝土](https://github.com/xoxor4d/l4d2-rtx-base-mod/blob/723bfb0f129a76c2a916444cf6e56dc3e082d288/mods/l4d2rtx/hq_world.usda#L269-L315)引用主色、切线法线和粗糙度。读取三张 DDS 的文件头，均为 2048²、12 级 mip。原版顶级 DXT1 块的 XXH3-64 确认该资产对应 concrete_floor_10。庭院地面 concrete_floor_02 为 131B2A2F1A0F7EAA，未命中这两个高清图层。没有证据确定展示截图使用了哪些包、升频或锐化参数。
- 此处只参考分层对照方法和视觉表现。x64 DX11 沿用原生前向绘制、烘焙光与局部探针，按光源和材质语义统一校准。没有接入 Remix 路径追踪，不能把两项目的效果差异归因于单一贴图。

### 原版哈希反查

离线扫描脚本（`../scripts/remix-hashes.py`）依赖 Python 的 xxhash 包和 build/perf/references/l4d2-rtx-base-mod 克隆。运行 `python scripts/remix-hashes.py`，读取隔离游戏五个原版 VPK 索引，逐项校验 CRC，结果写入 build/perf/remix-hashes.json。按 [Remix 的上传数据哈希](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/src/d3d9/d3d9_common_texture.cpp#L652-L686)计算每级 DXT 压缩块的 XXH3-64 和旧 XXH64，排除 VTF 头、缩略图和其他级。对照[首张颜色纹理的材质哈希](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/src/dxvk/rtx_render/rtx_materials.h#L2059-L2065)。

[原版对照表](remix-materials.csv)列出 723bfb0 的 hq_world 和 hq_props 中 29 个标识。7,325 张有效 VTF 中 7,010 张符合单帧二维 DXT 条件，共检查 66,499 级。29 项各自仅命中一张顶级纹理，全部为 XXH3-64。直写的 $basetexture 引用只作候选，可能多对一或为空，不能代替 Patch、地图覆盖和引擎来源验证。贴图命中也不代表所有 USD 参数已支持。
