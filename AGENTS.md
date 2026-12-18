# L4D2 本地增强版协作指南

## 新会话从这里开始

1. 先看 [文档索引](docs/README.md)、[当前状态](docs/progress.md#当前状态)和[下一步](docs/progress.md#下一步)。读到“开发记录”即可，按需追溯历史。用户只说“继续”时，从“下一步”第一项尚未完成的工作接手。历史记录、未验证项和远期目标不自动转为待办。
2. 读[架构总览](docs/architecture.md)和[技术路线](docs/roadmap.md#开发顺序)中对应阶段的验收条件，再按任务查[工具速查](docs/tools.md)和专题。当前状态以进度页顶部为准，架构描述目标，路线定义顺序，历史记录只说明当时的结果。
3. 在仓库根目录运行 `git status --short --branch`、`git log -3 --oneline`，核对相关源码、未提交差异和未跟踪文件。保留已有工作。代码与文档不符时依据当前代码和可复现结果修正记录。不要把旧会话的本机构建或测试视为当前版本已验证。

## 保持项目方向

- 启动游戏时不添加 `-insecure`，也不使用会自动附加该参数的启动脚本。保留引擎的认证和安全检查。

- 在原生 L4D2 Source 1 分支上开发本地增强版。保留玩法、AI Director、VPhysics / IVP、VScript、存档、原资源格式、Mod 顺序与网络协议。工作范围见[架构总览](docs/architecture.md)。
- Windows x64、MSVC、C++23、Xmake。DX11 默认启用，DX9 仅手动对照，禁止自动回退。引擎负责渲染，外部工具离线升级资源。禁止启动、加载、绘制或后台自动转换材质。旧 Mod 缺少增强数据时沿用自身有效材质。
- 最终按[共存 ZIP](docs/architecture.md#目录与写入边界)新增 `left4dead2_x64.exe`，保留原版 `left4dead2.exe`。自带模块只从各自的 `bin64/` 和 `left4dead2/bin64/` 加载，旧 x86 DLL 留在原处。安装版视频设置独立使用 cfg/video_x64.txt，其余配置、EMS、存档与插件选择沿用原路径。增强和挂载只读源包，Workshop 由 x64 客户端沿用 Steamworks 同步。开发与测试只在隔离目录，禁止直接覆盖 Steam 安装。保留真实认证和安全检查，只在指定自建非 VAC 服验证联机。离线样例、真实订阅和真实联机分别记录。
- 改造引擎时按影响范围补[行为回归](docs/official-compatibility.md#导演与游戏行为对照)。确定性规则优先单测，地图与脚本交互用集成测试，独立渲染开发不等待随机事件。不得改变 AI Director 的决策、生成、物资和节奏，保留 AI、Tick、随机数调用顺序与物理行为。不得通过降低画质、减少敌人或模拟降频提速。行为或负载异常的样本作废。日常保留 `fps_max 300`，隔离基准才解限，按改动复测。

## Git 提交规范

- 提交标题、正文、页脚和带注释标签的说明统一使用英文。项目文档继续使用中文。
- 遵循 Conventional Commits 1.0.0。标题写成 `type(scope): description`，例如 `feat(dx11): add native MSAA support`。类型和范围小写，描述用动词原形开头，末尾不加句号，标题尽量控制在 72 个字符以内。
- 类型使用 `feat`、`fix`、`perf`、`refactor`、`build`、`test`、`docs`、`ci`、`chore`、`revert`。范围优先沿用模块名，如 `dx11`、`dx9`、`shader`、`material`、`engine`、`client`、`server`、`gameui`、`animation`、`physics`、`nextbot`、`workshop`、`renderlab`、`xmake`。
- 一次提交解决一个逻辑问题。避免 `update`、`misc changes`、`wip` 等含糊标题。复杂改动在标题后空一行，用正文说明动机、关键改动和实际验证结果。破坏性变更用 `type(scope)!:` 标记，并在 `BREAKING CHANGE:` 页脚说明影响与迁移方式。

## 开发与交接

- `main` 是唯一长期主线。高风险改造可用短期分支，里程碑使用带注释的标签。构建以 Xmake 为准，源码路径以当前仓库为准。
- 按[构建与测试](docs/build.md)运行受影响的构建和 GoogleTest，复用 `tests/`、Xmake 与 `gtest_main`。画面改动先跑 [Render Lab](docs/render-lab.md) 和受影响的渲染测试，需要实机定位时再选[单个相关场景](docs/build.md#固定视角画面对照)。涉及布局、资源优先级、脚本或协议时补对照验证。纯文档改动检查链接、锚点和 `git diff --check`。
- 用中文维护 `docs/`。有实质进展或阻塞时，同次更新进度页的当前状态、下一步和[开发记录](docs/progress.md#后续记录模板)。写清改动、实际命令、结果、未验证项和下一项通过条件。变更设计或排期时同步架构、路线和相关专题，新文档加入索引。避免在多个入口维护当前任务副本。
