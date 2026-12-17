# WOA 与 Mac-Port 移植审查

2026-12-16 对照本地 main 的 483f7f5 及当前暂存、未暂存和新增文件。两仓库共同 main 为 c6e36f88f0ce10ee115451060d56d3efe0b46c82。WOA 的 port/woa-arm64 截至 d7c62f7，Mac-Port 截至 b941ba4。两者都是社区分支，无法据此判断 Steam 资源是否最新。

[逐提交文件明细 CSV](port-audit.csv) 可按建议列筛选。建议优先移植 20 个文件中的特定改动，另 361 条先验证。以下优先级按本地 Windows x64 和原生 DX11 的适用性及出错影响排列。

## 实施进展

以下统计和 CSV 保留移植前审查基线。P0 和 P1 的通用修复现已进入工作区，VVD 在 datacache 分配前校验，IVP 由准备脚本应用。另采用材质队列同步、粒子缓冲池、资源访问控制、VTF 头校验与插件查询短路。验收见[开发进度](progress.md#当前状态)。

## 建议移植

| 优先级 | 来源 | 文件或范围 | 需要补齐的内容与验收 |
|---|---|---|---|
| P0 | Mac abb04bb | r_studiodecal.cpp | 本地 0fabae4 已保护投射暂存。补顶点总量、空历史退出及三处绘制前顶点和索引检查。按 DX11 GetMaxToRender 实际容量测试临界值与超限情况，避免写死 32768。 |
| P0 | Mac 69dd95a | r_decal.cpp | Shader_DecalDrawPoly 用 64 位 VertexFormat_t 保存格式，验证高位标志和普通表面贴花。 |
| P0 | Mac f09f0c2 | studio.h | Studio_LoadVertexes 在 VVD 修正表复制前验证源范围和目标剩余数量，对照正常模型和异常修正表。 |
| P0 | Mac abb04bb | cmaterial.cpp | 补调制参数为空、错误材质自引用和缺 VMT 时的处理，验证缺材质 Mod 和正常材质。 |
| P1 | Mac f09f0c2 | overlay.cpp、sv_framesnapshot.cpp、particle_property.cpp | 分别检查普通和水面覆盖贴花材质索引、换图后旧快照句柄、粒子创建失败。用地图切换和缺失粒子定义回归。 |
| P1 | Mac 69dd95a | 6 个 HUD 或计分界面文件及 vaddons.cpp、vscriptedmodes.cpp | 逐 API 核对字节和字符单位，拼接按剩余字符容量限制。用长中文名称、插件类型和作者标签验收。 |
| P1 | WOA d7c62f7 | terrorgamerules.cpp、matchext_l4d.cpp、mm_title.cpp、mm_title_gamesettingsmgr.cpp | 初始化路径缓冲区，补任务、模式和成员配置判空。对照原版和自定义战役，保留默认模式和协议。 |
| P1 | WOA d7c62f7 | ivu_vector.hxx | 将插入时的下标访问与递减拆开。通过固定物理依赖的准备流程应用，避免直接改生成的 vendor。验证首、中、尾插入顺序。 |

## 需要先验证的差异

- 两分支的 c_te_decal.cpp 仅改空指针写法。模型贴花、世界表面贴花和覆盖贴花分别在上表三个路径处理。DX9 动态索引和纹理句柄单独在手动 DX9 对照时评估。
- 地图 SafeMulMapSize 来自 Mac f09f0c2，首面范围仍需复核。b941ba4 的静态网格延迟释放和静态道具缓存已有移植，材质线程事件队列同步需另测。
- WOA 的 NAV 排序与索引、离线会话所有权、脚本空参数先做地图和脚本回归。Mac 的 VTF 限制、粒子同步、遮挡查询、插件查询、WAV 重采样及 FOV 持久化分别检查 Mod、渲染、音频和分屏兼容性。保留现有玩法、认证、协议和挂载顺序。

## 提交统计

| 来源 | 记录 | 去重路径 | 已移植 | 已有等效实现 | 平台专用 | 待移植 | P0 | P1 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| WOA | 1371 | 1268 | 9 | 656 | 650 | 56 | 0 | 5 |
| Mac-Port | 651 | 582 | 19 | 75 | 232 | 325 | 4 | 11 |
| 合计 | 2022 | 1678 | 28 | 731 | 882 | 381 | 4 | 16 |
| WOA [0d88704](https://github.com/stephen-cusi/left4dead2_src/commit/0d88704a3b258ccc77e4a5f88fd8b0e2ce949ca1) | 51 | 51 | 0 | 8 | 37 | 6 | 0 | 0 |
| WOA [125647f](https://github.com/stephen-cusi/left4dead2_src/commit/125647f2479a16e04607fe21ffc26ec8ffb107b7) | 621 | 621 | 0 | 545 | 76 | 0 | 0 | 0 |
| WOA [bf9b5e1](https://github.com/stephen-cusi/left4dead2_src/commit/bf9b5e1e538d507016ade36603a9813749ea2361) | 29 | 29 | 0 | 19 | 7 | 3 | 0 | 0 |
| WOA [586bca5](https://github.com/stephen-cusi/left4dead2_src/commit/586bca5e5c40264c5fdb486b8419981ec2d294b0) | 484 | 484 | 1 | 68 | 407 | 8 | 0 | 0 |
| WOA [24f6278](https://github.com/stephen-cusi/left4dead2_src/commit/24f62787776a038b0f97eaa0375be46762b2bd2a) | 31 | 31 | 2 | 13 | 9 | 7 | 0 | 0 |
| WOA [1f95502](https://github.com/stephen-cusi/left4dead2_src/commit/1f95502c9fff172142a6ab2b7be8c6f8131df305) | 9 | 9 | 0 | 0 | 9 | 0 | 0 | 0 |
| WOA [d7c62f7](https://github.com/stephen-cusi/left4dead2_src/commit/d7c62f7277297198c5dea3ac0491a4ac4436b1c2) | 146 | 146 | 6 | 3 | 105 | 32 | 0 | 5 |
| Mac-Port [f09f0c2](https://github.com/smounives/l4d2_mac-port/commit/f09f0c2bb764faf9fbd0f3baa508720c8812ed84) | 503 | 503 | 7 | 63 | 165 | 268 | 1 | 3 |
| Mac-Port [552931c](https://github.com/smounives/l4d2_mac-port/commit/552931c9885b8edf4aee5ef3acecee65f54a013b) | 3 | 3 | 0 | 0 | 3 | 0 | 0 | 0 |
| Mac-Port [69dd95a](https://github.com/smounives/l4d2_mac-port/commit/69dd95abbc06d8a1f9bebd659765c5747785ea15) | 111 | 111 | 5 | 11 | 50 | 45 | 1 | 8 |
| Mac-Port [abb04bb](https://github.com/smounives/l4d2_mac-port/commit/abb04bb2051434a3681dc6264c069bbc61c753ce) | 10 | 10 | 0 | 0 | 6 | 4 | 2 | 0 |
| Mac-Port [f62909f](https://github.com/smounives/l4d2_mac-port/commit/f62909fcdb2b931096a579c285cd32d1fdd86d35) | 10 | 10 | 0 | 0 | 8 | 2 | 0 | 0 |
| Mac-Port [b941ba4](https://github.com/smounives/l4d2_mac-port/commit/b941ba4cf5d04adf58c1c705edb9eaa755062f77) | 14 | 14 | 7 | 1 | 0 | 6 | 0 | 0 |

## 核对口径

按 git rev-list --reverse 列出共同主线之后的提交，以 git diff --no-renames --numstat 比较每条提交与父提交，再用 --name-only -z 核对路径。每个提交和文件路径组合仅一行，同一路径跨提交重复计算。二进制行数以短横线表示。完整 SHA 和来源链接见 CSV。

- 已移植表示本地已吸收该文件的主要通用修复，包含工作区改动。混合文件的剩余差异见依据列。
- 已有等效实现表示本地已有对应逻辑、同语义写法或固定版本依赖，包括 WOA 24f6278 的物理源码。仅凭新增语句匹配的记录已在依据列注明，条件编译和执行顺序仍需复查。
- 平台专用包含目标架构、替代后端、参考构建及随附第三方依赖，保留本地 Xmake、MSVC x64、IVP 和 DX11。
- 待移植包含明确缺失和无法静态确认的差异。P0 和 P1 是该列的子集。其余记录按依据列复核后决定是否采用。

本表是源码静态审查，按文件归类，未逐个差异块进行运行验证。未编译或启动游戏。
