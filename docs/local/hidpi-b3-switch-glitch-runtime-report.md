# 子代理执行报告 — 切换分辨率瞬态花屏实机数据运行时分析（3bnd-is）

## 1. 任务与阶段

- 阶段：3bnd-is（阶段 3 B3 切换分辨率瞬态花屏：用户实机采集数据运行时分析）
- 基线提交：`62cdda3`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/hidpi-b3-switch-glitch-diagnosis-report.md`
  （3bnd-ip 静态诊断与只读诊断键）、`docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md`
  （3bnd-ir 首次缩放快照）、`docs/local/README.md`
- 已安装构建：UUID `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`
  （含 `RBFBSwitch*` / `RBFBFirstScaled*` 只读诊断）。
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、
  未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。
- 数据来源：用户实机采集的 `/var/tmp/` 文件（只读）：
  `rb-before.txt`、`rb-after10.txt`、`rb-before-from_1600_to_1440.txt`、
  `rb-after10-from_1600_to_1440.txt`、`rb-before-from_1440_to_1280.txt`、
  `rb-after10-from_1440_to_1280.txt`、`rb-before-from_1280_to_1440.txt`、
  `rb-after10-from_1280_to_1440.txt`、`rb-switch.log`。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-glitch-runtime-report.md` | 新增本次运行时分析报告（未提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-is 条目 | 否 |

未提交 `docs/local` 报告；未提交用户未提交文件 `tools/modeset.m`、
`.vscode/`、`tools/re/__pycache__/`。

## 3. 实现说明

- 做了什么：从 8 个 ioreg 快照抽取 `RBFBSwitch*`、`RBFBMode*`、`RBFBScaled*`、
  `RBFBAmtrFlipPitch*`、`RBFBCapPlanHubpPitch`、`RBFBSnapHubpPitch`、
  `RBFBAmtrSetsSinceApply` 等键，按 4 次切换的时间序核对；解析
  `rb-switch.log` 中最后一次切换（1280→1440）时间窗口的 WindowServer /
  CoreDisplay / kernel 行。
- 新增/修改的 API、诊断键、默认 token：无（本任务只读分析，未改代码）。
- 明确未做：未安装/加载 kext、未改 boot-args、未重启、未选择显示模式、
  未写任何寄存器；未把缺失日志当作“未发生”；未把写成功/读回一致当作视觉正确。

## 4. 构建与静态验证

本次为既有构建产物的只读数据判读，未执行构建。

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/提交 | `git branch --show-current` / `git log --oneline -3` | `wujie14-680m`，HEAD `62cdda3` |
| 工作区 | `git status --short` | 仅既有未提交项：`M tools/modeset.m`、`?? .vscode/`、`?? tools/re/__pycache__/` |
| 数据文件 | `ls -la /var/tmp/rb-*.txt /var/tmp/rb-switch.log` | 8 个 ioreg 快照 + 1 个日志窗口，均为用户 21:45–21:53 采集 |
| 键提取 | `grep -oE '"RBFB..." = ...'` 逐文件 | 见 5.1 表 |
| 日志覆盖 | `head`/`tail`/`grep` `rb-switch.log` | 21:53:19.497 → 21:53:34.400，覆盖最后一次切换 21:53:33.661–21:53:34.258 |

## 5. 实机/用户验证

> 下列 5.1 为**用户实机观测（原始读数/日志原文）**；5.2–5.4 为**分析/判读**，
> 均标注推测边界，不得当作新的实测结论。

### 5.1 用户实机观测：4 次切换的 `RBFBSwitch*` 记录

时间顺序（文件 mtime 为 21:45–21:53）。每行“前”快照保存的是上一次切换的记录，
“后”快照（切换后 10 秒）保存的是本次切换的记录：

| # | 切换 | 文件（前 / 后） | Seq | Asked | Ret | ActiveBefore→After | Writes 前→后 (Δ) | Restores 前→后 (Δ) | Flips 前→后 (Δ) | Frames 前→后 (Δ) |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 1440→1600 | `rb-before.txt` / `rb-after10.txt` | 4 | 201 | 0 | 0 → 1 | 1→2 (1) | 0→1 (1) | 3345→3345 (0) | 26848→26852 (4) |
| 2 | 1600→1440 | `rb-before-from_1600_to_1440.txt` / `rb-after10-from_1600_to_1440.txt` | 5 | 200 | 0 | 1 → 0 | 2→3 (1) | 1→2 (1) | 3926→3926 (0) | 55410→55414 (4) |
| 3 | 1440→1280 | `rb-before-from_1440_to_1280.txt` / `rb-after10-from_1440_to_1280.txt` | 6 | 100 | 0 | 0 → 4294967295 (`NO_ACTIVE`) | 3→3 (0) | 2→3 (1) | 3966→3966 (0) | 70588→70590 (2) |
| 4 | 1280→1440 | `rb-before-from_1280_to_1440.txt` / `rb-after10-from_1280_to_1440.txt` | 7 | 200 | 0 | 4294967295 (`NO_ACTIVE`) → 0 | 3→4 (1) | 3→3 (0) | 4021→4021 (0) | 83054→83056 (2) |

