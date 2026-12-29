# 子代理执行报告 — 开机锁屏 native 1280x800 → 1440x900 运行时分析（3bnd-iu）

## 1. 任务与阶段

- 阶段：3bnd-iu（阶段 3 B3：用户实机开机锁屏先 1280x800（花屏一下）、再切 1440x900 的运行时分析）
- 基线提交：`3382d7c`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md`（5.3 判读表）、
  `docs/local/3bnd-hn-dmub-boot-line-proposal.md`（既有 DMCUB 启动亮线候选）
- 已安装构建：UUID `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`
  （含 `RBFBFirstScaled*` 与 `RBFBSwitch*` 只读诊断）
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、
  未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。
- 数据来源（用户实机采集，只读）：
  - `/var/tmp/rb-boot-log.txt`：该次 boot 的 `log show --last boot` 摘录，时间
    `2026-12-28 21:42:19.000` → `21:43:14.230`（boot 起始 21:42:19），文件 mtime `21:43:16`。
  - `/var/tmp/rb-before.txt`：同一 boot 登录后、首次切换前的 ioreg 快照
    （含 `rbgpu-boot = "2"`），文件 mtime `21:45:19`。即用户报告里“开机后的 1440”快照。
  - 其它 `/var/tmp/rb-*.txt`、`/var/tmp/rb-switch.log`：后续切换实验，
    仅用于核对 `RBFBSwitchSeq=3` 的连续性，**不作为开机阶段新证据**。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-boot-lockscreen-native-runtime-report.md` | 新增本次运行时分析报告（未提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-iu 条目（提交） | 否 |

未提交 `docs/local` 报告；未提交用户未提交文件 `tools/modeset.m`、
`.vscode/`、`tools/re/__pycache__/`。

## 3. 实现说明

- 做了什么：从 `rb-before.txt` 抽取 `RBFBFirstScaled*`、`RBFBPreinstall*`、
  `RBFBScaled*`、`RBFBAmtrFlipPitch*`、`RBFBCapPlanHubpPitch`、
  `RBFBSnapHubpPitch`、`RBFBMode*` 等键并整理成表；从 `rb-boot-log.txt`
  按时间序列提取首次 native 与 1440 的 `setDisplayMode`／reconfiguration
  行；对照 5.3 判读表逐项判读并记录结论边界。
- 新增/修改的 API、诊断键、默认 token：无（本任务只读分析，未改代码）。
- 明确未做：未安装/加载 kext、未改 boot-args、未重启、未选择显示模式、
  未写任何寄存器；未把缺失日志当作“未发生”；未把写成功/读回一致当作视觉正确。

## 4. 构建与静态验证

本次为既有构建产物的只读数据判读，未执行构建。

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/提交 | `git branch --show-current` / `git log --oneline -3` | `wujie14-680m`，HEAD `3382d7c` |
| 工作区 | `git status --short` | 仅既有未提交项：`M tools/modeset.m`、`?? .vscode/`、`?? tools/re/__pycache__/` |
| 数据文件 | `ls -la` / `stat` | `rb-boot-log.txt` mtime 21:43:16；`rb-before.txt` mtime 21:45:19 |
| boot 标识 | `grep 'rbgpu-boot' /var/tmp/rb-before.txt` | `"rbgpu-boot" = "2"`（第 11925 行） |
| 日志范围 | `head` / `tail` | `21:42:19.000` → `21:43:14.230`，共 15887 行 |
| 模式请求提取 | `grep 'IOFBSetDisplayModeAndDepth: Setting mode'` | 仅 3 条：`0x0`、`0x64`、`0xc8` |
| 键提取 | `grep -oE '"RBFB..." = ...' /var/tmp/rb-before.txt` | 见 5.2 表 |
| 后续切换核对 | `grep RBFBSwitchSeq /var/tmp/rb-before-from_1600_to_1440.txt` | Seq=4，`rbgpu-boot` 同为 2；确认 `rb-before.txt` 的 Seq=3 是开机后第一次 1440 记录 |

