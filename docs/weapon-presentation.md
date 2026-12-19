# 客户端武器检视与机瞄 ADS

后续遵循[武器外观与资源归属](architecture.md#武器外观与资源归属)。目前[检视音效查找](../src/game/client/terror/weapon_pose_runtime.cpp)按声音名匹配，尚不能区分不同包的同名事件。扩展时先在事件查找和 WAV 打开两处传递来源，再验证实例隔离。

## 武器与视野设置

增强设置中的“准星”已改名为“武器与视野”，并提供武器设置和准星设置两个子页。武器设置包含世界视野 60–120（默认 106）、手模视野 45–100（默认 51）和机瞄方式。106 在 16:9 的水平视野表示下精确保持原生 Source 90 度，其他数值只改变本地第一人称世界投影，不写入玩家 FOV，不影响散布、灵敏度、弹道或协议。手模视野沿用原生 `cl_viewmodelfovsurvivor`，暂停菜单中也可实时预览。

持枪手菜单项暂时隐藏，保留已有偏好。底层使用 `cl_righthand`，默认右手。左手只对本地生还者单持枪且允许镜像的武器生效，双持、近战、物品、观察者、第三人称和特殊镜头保持原生。切换时刷新手模和附加模型缓存，并补偿 `attach_camera`，避免改变玩家视角。`switchhands` 可切换偏好。左右手会自然镜像枪身上的文字和贴花，含特殊相机骨的 Mod 需要实测。

机瞄仍只支持带完整作者动作的 Mod。键位页只保留一个机瞄键，按住或单按切换在“武器与视野 → 武器设置”中选择，默认按住。未知动作不会强行套用通用 ADS。

2026-12-19，在 `61be14a3` 基础上实现。[输入与播放](../src/game/client/terror/weapon_pose_runtime.cpp)、[模型识别](../src/public/weapon_pose_catalog_rules.h)、[阶段切换](../src/public/weapon_pose_motion.h)和[单测](../tests/render/weapon_pose_tests.cpp)均已接入。

**检视广泛兼容，新增 ADS 只用于自带专用机瞄动作且名称与活动匹配的 Mod。** 原版和不支持的模型保留腰射及原生开镜。取消通用举枪、无动画瞄线求解和玩家六轴校准方案。静态识别只产生候选，不能证明动作可用。

## 玩家操作

沿用现有键位设置，保留增强设置的四个主标签。把两个动作放在武器操作附近，动作行内给出简短提示。

| 操作 | 默认键位 | 提示 |
|---|---|---|
| 检视武器 | I | 按一下检视，按住可循环。 |
| 机瞄 | 未绑定 | 仅绑定一个键。仅支持带机瞄动作的武器。 |

**只有按下检视键（默认 I）才发起一次检视。** 不弹菜单，不要求选择动作。原生拾取、救援、闲置、切枪、模型加载和松键都不能触发检视。模型识别只决定按键后播放什么，不改变原生行为。

在[增强设置 → 武器与视野 → 武器设置](../src/gameui/l4d360ui/enhancement_settings.h)选择“机瞄方式”。默认按住，松开放下。单按切换时按一次举枪，再按一次放下。两种方式共用同一键位，偏好由 cl_weapon_ads_toggle 保存。切枪、失焦或打开菜单会清除当前瞄准状态。保留右键推搡和原开镜。不支持机瞄的武器保留准星，不弹提示。

参照[全屏地图键位](../src/gameui/optionssubkeyboard.cpp#L274)动态追加，沿用原列表改键、清除、保存和恢复默认。I 为英文字母。首次配置仅在 I 空闲且没有检视绑定时设置。已有冲突则保留原用途，检视显示未绑定。记录初始化状态，玩家手动清空后重启不自动补绑。验收覆盖改键、清除、冲突、重启、恢复默认与菜单输入焦点。

## 检视兼容范围

五种路径共用一个检视键。优先读取明确检视名称或 l4n_lookat 标记。没有标记且序列名仅表示普通伸手或闲置的旧包，使用通用翻转，避免误播原生交互。

| 来源 | 识别依据 | 处理 |
|---|---|---|
| L4N 物品伸手 itempickup | ACT_VM_ITEMPICKUP 的 EXTEND、LOOP、RETRACT 和对应层 | 支持完整三段和仅循环段。乌兹的三套 inspect 都挂在 ITEMPICKUP_LOOP |
| L4N 队友伸手 helpinghand | ACT_VM_HELPINGHAND 同组三段 | 依据作者标注或明确的检视名识别，真实救援和伸手立即接管 |
| L4N 闲置动作 fidget | ACT_VM_FIDGET 与可能存在的 FIDGET_LAYER | MP5 的 inspect 和五份模型的 js / JS 挂在这里。普通闲置动作也使用该活动 |
| 独立检视动画 | 识别 inspect、js 及其下划线后缀，忽略大小写 | 支持独立单段、多变体和配套手臂层。已按活动命中的同一序列去重，避免重复播放 |
| 程序化检视 | 无专用动作的普通武器 | 用安全支点轻量翻转和回位。穿模时保留原姿态 |

前三项是本地 L4N 包明确列出的三种入口。后两项是本项目扩展。展示编辑器 l4n_vm_inspect_mode 单独处理。兼容目标是读取模型现有数据及动作语义，无需安装插件。仅有普通伸手活动的模型不自动播放伸手动作，优先使用安全的通用翻转。按[武器活动翻译](../src/game/shared/terror/weapons/basesniperrifle.cpp#L142)兼顾武器专用变体。

### 检视按键验收

| 操作或条件 | 预期表现 |
|---|---|
| 短按 | 按下即开始，松开后仍完整播放一次。按键自动重复不重启检视 |
| 长按 | 同一动作进入循环段后持续播放，不重复前摇。没有安全循环段时只播一次 |
| 长按后松开 | 退出循环，播放剩余收尾或 RETRACT。缺少收尾时平滑回位 |
| 同一把枪有多个检视动作 | 每次有效按下轮换一套，同一次长按不换动作。分屏独立，不消耗游戏随机数 |
| 序列包含 `l4n_lookat` | 按归一化区间 0 ≤ `loop_start` < `loop_end` ≤ 1 循环。缺失或无效时只使用确认可循环的 LOOP 段 |
| 模型包含 `l4n_inspect` 附件 | 程序化检视优先使用有效附件作为旋转原点，缺失或无效时用安全默认支点。不额外旋转作者动画 |
| 开火、推搡、换弹、切枪、真实拾取或救援 | 当帧打断，不等收尾，不自动恢复。忙碌时按检视键不排队，需重新按下 |
| 只有普通伸手或闲置动画 | 不把这些活动当作检视。按键时走安全的程序化检视，未按键时原动作照常执行 |

### 首轮验证范围

普通无镜步枪和单持冲锋枪优先。带原生开镜的武器保留原开镜。首轮不接管双持、固定机枪、投掷物和近战。只给本地生还者第一人称显示，队友看到原第三人称动作。单机、房主与远端走同一客户端路径，不使用本机逐击接口。

## 三份参考与本机模型

参考版本及许可见[原报告](combat-presentation.md#三份参考的证据)。本次复查关注动作触发、准星联动和无动作时的能力。

- **L4N 2.51.0** 的 readme_l4n.txt 与 mdl_extension.qc 区分主动检视、展示调姿和自定义开镜。可借鉴短按、长按、loop_start / loop_end 和 l4n_inspect 旋转支点。模型作者有时借用 itempickup、helpinghand 或 fidget 存放检视，只有明确适配时才采样。文档还提到 ADS 插件可能与伸手晃动冲突。没有证据能从该包得到通用瞄线算法。
- **[Skeeto](https://github.com/regoists/Skeeto/blob/ff295f8126a1fc04934fcdb2584c572b37d72760/src/skeeto/core/view/skeeto_xhair_runtime.cpp#L269)** 记录了仅靠活动名和序列号识别 L4N 主动检视会漏判。我们可以让准星直接读取本槽的检视和机瞄权重。不要从武器动画名称反推玩家按键。
- **[GVHBOX](https://github.com/GVHBOX/L4D2-Damage-Kill-HUD-Hitmarkers/tree/61d43bb338ce860523965098c953e31a562907c1/vscripts_readable)** 提供反馈分级与限频参考。可读脚本中未发现第一人称武器姿态求解。检视或机瞄期间，已有的击杀反馈仍按战斗事件独立播放。

### 离线实测

对 `build/full-mods-20261219145857/addons` 递归枚举 77 个 .vpk。75 个按 [VPK 索引](../scripts/vpk-index.cjs)逐包读取，另两个为 L4N、Skeeto 的 ZIP 包。按 [studio.h](../src/public/studio.h) 检查 models/v_models 直属目录下以 v_ 开头的 MDL v49，得到 **23 份**，含重复路径、非枪械和引用外部序列的模型。统计的是文件样本，不能据此估算工坊支持率。未修改挂载或执行包内程序。

| 样本 | 实际读到的内容 | 设计含义 |
|---|---|---|
| APEX 乌兹，v_smg，CRC32 fda0036c | ADS_idle / in / out / fire，多个 inspect 与配套 layer，骨骼 ads_center_sight_alternator_02。ADS_fire 有 4 个序列事件 | 可测作者动作、手臂层与相机联动。不能额外重播开火事件 |
| 工坊 3460191904，v_smg_mp5，65e0ba8a | ads_on / off / idle / fire / fire2 / reload / reload_empty，inspect 有 5 个事件 | 开始与结束命名不同。即使找到专用序列，也要检查事件和混合方式 |
| 工坊 3716295002，v_rifle，6cf1cb63 | 32 个本地序列，未见明确 ADS 或 inspect 名称。与[官方步枪](combat-presentation.md#模型适配与校准)同路径、不同内容 | 实际有 kj_idle、kj_fire 和 js，适合验证非英文习惯命名与同路径隔离 |
| 工坊 3424341087 等六份 | 自动霰弹枪、M60、SPAS、猎枪、Scout、军用狙击枪有 RW_Rear_Sight 和 RW_Sight | 骨骼不作为 ADS 开启条件 |
| 工坊 3270358085，v_rif_sg552 | 本地序列为 0，有一个包含模型 | 必须查询运行时合并后的序列，不能只扫本地表 |

对六对骨骼取 [poseToBone](../src/public/studio.h#L252) 的刚体逆变换原点，保留两位小数得到近乎一样的两点，约为 (0, 0, 3.94) 与 (0, −3.91, 3.95)，间距约 3.91 个模型单位。可能共用骨架。绑定姿态与游戏内 idle 有区别，骨骼原点也可能在零件转轴上。必须核对实际网格上的照门缺口和准星顶端。仅检查附件会漏掉这些骨骼。

## 社区项目参考与原生实现

以下是 Garry’s Mod 社区的武器实现，不能据此推断 COD 内部实现。只读研究 Lua 行为，未引入外部代码、模型、音效或脚本。

| 参考 | 原生取舍 |
|---|---|
| ARC9 [sh_inspect.lua](https://github.com/HaodongMo/ARC-9/blob/9569914db8d8f765ecf4ee19f32ce1aa17998c59/lua/weapons/arc9_base/sh_inspect.lua#L14) 既支持一次性动作也支持三段检视。[sh_sights.lua](https://github.com/HaodongMo/ARC-9/blob/9569914db8d8f765ecf4ee19f32ce1aa17998c59/lua/weapons/arc9_base/sh_sights.lua#L13) 允许举枪接管检视，单独维护瞄准进度 | 保持一个检视键。举枪可从检视姿态混入，收枪时再次举枪沿用当前进度。切换时在同一份原生骨骼上分别采样前后动作再混合，避免叠两遍增量后坐 |
| ARC9-COD2019 的 [M4 配置](https://github.com/Seulyy/ARC9-COD2019/blob/7a8d523a4bc183485b305bac7289654fcdf5fe21/lua/weapons/arc9_cod2019_ar_m4.lua#L82) 按武器声明瞄准换弹能力，分开配置空仓换弹、举放枪音效与[检视音效时间点](https://github.com/Seulyy/ARC9-COD2019/blob/7a8d523a4bc183485b305bac7289654fcdf5fe21/lua/weapons/arc9_cod2019_ar_m4.lua#L920) | 从 MDL 读取实际能力，使用原生序列时长和事件周期。散布、移动、后坐、世界 FOV 和射击规则保持原值 |

### 开火、换弹和声音

- [FireBullet](../src/game/shared/terror/weapons/terrorgun.cpp#L1024) 只在客户端首次预测或非预测路径通知本地表现。每帧用实际发射数推进变体，绘制最近一发，识别编号后缀与末发 _last、_last1。无限弹药无需弹匣减少。原生预测时间可能领先画面，通知先保存，下一次非预测手模更新才启动动画。
- [Reload](../src/game/shared/terror/weapons/terrorgun.cpp#L630) 成功后、弹匣回收到备弹前区分有弹和空仓。对应动作按原武器换弹时长播放，不写回攻击时间。换弹完成且仍请求机瞄时回到瞄准。缺少该动作、主动退出或受阻时使用原武器动作。保留原换弹事件。
- [事件筛选](../src/game/client/terror/weapon_pose_events.h) 只在检视及举放枪阶段播放允许的机械音。按周期跨越播放，循环不重放前摇。只停止本地创建的音源。已注册声音优先。未注册时从已挂载的 `l4n/scripts/sound/*.txt` 读取直接指定 wave 的机械音，限 gunother 或 Wpn/Inspect 等允许路径，不覆盖全局声音。独立包的 Rndwave、语音、拔枪、换弹、近战和停止指令未接入。乌兹双包测试在 -SmgAddon 后追加 -UziSoundAddon 指定配套音频 VPK。

## 接入当前引擎

1. **输入与生命周期**。沿用[键位设置](../src/gameui/optionssubkeyboard.cpp)，增加独立本地按下和释放命令，默认不抢右键推搡或原生缩放。每个分屏槽维护武器和手模句柄、检视阶段、举枪权重和输入状态。换枪、失焦、换图、死亡、被控和第三人称清空。开火当帧取消检视，专用 ADS 可保持。换弹、推搡和救援原动作优先。完整优先级见[状态表](combat-presentation.md#检视与机瞄共用的姿态)。
2. **程序化检视**。[CalcViewModelView](../src/game/shared/terror/terrorviewmodel.cpp#L275) 在原姿态、闲置、滞后和震动之后发布非预测帧快照。[骨骼混合](../src/game/shared/terror/terrorviewmodel.cpp#L400) 在原姿态上绕支点旋转全部根骨，按手枪、冲锋枪、步枪和重型枪械分别调整弧度与支点，1.3 秒内完成侧转、观察顶部和回位。
3. **原生动画适配**。独立采样作者动作，有配套层时使用该层。增量开火叠在机瞄待机姿态上，待机相位在连续开火期间持续推进。检视淡入淡出最长 100 毫秒。保留原武器事件，只补充筛选过的本地机械音，不修改预测序列。
4. **相机隔离**。[手模绘制](../src/game/client/c_baseviewmodel.cpp#L500) 会读取 attach_camera，[ModifyPlayerView](../src/game/client/c_baseviewmodel.cpp#L920) 会将缓存角度加回视图。专用动作不能把额外镜头运动带回玩家视角。保留原动画相机输出，不能隔离时停用该专用动作。另查枪口、抛壳、手电、附加手臂、左右手镜像及近裁切。
5. **复用 HUD**。[枪械准星](../src/game/shared/terror/weapons/clientterrorgun.cpp#L66) 和[击杀提示](../src/game/client/terror/hud/hud_killmarker.cpp#L325) 已共用 [CenterX](../src/public/combat_hud.h#L28)。保留其偏航修正与分屏视口。机瞄时只改变准星最终绘制透明度，保持 SpreadMotion 更新。原版和自定义分支都要覆盖。成套动作举枪到位后隐藏准星，放下时恢复。不得全局切换 crosshair 或隐藏整个 HUD。
6. **界面**。按[玩家操作](#玩家操作)接入原键位列表。模型适配信息只用于开发诊断。

## 仅支持 Mod 专用 ADS

复核 23 份本地序列表。以 ACT_PRIMARY_VM_ 为前缀，检查 IDLE_TO_LOWERED、IDLE、PRIMARYATTACK、LOWERED_TO_IDLE 四类活动是否同时存在。**8 份候选**中有 2 份按 ADS 命名，5 份以 kj、kj_idle、kj_fire 系列和 gj 命名，另 1 份 AK 序列名不可读。五份 kj 样本为工坊 3372750017、3461334429 的单手枪、3474365013、3479032670、3716295002。之前仅凭英文标签将最后一份当作无动作样本，现已更正。未检查外部包含序列和真实动作，数字仅代表本地表匹配。

1. [OnNewModel](../src/game/shared/terror/terrorviewmodel.cpp#L313) 清空缓存，首次按键时解析合并序列表。支持 ADS 和 kj 两族一致的四段名称及活动，不支持乱码名称和仅有瞄具骨骼的 Mod。每次换包仍需核对实际瞄线，自动识别不保证网格对齐。
2. 首版验证举枪、持枪、瞄准开火、放下四段。缺关键动作时不自动拼凑。支持可选的专用换弹和空仓换弹。非支持模型按 ADS 键不改变姿态、准星或检视。手模只有瞄具骨骼不构成支持。
3. 用[实际武器投影](../src/game/client/viewrender.cpp#L1403)核对照门与 HUD 中心。在[计算姿态](../src/game/client/view.cpp#L702)之后仍有[武器 FOV](../src/game/client/view.cpp#L740)和[宽高比修正](../src/game/client/view.cpp#L944)，注意[附件坐标补偿](../src/game/client/c_baseviewmodel.cpp#L40)。静止时以 1080p 误差不超过 2 像素为目标。射击穿模、异常镜头或无法对准时关闭该模型 ADS。

## 隔离验收记录

[短场景](../tests/runtime/weapon_pose.txt)由 [check-visual.ps1](../scripts/check-visual.ps1) 启动，使用 Dev 的 c1m2_streets、DX11 和 1280×720。用 `./scripts/check-visual.ps1 -Scene weapon_pose -SmgAddon $addon` 指定含三套检视和专用 ADS 的 APEX 乌兹 VPK。脚本只复制到隔离目录并只读挂载。省略参数时按原版枪械预期检查。测试结束恢复原 config.cfg。

- 本轮 Dev 客户端摘要前缀 0f7cba1b。用 `./scripts/check-visual.ps1 -Scene weapon_pose -SmgAddon build/full-mods-20261219145857/addons/workshop/3460191904.vpk -Mp5` 取得 weapon_pose-vis_fc3f92b5ef。MP5 检视、推搡、举枪、两发射击、普通换弹、恢复机瞄和放下均通过，累计 4 次本地音源返回，未试听。检视约 1.5 秒截图几乎全被枪身遮住，尚待核对作者原动作。此轮在脚本追加检视截图状态和音源断言前完成。
- 乌兹复测 weapon_pose-vis_3bb5a8563f 未进入 ADS，未确定中断原因。固定队友和调整机位后，同版客户端 weapon_pose-vis_b4600acb63 通过，识别三套检视，实播第一套，推搡打断，瞄准打出三发并放下。未记录机械音。720p 截图中心附近 33 个黄色像素平均 y=361.9，约低 2 像素。
- 首版带乌兹记录为 weapon_pose-vis_883b4fb205。控制台确认 I 绑定。原版步枪按检视命令后进入通用翻转，松键后播完，按机瞄仍为腰射。乌兹检视选择序列 19、层 20。推搡立即回到原动作，持枪序列 55，开火序列 58，释放后回到腰射。截图检查了翻转、手部动画和机瞄。键盘实按、改键保存及清除未实测。
- 两次 720p 截图中心小区域的黄色瞄点像素平均高度约为 362.0 和 362.5，较 y=360 低约 2–3 像素。此为 JPEG 颜色估计，包含原动画晃动，未通过静止精度验收。未硬编码该 Mod 的全局偏移。长按区间与救援伸手标记仅有规则测试，尚未用相应作者包复验。
- 首版未播放检视音效，后续已加入本地机械音筛选。带 IK 或动态相机骨的模型、分屏、联机、同输入射击时序和重 Mod 性能仍待验证。

## 建议验证顺序

1. 用乌兹和 MP5 验证 itempickup 多变体、fidget、短按长按和真实交互中断。另找明确借用 helpinghand 的样本，实际动作未确认前不宣称兼容。官方步枪验证普通伸手不会被误判、未按检视键时不触发检视。
2. 乌兹与 MP5 验证专用 ADS。用 3716295002 对照同路径官方步枪，检查活动别名、切包后状态清空及无动作时原样腰射。
3. 用 GoogleTest 覆盖姿态求解、异常输入、反向过渡、分屏和档案切换。先跑 Render Lab 与受影响渲染测试，再对照同输入下的射击方向、原散布、后坐、推搡、随机调用和命中结果。额外检查动态准星恢复、击杀叉、不同手模 FOV、宽屏、手臂穿模与帧时间。单机和指定自建非 VAC 服分开记录，保留认证。出现视角、模拟或动作时序变化就停止扩枪。