`rb-before.txt` 开头记录的是本次开机后第一次进入 1440 的切换：
`RBFBSwitchSeq=3`、`Asked=200`、`Ret=0`、`ActiveBefore=4294967295`、
`ActiveAfter=0`、`Writes 0→1`、`Restores 0→0`、`Flips 113→113 (Δ0)`、
`Frames 3990→3992 (Δ2)`。

### 5.2 用户实机观测：切换后 10 秒稳态 pitch / 计数

| 项 | 1440 稳态（`rb-before.txt` / 1600→1440 后 / 1280→1440 后） | 1600 稳态（`rb-after10.txt`） | 1280 稳态（`rb-after10-from_1440_to_1280.txt`） |
|---|---|---|---|
| `RBFBAmtrFlipPitch` / `Exp` / `Bad` | 2880 / 2880 / 0 | 3200 / 3200 / 0 | 2560 / 2560 / 0 |
| `RBFBCapPlanHubpPitch` | 2879 | 3199 | 2879（原生切换未刷新，沿用上次缩放 apply 值） |
| `RBFBSnapHubpPitch` | 2559 | 2559 | 2559 |
| `RBFBAmtrSetsSinceApply` | 3220 / 20 / 19 | 21 | 69（未因原生 restore 清零，等于自 Seq=5 apply 后的计数） |
| `RBFBAmtrSets` | 3333 / 3946 / 4040 | 3366 | 3995 |
| `RBFBScaledActive` / `ActiveIdx` | Yes / 0 | Yes / 1 | No / 0 |
| `RBFBScaledWrites` / `WriteOk` / `ReadbackOk` | 1/1/1、3/3/3、4/4/4 | 2/2/2 | 3/3/3 |
| `RBFBScaledRestores` / `Rollbacks` / `RollbackFails` / `RestoreRetries` | 0/0/0/0、2/0/0/0、3/0/0/0 | 1/0/0/0 | 3/0/0/0 |
| `RBFBScaledWhy` / `RBFBCapWhy` | 0 / 0 | 0 / 0 | 0 / 0 |
| `RBFBModeReqCalls` / `ModeSwitches` | 3/1、5/3、7/4 | 4/2 | 6/3 |
| `RBFBModeLastAsked` / `LastRet` | 200 / 0 | 201 / 0 | 100 / 0 |
| `RBFBModeApplies` | 2、2、3 | 2 | 3 |

### 5.3 用户实机观测：`rb-switch.log`（仅最后一次 1280→1440）

日志窗口：`2026-12-28 21:53:19.497` → `21:53:34.400`（约 15 秒），
末条在切换完成后 0.14 秒截断。与最后一次切换相关的原文行：