## 5. 实机/用户验证

> 5.1 为**用户实机观测/原始抓取**；5.2–5.4 为原始读数与日志原文整理；
> 5.5 起为**分析/判读**，均标注推测边界，不得当作新的实测结论。

### 5.1 用户实机观测与数据定位

- 用户报告：本次开机（`rbgpu-boot=2`）锁屏先显示 1280x800，出现一次花屏，
  随后切到 1440x900。
- 用户未提供花屏形态的进一步描述（整屏/整窗错位 vs 单条横向亮线）与精确持续时长。
- `rb-before.txt` 为同一 boot 登录后、首次切换前快照（mtime 21:45:19），
  含 `rbgpu-boot = "2"`；`rb-boot-log.txt` 覆盖 boot 起始 `21:42:19.000`
  到 `21:43:14.230`，覆盖两个模式设置时刻（见 5.3）。

### 5.2 用户实机观测：`rb-before.txt` 诊断键读数

`RBFBFirstScaled*`（首次缩放请求快照）：

| 键 | 值 |
|---|---|
| `RBFBFirstScaledValid` | 1 |
| `RBFBFirstScaledSeq` | 3 |
| `RBFBFirstScaledAsked` | 200（tier0 = 1440x900） |
| `RBFBFirstScaledRet` | 0 |
| `RBFBFirstScaledActiveBefore` | 18446744073709551615（`0xffffffff`，`NO_ACTIVE`） |
| `RBFBFirstScaledActiveAfter` | 0 |
| `RBFBFirstScaledFlipsBefore` / `After` / `Delta` | 113 / 113 / 0 |
| `RBFBFirstScaledWritesBefore` / `After` | 0 / 1 |
| `RBFBFirstScaledRestoresBefore` / `After` | 0 / 0 |
| `RBFBFirstScaledFramesBefore` / `After` / `Delta` | 3990 / 3992 / 2 |

`RBFBPreinstall*` 与 `RBFBScaled*`：

| 键 | 值 |
|---|---|
| `RBFBPreinstallDone` / `Tiers` / `Why` | Yes / 4 / 0 |
| `RBFBPreinstallWhy0/1/2/3` | 0 / 0 / 4 / 4 |
| `RBFBScaledActive` / `ActiveIdx` | Yes / 0 |
| `RBFBScaledCount` / `Diag1440` / `Id0` / `Id1` | 2 / Yes / 200 / 201 |
| `RBFBScaledWrites` / `WriteOk` / `ReadbackOk` | 1 / 1 / 1 |
| `RBFBScaledRestores` / `RestoreRetries` | 0 / 0 |
| `RBFBScaledRollbacks` / `RollbackFails` | 0 / 0 |
| `RBFBScaledWhy` / `RBFBCapWhy` | 0 / 0 |

稳态 pitch/翻转与模式计数：

| 键 | 值 |
|---|---|
| `RBFBAmtrFlipPitch` / `Exp` / `Bad` | 2880 / 2880 / 0 |
| `RBFBAmtrFlipPitchSets` | 3220 |
| `RBFBAmtrSetsSinceApply` | 3220 |
| `RBFBAmtrSets` | 3333 |
| `RBFBCapPlanHubpPitch` | 2879 |
| `RBFBSnapHubpPitch` | 2559 |
| `RBFBModeReqCalls` / `ModeSwitches` / `ModeApplies` | 3 / 1 / 2 |
| `RBFBModeCur` / `LastAsked` / `LastRet` | 100 / 200 / 0 |
| `RBFBModeList` | `1649@119809 1976@99982 2195@90007 2634@75006 3293@59995 3951@50004 4116@47999` |
| `RBFBModeCurMhz` / `ModeCurLines` | 119809 / 1649 |
| `RBFBSwitchSeq` / `Asked` | 3 / 200 |

注：`RBFBModeCur=100` 与 `RBFBScaledActive=Yes` 可并存，是因为 `ModeCur`
记录 native 模式、缩放档由 `scaledActive/ScaledActiveIdx` 单独记录。
`RBFBSwitchSeq=3` 与 `RBFBFirstScaledSeq=3` 相同，说明快照时没有后续
`setDisplayMode` 覆盖首次记录。

