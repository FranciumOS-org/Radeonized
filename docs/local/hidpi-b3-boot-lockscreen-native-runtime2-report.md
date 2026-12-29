# 子代理执行报告 — 开机锁屏 1280x800 花屏收尾运行时报告（3bnd-jd）

## 1. 任务与阶段

- 阶段：3bnd-jd（阶段 3 B3：开机锁屏 1280x800 花屏收尾运行时报告）
- 基线提交：`5c11c1e`
- 分支：`wujie14-680m`
- 对应方案/前序文档：
  - `docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md`（3bnd-ir，静态诊断）
  - `docs/local/hidpi-b3-boot-lockscreen-native-runtime-report.md`（3bnd-iu，运行时数据）
  - `docs/local/hidpi-b3-switch-fade-fix-report.md`（3bnd-iv，deferred B3 写原型）
  - `docs/local/hidpi-b3-defer-default-runtime-report.md`（3bnd-ja/3bnd-jb，默认开启与复测）
- 当前运行构建：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（3bnd-ja 构建，
  `-rbgpufb3defer` 已默认开启）
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、
  未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：本文明确区分「用户实机观测（用户自述）」「文件读数（既有
> 报告/源码中可复核的计数与日志）」「分析判读（推断，不是新增测量）」。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-boot-lockscreen-native-runtime2-report.md` | 新增本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-jd 条目（提交） | 否 |

未提交 `docs/local` 报告；未提交用户未提交文件 `tools/modeset.m`、`.vscode/`、
`tools/re/__pycache__/`。

## 3. 实现说明

- 做了什么：汇总用户 2026-12-29 最新实机目视结论，与 3bnd-iu 开机时间线/计数、
  3bnd-iv 的 deferred B3 写机制、3bnd-ja 默认开启与 3bnd-jb 复测读数对照，
  给出收尾判读与结论边界。
- 新增/修改的 API、诊断键、默认 token：无（本任务只读分析，未改代码）。
- 明确未做：未新增任何采集、未重跑任何命令去读取新硬件状态、未把目视结论
  写成逐帧验证、未量化花屏消失程度、未改变任何寄存器或 boot-args。

## 4. 构建与静态验证

本次为既有构建与既有文档/源码的只读判读，未执行构建。

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/提交 | `git branch --show-current` / `git log --oneline -5` | `wujie14-680m`，HEAD `5c11c1e` |
| 工作区 | `git status --short` | 仅既有未提交项：`M tools/modeset.m`、`?? .vscode/`、`?? tools/re/__pycache__/` |
| deferred 默认开启 | 复核 `RBAMDFramebuffer.cpp:687,724,820`（`b3DeferArmed = scaledWriteArmed && amtrArmed && argOn("-rbgpufb3defer")`）与 3bnd-ja 报告 | 无正 token 时仍默认 Armed |
| deferred 提交路径 | 复核 `RBAMDFramebuffer.cpp:2235-2246`（缩放档走 `b3DeferPrepareSlot`，只预检不写）、`:2263-2270`（缩放→原生挂起 restore）、`:2887-2891`（首个 `amtr` 的 `b3DeferCommitWithFlip`）、`RBAMDFramebufferB3.cpp:359-418`（在 OTG master lock 内与 `hubpProgram` 地址同提交） | 与 3bnd-iv 报告一致 |
| 既有运行时读数 | 复核 3bnd-iu、3bnd-jb 报告及 `docs/JOURNAL.md` 对应条目 | 见第 5 节 |

## 5. 实机/用户验证

### 5.1 用户实机观测（本条为最新，用户自述，仅目视）

- 用户 2026-12-29 最新反馈原文要点：**“经肉眼观察，修复切换分辨率时的花屏
  问题后，开机不再花屏”**。
- 即：在修复切换分辨率花屏（3bnd-iv/ja 的 deferred B3 写默认开启）之后，
  开机锁屏阶段此前报告的 1280x800 花屏已不再出现。
- 观测方式为**仅目视**，无逐帧采集、无录屏、无花屏消失程度的量化描述，
  也未说明是否观察到 1280→1440 启动过渡本身（过渡是否变暗/变快等未描述）。

### 5.2 文件读数（既有报告可复核，非本次新增测量）

来自 3bnd-iu（`hidpi-b3-boot-lockscreen-native-runtime-report.md`，旧构建
`FF1C397F-A255-3667-AF2B-9D17CEF8A45B`，`rbgpu-boot=2`）：

- WindowServer 启动序列：`0x0`（探测失败）→ `0x64`（100，native
  2560x1600/逻辑 1280x800，21:42:33.300）→ 约 821 ms 后 `0xc8`（200，
  1440x900，21:42:34.121），两次独立 reconfiguration。
- `RBFBFirstScaledSeq=3`、`Asked=200`、`FlipsBefore=113`、
  `FlipsDelta=0`、`FramesDelta=2`、`WritesBefore/After=0/1`、
  `RestoresBefore/After=0/0`、`ScaledWriteOk=1`、`ReadbackOk=1`、
  `Rollbacks=0`。
- 判读候选：A（`b3ApplySlot` 内部写窗口）/ B（apply 返回后至首帧 1440 flip
  前错配窗口）/ C（帧内时序），现有计数不能区分 A/B。

来自 3bnd-jb（`hidpi-b3-defer-default-runtime-report.md`，当前构建
`8942657C-6EAB-3B5D-A7FA-9BAB940EF613`，`-rbgpufb3defer` 已默认开启、
boot-args 无正 token）：

- 重启后首读：`RBFB3DeferArmed=Yes`、`RBFB3DeferPrepares=1`、
  `RBFB3DeferCommits=1`、`RBFB3DeferRestores=0`、`Aborts=0`、`Pending=0`、
  `Why=0`——即 boot 首次 1440 apply 走 deferred 路径并在首个 `amtr` 提交。
- 4 次后续切换 `Prepares` 2→3→4→5、`Commits` 2→3→3→4，
  用户目视无花屏；`RBFBAmtrFlipPitchBad=1` 出现在 1280 restore 过渡，
  切回 1440 后归零（3bnd-ix/iz 已知过渡计数）。

### 5.3 分析判读（推断，不是新增测量）

- 启动时序在两种构建下相同：WindowServer 仍先请求 native `0x64`、再请求
  1440 `0xc8`（3bnd-iu 日志/计数；3bnd-jc shutdown 后新 boot 日志也记录
  `0x64`→`0xc8` 序列）。因此用户看到“开机不再花屏”不是启动模式序列改变。
- 3bnd-iu 观察到的错配窗口是：`setDisplayMode(0xc8)` 在首帧 1440 flip 之前
  就以 `b3ApplySlot` 写入新 pitch/viewport/DSCL（`FlipsDelta=0`、
  `FramesDelta=2`，apply 期间无并发 flip，A/B 候选）。
- deferred 默认开启后（3bnd-ja/3bnd-jb），boot 首次 1440 请求只做预检
  （`Prepares=1`），几何写入在首个 `amtr` flip 时与地址同一锁窗口提交
  （`Commits=1`），旧 native 几何在等待首帧期间保持不变。这与“消除
  3bnd-iu 的 apply 先于首帧 1440 flip 的错配窗口”一致，也与用户目视
  花屏消失一致。
- 因此本报告支持：开机花屏与切换花屏**同源**（B3 几何写入与首帧错配），
  且已由 deferred B3 写修复；但证据级别仍为目视，不能定位到 A/B/C 中的
  具体子窗口，也不能给出残留概率或视觉质量量化。

### 5.4 未验证项与边界

- 仍为**仅目视确认**：缺逐帧视觉/录屏/高帧率采集，无法量化“花屏消失”
  的彻底程度或极短瞬态是否仍存在。
- 未做逐帧验证（无 apply/首帧 flip 时间戳级对比），不宣称已逐帧验证。
- `RBFBAmtrFlipPitchBad=1` 等 1280 restore 过渡计数是另一项已知现象
  （原生 1280 切回时的过渡 match 计数，见 3bnd-ix/iz、3bnd-jb），
  与开机锁屏花屏不混同，不因本报告改变。
- 既有 DMCUB 启动亮线候选（约 1 秒单条横线）为另一独立现象，本报告
  不宣称已排除或确认；用户最新目视只覆盖“开机锁屏 1280→1440 花屏”。
- 睡眠/唤醒、无 flip/pending 停滞、长时运行等未覆盖项仍按 3bnd-jb 保留。
- 缺失日志/缺失逐帧数据不当作“未发生”。

## 6. 风险与遗留

- 未闭合问题：无逐帧/录屏证据；开机与切换花屏“同源”为基于计数与机制的
  一致性判读，非直接逐帧证明。
- 回滚路径：本任务未改代码/硬件，无回滚动作；如需关闭默认 deferred，
  可加 boot-args `-rbgpunofb3defer`（或 `-rbgpustock`），无需改代码。
- 需要总指挥决定的事项：是否接受目视结论关闭“开机锁屏 1280x800 花屏”
  跟踪项；是否要求后续补逐帧/录屏作为独立阶段。

## 7. 子代理结论

- 是否达成阶段目标：是（完成开机锁屏 1280x800 花屏收尾运行时报告并落盘
  JOURNAL）。
- 是否可进入下一阶段：建议按“已由 deferred B3 写修复、目视确认”收尾；
  逐帧验证/录屏如需进行应另开阶段，本报告不宣称已做逐帧验证。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