```
21:53:33.616 WindowServer[207:3cd] [com.apple.BackBoard:EventDelivery] destinations for Keyboard event: (<keyboardFocus; DisplaysExt.1449; token: 89>)
21:53:33.661 E  WindowServer[207:3cd] [com.apple.CoreDisplay:default] [ERROR] - Reconfiguration started
21:53:33.663 Df WindowServer[207:3cd] [com.apple.CoreDisplay:default] [WARN] - CGXDisplaysWillReconfigure: Posting kCGSDisplayWillReconfigure
21:53:33.977 Df WindowServer[207:3cd] [com.apple.CoreDisplay:default] [WARN] - IOFBSetDisplayModeAndDepth: Setting mode 0xc8 with depth 0x0 on displayID: 0x7942bc80 fbRegID: 0x1000004ee
21:53:33.977 Df WindowServer[207:3cd] [com.apple.CoreDisplay:default] [WARN] - IOFBSetDisplayModeAndDepth: IOService:/AppleACPIPlatformExpert/PCI0@0/AppleACPIPCI/GP17@8,1/IOPP/VGA@0-9e5-af2-dc524a1094292844
21:53:33.977 Df WindowServer[207:3cd] [com.apple.CoreDisplay:default] [WARN] - IOFBSetDisplayModeAndDepth: Mode has dimensions 2880x1800
21:53:33.977 F  kernel[0:3cd] (IOAcceleratorFamily2) IOReturn IOAccelDisplayPipe::display_change_handler(...) event = <1> at <677769957164>
21:53:34.087 F  kernel[0:3cd] (IOAcceleratorFamily2) IOReturn IOAccelDisplayPipe::display_change_handler(...) completed at <677879583114> taking <109625950> ns
21:53:34.099 F  kernel[0:3cd] (IOAcceleratorFamily2) IOReturn IOAccelDisplayPipe::display_change_handler(...) event = <2> at <677891274358>
21:53:34.099 F  kernel[0:3cd] (IOAcceleratorFamily2) IOReturn IOAccelDisplayPipe::display_change_handler(...) completed at <677891385065> taking <110707> ns
21:53:34.133 Df WindowServer[207:3cd] [com.apple.CoreDisplay:default] [WARN] - CGXDisplaysDidReconfigure: Posting kCGSDisplayDidReconfigure
21:53:34.258 E  WindowServer[207:3cd] [com.apple.CoreDisplay:default] [ERROR] - Reconfiguration finished
```

日志窗口覆盖情况：

- **覆盖到切换瞬间**：模式设置 `mode 0xc8`（= 200，1440 档，尺寸 2880x1800）
  在窗口结束前约 0.42 秒出现，`Reconfiguration finished` 距窗口末尾 0.14 秒。
  可确认本次日志覆盖了第 4 次切换（1280→1440）。
- 仅覆盖第 4 次切换；前 3 次切换的同名日志按用户说明已被覆盖，**没有数据**，
  不能据此推断前 3 次切换无日志/无事件。
- 窗口内 `RBAMDFramebuffer` / `RBFB*` 关键字命中数为 0：该构建诊断经
  `setProperty`/ioreg 发布而非 IOLog，日志中不出现属预期，不能解读为驱动未执行。
- 窗口内没有显式的 flip / fence / HUBP / DSCL 行，无法从日志直接读 flip 时序；
  不能把“日志中未见”写成“未发生”。
- 时间关系（日志原文时间戳）：键盘事件 33.616 → `Reconfiguration started`
  33.661 → 驱动 `IOFBSetDisplayModeAndDepth` 33.977 → `display_change_handler
  event=1` 完成 34.087（109.6 ms）→ event=2 完成 34.099（0.11 ms）→
  `Reconfiguration finished` 34.258。注意 `display_change_handler` 的 109.6 ms
  与驱动内部 `RBFBSwitchFramesDelta=2` 的范围不同，本数据不能解释二者差异。

### 5.4 分析/判读（基于上述读数，非新的实测结论）

1. **写/读回/稳态全部正确**：4 次切换 `RBFBSwitchRet` 均为 0，无 rollback、
   无 restore retry，`RBFBScaledWhy`/`RBFBCapWhy` 均为 0；稳态
   `RBFBAmtrFlipPitch*` 与档位合同一致（1440: 2880/2880、1600: 3200/3200、
   1280: 2560/2560），`RBFBAmtrFlipPitchBad` 全为 0。瞬态花屏不是稳态失败，
   不能以“写成功/读回一致”否定花屏。
2. **`RBFBSwitchFlipsDelta` 在 4 次切换中全部为 0**：在全部 4 次
   `setDisplayMode` 调用期间（含 restore 与 apply 的内部窗口）没有任何 `amtr`
   flip 到来。这直接**不支持**“restore/apply 期间与 flip 并发”的窗口假设。
3. **`RBFBSwitchFramesDelta` 与锁循环次数一致**：缩放↔缩放（RestoreΔ=1 且
   WriteΔ=1）时为 4 帧（Seq 4、5），仅 restore（1440→1280）或仅 apply
   （1280→1440）时为 2 帧（Seq 6、7）。按 `RBFBModeBaseMhz=119809`、
   `RBFBModeCurLines=1649` 推算帧率约 72.66 Hz（**由键值推导**），2 帧≈27.5 ms、
   4 帧≈55.0 ms。即每次切换期间显示扫描在“无新 flip”的状态下跨过了 2–4 个
   OTG 帧，期间 HUBP pitch/viewport 与 DSCL 已被改写。