### 5.3 用户实机观测：`rb-boot-log.txt` 启动/锁屏时间线

日志范围 `2026-12-28 21:42:19.000` → `21:43:14.230`。与显示模式相关的全部
`IOFBSetDisplayModeAndDepth` / reconfiguration 行按时间顺序如下：

| 时间 | 事件（日志原文要点） | 行号 |
|---|---|---|
| 21:42:19.000 | 日志首行（boot 起始） | 1 |
| 21:42:27.897 | `loginwindow` 启动：`Login Window Application Started` | 2019 |
| 21:42:32.207 | `Setting mode 0x0 ... displayID: 0x0 fbRegID: 0x1000004ee`；随后 `Failed to obtain mode info from IOFBGetDisplayModeInformation()` | 4269–4271 |
| 21:42:33.300 | `Setting mode 0x64 ...`；`Mode has dimensions 2560x1600`（native 100，逻辑 1280x800）；`display_change_handler` event=1 131376 ns、event=2 85209 ns | 4795–4801 |
| 21:42:33.356–33.407 | `Reconfiguration started` → `CGXDisplaysWillReconfigure` → `CGXDisplaysDidReconfigure` → `Reconfiguration finished`（第 1 次重配置） | 4823–4836 |
| 21:42:33.770–33.771 | `loginwindow` `-[LoginTransition _performLoginTransition]` enter，`calling CGSInitializeGamma`；随即第 2 次 `Reconfiguration started` / `CGXDisplaysWillReconfigure` | 6126–6133 |
| 21:42:34.121 | `Setting mode 0xc8 ...`；`Mode has dimensions 2880x1800`（200，逻辑 1440x900）；`display_change_handler` event=1 106811645 ns（34.121→34.228）、event=2 167083 ns（34.242→34.243） | 6205–6216 |
| 21:42:34.270 | `CGXDisplaysDidReconfigure` | 6217 |
| 21:42:34.299 | `Reconfiguration finished`（第 2 次重配置） | 6250 |
| 21:43:14.230 | 日志末行 | 15887 |

补充：

- 全日志仅 3 条 `Setting mode`：`0x0`、`0x64`、`0xc8`。`0x64`（100）与
  `0xc8`（200）之间的请求间隔约 821 ms；两者分别落在两次独立的
  `Reconfiguration started/finished` 周期内。
- `0x0` 行（displayID 0x0）带 `Failed to obtain mode info`，属于 WindowServer
  初始化阶段的探测/失败路径；日志没有后续额外的 `Setting mode` 行。
- `rb-boot-log.txt` 中无 `DMCUB` / `PSR` / 像素错误类行，也无
  `RBAMDFramebuffer` / `RBFB*` 行（该构建诊断通过 `setProperty` 发布，不写 IOLog）。
  缺失不等于未发生；视觉花屏本身不产生统一日志。

### 5.4 用户实机观测：与后续切换实验的边界核对

- `rb-before.txt` 的 `RBFBSwitchSeq=3`、`SwitchAsked=200` 对应本次开机首次 1440
  请求；同一 boot 的后续快照 `rb-before-from_1600_to_1440.txt` 记录
  `RBFBSwitchSeq=4`（`rbgpu-boot` 同为 2），证明 Seq=3 是开机首次缩放记录，
  后续文件是 21:48 之后的切换实验，不能作为开机阶段的新证据。
- 后续 4 次切换（Seq 4–7）的 `FlipsDelta=0`、`FramesDelta=4/4/2/2` 等结论见
  `docs/local/hidpi-b3-switch-glitch-runtime-report.md`，本报告不复用为开机证据。

### 5.5 判读（分析，非新实测）

对照 `docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md` 5.3 表：

| 读数/观察 | 判读 |
|---|---|
| `RBFBPreinstallDone=Yes`、`Tiers=4`、`Why0/1=0`、`Why2/3=4` | 启动早期 `b3Preinstall()` 已建立 1440/1600 槽位；只证明模式表存在，不证明发生过切换 |
| `RBFBFirstScaledValid=1`、`Asked=200`、`ActiveBefore=0xffffffff`、`ActiveAfter=0` | 本次 boot 第一次缩放请求即 1440；请求前没有缩放档 active（native 起点） |
| `RBFBFirstScaledSeq=3` | 首次缩放请求是第 3 次 `setDisplayMode` 调用，之前已有 2 次非缩放请求；与日志的 `0x0`（失败探测）、`0x64`（native 100）两次请求对齐，首次缩放的 `0xc8` 即第 3 次。`ModeReqCalls=3` 表明快照前没有更多请求 |
| `RBFBFirstScaledFlipsBefore=113`（>0） | 首次 1440 请求之前已有 113 次 amtr flip 编程，支持“native 锁屏已经上屏/翻页后，WindowServer 再请求 1440”。`RBFBAmtrSets=3333 = 113 + 3220`，与 `SetsSinceApply=3220` 交叉一致；但该计数是 flip 编程次数，不证明每一帧视觉正确 |
| `RBFBFirstScaledFlipsDelta=0` | 首次 apply 期间没有新的 amtr flip 到来；削弱“apply 写窗口与翻页并发”候选 |
| `RBFBFirstScaledFramesDelta=2` | 首次缩放请求阻塞跨 2 个 OTG 帧；按本快照 native 119.809 Hz（`RBFBModeCurMhz=119809`）约 16.7 ms。`FlipsDelta=0` 且 `FramesDelta>0`，支持 apply 内部/返回后至首帧 1440 flip 前扫描错配候选（见下） |
| `FirstScaledRet=0`、`WritesBefore=0 → After=1`、`RestoresBefore=0 → After=0` | 首次 1440 apply 成功一次，无 rollback；`ActiveAfter=0` 表示已切到 tier0（1440） |
| `ScaledWrites=1`、`WriteOk=1`、`ReadbackOk=1`、`Rollbacks=0`、`RollbackFails=0`、`ScaledWhy=0`、`CapWhy=0` | 写与读回一致、无回滚；同时段日志 `display_change_handler` event=1 约 106.8 ms（34.121→34.228），明显长于 2 帧等待，包含用户态/内核重配置开销，不能用它反推 apply 内部时长 |
| 稳态 `ScaledActive=Yes`、`ActiveIdx=0`、`AmtrFlipPitch=2880/2880`、`Bad=0`、`CapPlanHubpPitch=2879`、`SetsSinceApply=3220` | 1440 稳态 pitch/合同保持；这是快照时刻（21:45:19，约 boot 后 3 分钟）的状态，不能证明首次切换瞬间的视觉正确性 |

**花屏窗口判读（A/B/C）：**

- 日志时间线支持：WindowServer 先把显示设置为 native `0x64`（33.300），
  完成第 1 次 reconfiguration（33.356–33.407）后，登录转场在 33.770 开始，
  随后在第 2 次 reconfiguration 中请求 1440 `0xc8`（34.121）。
- `FlipsDelta=0` 说明 `b3ApplySlot` 执行期间没有 amtr flip 并发，故
  “apply 写窗口与翻页并发”证据不足。
- `FlipsDelta=0` + `FramesDelta=2` 支持两类窗口：
  - **A**：`b3ApplySlot` 内部（无 blanking、写 HUBP/DPP 时 OTG 仍在扫描旧 native surface）；
  - **B**：apply 返回后到 WindowServer 提交首帧 1440 flip 之前的扫描错配窗口。
- 现有计数不能区分 A 与 B；也不能排除帧内原子性/时序类窗口 **C**。
  用户目击“先 1280 后花屏再 1440”与 33.300→34.121 的时间关系一致，但
  数据没有逐帧视觉或 flip 时间戳，不能把花屏精确定位到 A、B 或 C 之一。
  首次 native 设置（`0x64`，33.300–33.407）本身在驱动侧是 `modeCur==100`
  的无写 no-op（`ModeSwitches=1` 仅来自随后 1440 apply），但 WindowServer 的
  重配置行存在，不能排除其呈现阶段的影响。