4. **支持哪个候选窗口**：
   - 候选 A（`b3RestoreNative` 与 `b3ApplySlot` 两次锁循环之间）在 Seq 4/5/6
     确实发生（RestoresΔ=1），且期间无 flip；
   - 候选 B（apply 返回后到首帧新档 flip 之间）在**全部 4 次切换**都存在：
     `FlipsDelta=0` + `FramesDelta>0`，首帧新档 flip 必然发生在 `setDisplayMode`
     返回之后，此时新 pitch/viewport 已生效而扫描面仍是旧档 surface。Seq 7
     （1280→1440，RestoresΔ=0，无 A 窗口）只剩 B（或 C 的内部时序）可解释；
     但用户未提供逐次切换的视觉记录，**不能断定 Seq 7 当时是否出现花屏**；
   - 候选 C（apply 内部 OTG 帧内写入生效）无法用现有累计计数排除：锁内写入
     跨过 2–4 帧与 C 相容；要区分 B 与 C 需要帧级/flip 级采样，当前数据不足。
   - 综合：数据**最一致**的是“新档 pitch/viewport 生效后、首帧新档 flip 到来
     前的 1–4 帧”窗口（B），并叠加 Seq 4/5/6 的 restore 中间态（A）；并不支持
     “切换期间有 flip 并发”。这是判读，不是对视觉花屏像素内容/时长的实测。
5. **日志判读**：最后一次 1280→1440 的 `display_change_handler event=1`
   （约 109.6 ms）明显长于驱动内部记录的 2 帧（约 27.5 ms，推导值），
   期间 WindowServer 处于 `Reconfiguration` 窗口（33.661–34.258）。日志只
   证明“模式切换在 0.6 秒窗口内完成”，没有提供 flip/首帧时间证据，不能据此
   在 A/B/C 之间进一步定位。

## 6. 风险与遗留

- **未闭合问题**：
  1. 缺少每次切换的视觉确认（4 次是否都出现花屏、持续约几帧）：现有数据只
     证明 4 次切换均 `FlipsDelta=0`、`FramesDelta=2–4`、稳态正确，不能证明
     花屏具体出现在 A/B/C 哪个子窗口；
  2. `RBFBCapPlanHubpPitch` 在原生档保持 2879（上次缩放 apply 的陈旧值），
     判读原生稳态时不能使用该键，应改用 `RBFBAmtrFlipPitch` = 2560；
  3. `RBFBAmtrSetsSinceApply` 不会因原生 restore 清零（1440→1280 后显示 69），
     判读时需按“自上次缩放 apply 后”理解；
  4. 日志仅覆盖最后一次切换，且无 flip/fence 行；前 3 次切换无可用的
     WindowServer/CoreDisplay 日志（**缺失，不是“无事件”**）；
  5. 无法判定 OTG master update lock 是否把 HUBP/DSCL 写入原子提交到下一帧
     （候选 C 仍未排除）。
- **回滚路径**：本次只读分析与文档，无需回滚；未修改构建或运行状态。
- **需要总指挥决定的事项**：
  1. 是否要求用户补充“每次切换是否花屏”的逐次视觉记录（只读、无成本），
     以确认 Seq 7（无 restore）是否同样花屏；
  2. 是否批准下一步新增**只读**帧级诊断（例如在 restore 返回、apply 返回、
     首帧新档 flip 时记录 OTG 帧计数/`amtr` 序号）——涉及改源码，需单独阶段；
  3. 是否在后续阶段考虑合并 restore+apply 为单锁周期或写前 vblank 对齐
     （涉及硬件时序，需单独评审）；本次不建议在证据不足时改硬件路径；
  4. 是否将 `RBFBSwitch*` / `RBFBSnapHubpPitch` 作为长期诊断键保留。
- **最小下一步建议（先不改硬件）**：保留现有构建与采集方式，让用户补充
  逐次切换的视觉记录；若需新日志，改用 `/usr/bin/log show --last boot`
  一次覆盖全部 4 次切换（只读），避免同名日志被覆盖。

## 7. 子代理结论

- 是否达成阶段目标：是。完成 4 次切换（1440→1600、1600→1440、1440→1280、
  1280→1440）的键值整理与稳态核对，`rb-switch.log` 覆盖最后一次切换的分析，
  并给出候选窗口判读与只读下一步建议。
- 是否可进入下一阶段：取决于总指挥审阅与用户补充视觉/日志证据；在逐次视觉
  记录与帧级证据到位前，不对花屏机制下定论，不建议做硬件改动。
- 子代理签名/日期：Particle-1（子代理），2026-12-28