**是否为既有 DMCUB 启动亮线：**

- `docs/local/3bnd-hn-dmub-boot-line-proposal.md` 记录的 DMCUB 横向亮线发生在
  Apple logo/进度条阶段约 1 秒，WindowServer 接管后消失；而本次用户报告的
  “锁屏先 1280x800（花屏一下）再切 1440x900”位于 boot 后约 14 秒、
  WindowServer/loginwindow 启动后的锁屏/登录转场窗口（33.3–34.3 秒），
  时间位置与 DMCUB 启动亮线不符。
- `rb-boot-log.txt` 无 DMCUB 相关日志，且现有抓取没有任何视觉形态描述，
  因此**现有证据不支持**把本次花屏归因为 DMCUB 启动亮线；但也不能仅凭
  缺失日志排除“用户看到的其实是单条横线”（若用户补充为约 1 秒单条横向亮线，
  则按 5.3 表应转入既有 DMCUB 候选）。需要用户补充花屏形态后再定性。

### 5.6 结论边界

- **已由实机读数/日志确认**：
  1. 本次 boot（`rbgpu-boot=2`）首次缩放请求为 1440（`Asked=200`），
     是第 3 次 `setDisplayMode`；此前已有 native `0x64`（100）请求；
  2. 首次 1440 请求之前已有 113 次 amtr flip，支持 native 锁屏画面已经
     上屏/翻页；
  3. apply 一次成功、无回滚、无期间并发 flip，跨 2 个 OTG 帧；
  4. 日志时间线明确给出 native `0x64`（33.300）→ 1440 `0xc8`（34.121）
     的顺序，以及两次独立 reconfiguration；
  5. 快照时刻 1440 稳态 pitch 合同正确（2880/2880、pitch=2879、Bad=0）。
- **未被现有数据证明**：
  1. 花屏精确落在 A apply 内部 / B apply 返回至首帧 1440 flip 前 / C 帧内时序；
  2. 花屏为 DMCUB 启动亮线（时间位置不支持，但缺视觉形态）；
  3. 首帧 1440 及此前 native 帧的逐帧视觉正确性；
  4. 缺失日志不能解释为“没有发生”。

### 5.7 最小下一步建议（只读、不改硬件）

1. 用户补充花屏形态与时刻（只读问答即可）：整屏/整窗错位还是单条横向亮线；
   发生在 1280 锁屏出现时、切到 1440 瞬间还是之后；持续约多久。
2. 若需进一步定位，保持现有只读采集方式补一次覆盖 boot 全程的
   `log show --last boot` 与切换前后 ioreg；无需改 kext/boot-args。
3. 逐帧级只读诊断（如记录 apply 返回后首个 1440 flip 的时间戳/帧号）涉及
   新增代码与重新构建，需总指挥单独评审后再开阶段；本阶段不实施。
4. 若接受为 cosmetic 且无功能回归，可记录为已知启动瞬态；不需要硬件写回滚。

## 6. 风险与遗留

- 未闭合问题：花屏 A/B/C 窗口不能区分；DMCUB 候选缺视觉形态；快照为 boot 后
  约 3 分钟，未捕获 1440 首帧瞬间的逐帧状态。
- 回滚路径：本任务未改代码/硬件，无回滚动作；若后续新增逐帧诊断，按提交回退。
- 需要总指挥决定的事项：是否开启逐帧只读诊断的新阶段；是否将本现象按
  cosmetic 关闭或继续追踪。

## 7. 子代理结论

- 是否达成阶段目标：是（完成用户实机开机锁屏 native→1440 数据的只读运行时分析、
  时间线对齐与判读边界）。
- 是否可进入下一阶段：待总指挥评审；本报告不宣称已定位花屏窗口或已排除 DMCUB。
- 子代理签名/日期：Particle-1，2026-12-28
