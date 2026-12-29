# 子代理执行报告 — 3bnd-ix：deferred B3 逐次切换快照只读分析

## 1. 任务与阶段

- 阶段：3bnd-ix（阶段 3 B3：`-rbgpufb3defer` 逐次切换快照复核，补充/修正 3bnd-iw 的“无逐次快照”边界）
- 基线提交：`60a5a92`
- 分支：`wujie14-680m`
- 对应方案/实现文档：
  `docs/local/hidpi-b3-switch-fade-fix-report.md`（3bnd-iv 原型）；
  对照报告：`docs/local/hidpi-b3-switch-defer-runtime-report.md`（3bnd-iw）
- 已安装运行态（用户提供，本次未重新确认/重启）：UUID
  `5C1A480E-86EA-3D64-BAA4-16D063CD4185`，boot-args 含
  `-rbgpufb3defer`，未重启。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-defer-snapshots-report.md` | 新增本快照分析报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 `## 3bnd-ix (2026-12-29): ...` 条目 | 否 |

- 本次仅做只读分析与文档，**未改动**任何源码、测试、构建产物或硬件状态；
  未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main；
  未改动 `docs/local/README.md`。
- 未提交用户未提交文件：`tools/modeset.m`、`.vscode/`、
  `tools/re/__pycache__/`。
- 本报告不提交（`docs/local/` 报告按约定留在本地）。

## 3. 实现说明（快照核对与分析）

### 3.1 快照清单与时间顺序（只读 `ls -lT /tmp/rb-defer-*.txt`）

8 个文件全部存在。文件名序号顺序与 mtime 顺序一致，无倒序/交叉：

| 序 | 文件 | mtime（本地） | 角色（文件内容 + 用户说明） |
|---|---|---|---|
| 基线 | `/tmp/rb-defer-before-1.txt` | 13:17:25 | 1440 基线（开机 1440 apply 之后） |
| 切换 1 | `/tmp/rb-defer-after-1.txt` | 13:20:14 | 切到 1600 后 |
| 稳态 | `/tmp/rb-defer-before-2.txt` | 13:21:27 | 1600 稳态（切换 2 前） |
| 切换 2 | `/tmp/rb-defer-after-2.txt` | 13:22:13 | 切到 1440 后 |
| 稳态 | `/tmp/rb-defer-before-3.txt` | 13:22:46 | 1440 稳态（切换 3 前） |
| 切换 3 | `/tmp/rb-defer-after-3.txt` | 13:23:19 | 切到 1280 后 |
| 稳态 | `/tmp/rb-defer-before-4.txt` | 13:23:34 | 1280 稳态（切换 4 前） |
| 切换 4 | `/tmp/rb-defer-after-4.txt` | 13:24:07 | 切到 1440 后（最终态） |

时间差：切换 1 后到 1600 稳态约 73 s；切换 2 后 1440 稳态约 33 s；切换 3
后 1280 稳态约 15 s；最终 1440 读数距切换 4 约 48 s（文件 mtime 差，非内核
时间戳，仅作量级参考）。

### 3.2 逐次关键读数（从 8 个文件提取，均为文件内实测键值）

`RBFB3Defer*` 与 `RBFBAmtr*` / `RBFBMode*` / Hubp 键：

| 文件 | ModeLastAsked | Defer P/C/R/A | Pending/Why | FlipPitch / Exp / Bad | FlipPitchSets = SetsSinceApply | CapPlanHubpPitch | SnapHubpPitch | ModeSwitches / ReqCalls | ModeCur / LastRet |
|---|---|---|---|---|---|---|---|---|---|
| before-1 | 200 | 1 / 1 / 0 / 0 | 0 / 0 | 2880 / 2880 / 0 | 6373 | 0 | 2559 | 1 / 3 | 100 / 0 |
| after-1 | 201 | 2 / 2 / 0 / 0 | 0 / 0 | 3200 / 3200 / 0 | 669 | 2879 | 2559 | 2 / 4 | 100 / 0 |
| before-2 | 201 | 2 / 2 / 0 / 0 | 0 / 0 | 3200 / 3200 / 0 | 1094 | 2879 | 2559 | 2 / 4 | 100 / 0 |
| after-2 | 200 | 3 / 3 / 0 / 0 | 0 / 0 | 2880 / 2880 / 0 | 268 | 3199 | 2559 | 3 / 5 | 100 / 0 |
| before-3 | 200 | 3 / 3 / 0 / 0 | 0 / 0 | 2880 / 2880 / 0 | 373 | 3199 | 2559 | 3 / 5 | 100 / 0 |
| after-3 | 100 | 4 / 3 / 1 / 0 | 0 / 0 | 2560 / 2560 / **1** | 615 | 3199 | 2559 | 4 / 6 | 100 / 0 |
| before-4 | 100 | 4 / 3 / 1 / 0 | 0 / 0 | 2560 / 2560 / **1** | 679 | 3199 | 2559 | 4 / 6 | 100 / 0 |
| after-4 | 200 | 5 / 4 / 1 / 0 | 0 / 0 | 2880 / 2880 / 0 | 94 | 2879 | 2559 | 5 / 7 | 100 / 0 |

- `RBFB3DeferArmed=Yes`、`RBFB3DeferSlot=0` 在 8 个文件中恒定；`Pending=0`、
  `Aborts=0`、`Why=0` 全程未出现非零。
- `RBFBAmtrApplyMarked=Yes` 在 8 个文件中均为 `Yes`。
- `RBFBModeCur` 恒为 100（scaled 档位不改变 `modeCur`，与 3bnd-iw 一致）；
  `ModeLastAsked` 序列 200→201→200→100→200 与切换目标（1440/1600/1440/
  1280/1440）一致。

`RBFBScaled*`（发布值，注意为陈旧发布，见 3.5）与 `RBFBSwitch*`：

| 文件 | Scaled Active / ActiveIdx | Writes / WriteOk / ReadbackOk / Restores | ScaledWhy | Switch Seq / Asked | ActiveBefore / After | WritesBefore / After | RestoresBefore / After | FlipsBefore / After | FramesBefore / After |
|---|---|---|---|---|---|---|---|---|---|
| before-1 | No / 0 | 0 / 0 / 0 / 0 | 0 | 3 / 200 | SENT / SENT | 0 / 0 | 0 / 0 | 110 / 110 | 3325 / 3325 |
| after-1 | Yes / 0 | 1 / 1 / 1 / 0 | 0 | 4 / 201 | 0 / 0 | 1 / 1 | 0 / 0 | 9474 / 9474 | 44720 / 44720 |
| before-2 | Yes / 0 | 1 / 1 / 1 / 0 | 0 | 4 / 201 | 0 / 0 | 1 / 1 | 0 / 0 | 9474 / 9474 | 44720 / 44720 |
| after-2 | Yes / 1 | 2 / 2 / 2 / 0 | 0 | 5 / 200 | 1 / 1 | 2 / 2 | 0 / 0 | 10722 / 10722 | 61191 / 61191 |
| before-3 | Yes / 1 | 2 / 2 / 2 / 0 | 0 | 5 / 200 | 1 / 1 | 2 / 2 | 0 / 0 | 10722 / 10722 | 61191 / 61191 |
| after-3 | Yes / 1 | 2 / 2 / 2 / 0 | 0 | 6 / 100 | 0 / 0 | 3 / 3 | 0 / 0 | 11183 / 11183 | 70718 / 70718 |
| before-4 | Yes / 1 | 2 / 2 / 2 / 0 | 0 | 6 / 100 | 0 / 0 | 3 / 3 | 0 / 0 | 11183 / 11183 | 70718 / 70718 |
| after-4 | No / 0 | 3 / 3 / 3 / 1 | 0 | 7 / 200 | SENT / SENT | 3 / 3 | 1 / 1 | 11498 / 11498 | 76191 / 76191 |

- `SENT` = `18446744073709551615`（32 位 `0xffffffff` NO_ACTIVE 哨兵的 64 位
  显示，与 3bnd-iw 相同）。
- 所有快照 `FlipsBefore == FlipsAfter`、`FramesBefore == FramesAfter`、
  `FlipsDelta=0`、`FramesDelta=0`、`SwitchRet=0`：延迟提交不在
  `setDisplayMode` 同步窗口内，符合 3bnd-iw 判断。
- `ActiveBefore/After=0` 在 after-1/2/3 表示 slot 0（或 1600 切换前的 slot 1
  对应 1），不是 NO_ACTIVE；`RBFBSwitchActive*` 为切换开始/结束时刻的
  in-memory 状态，早于本次延迟提交。

### 3.3 每次切换后的稳态核对

| 目标稳态 | 快照 | FlipPitch / Exp | FlipPitchBad | 判读 |
|---|---|---|---|---|
| 1600 | after-1 → before-2 | 3200 / 3200 | 0（Sets 669→1094，Bad 未增长） | 与 1600 合同一致 |
| 1440 | after-2 → before-3 | 2880 / 2880 | 0（Sets 268→373，Bad 未增长） | 与 1440 合同一致 |
| 1280 | after-3 → before-4 | 2560 / 2560 | **1**（Sets 615→679，Bad 未增长） | 稳态 pitch 一致；但存在 1 次失配计数（见下） |
| 1440（最终） | after-4 | 2880 / 2880 | 0（Sets 94，刚 apply 重置） | 与 1440 合同一致 |

**修正任务预设/3bnd-iw 隐含假设**：1280 稳态不是 `Bad=0`，而是
`RBFBAmtrFlipPitchBad=1`，且 `after-3` 与 `before-4` 都为 1、Sets 从 615
增至 679 而 Bad 未再增长。说明该失配发生在切换 3（1440→1280 restore）的
过渡瞬间，不是 1280 稳态持续失配；稳态 `Pitch=Exp=2560`。源码
`b3DeferCommitWithFlip()` 的 APPLY 成功路径会清零
`amtrFlipPitch`/`Exp`/`Sets`/`Bad`（`RBAMDFramebufferB3.cpp:531-534`），
RESTORE 路径不清零，因此切换 3 的过渡失配保留到 1280 稳态，切换 4 的
APPLY 又重新清零（after-4 Bad=0）。此失配的具体帧未采集，用户目视该次切换
无花屏。

### 3.4 `Prepares/Commits/Restores/Aborts` 增量核对

| 阶段 | 变化 | 对应操作 |
|---|---|---|
| boot → before-1 | P 0→1，C 0→1，R 0 | 开机首次 1440 apply（before-1 之前） |
| before-1 → after-1 | +1 P，+1 C | 1440→1600 APPLY（slot1） |
| after-1 → after-2 | +1 P，+1 C | 1600→1440 APPLY（slot0，scaled→scaled） |
| after-2 → after-3 | +1 P，+1 R，C 不变 | 1440→1280 RESTORE（原生 100） |
| after-3 → after-4 | +1 P，+1 C | 1280→1440 APPLY（slot0） |
| 稳态间隔（after-1→before-2 等） | 无增量 | 无额外 prepare/commit |

合计 before-1 后 4 次用户切换 = 4 prepares、3 applies、1 restore，与 3 次
apply + 1 次 restore 逐一对应；`Pending=0`、`Aborts=0`、`Why=0` 全程成立。
`ModeSwitches` 4 次递增（1→5）、`ModeReqCalls` 4 次递增（3→7）与之一致。

### 3.5 诊断发布陈旧与 `RBFBScaledActiveIdx=0` 初值

逐次快照直接证实 3bnd-iw 的判断（延迟提交不调用 `b3Publish()`）：

- `b3Publish()` 只在 prepare 末尾（`RBAMDFramebufferB3.cpp:355`）等路径
  调用；`b3DeferCommitWithFlip()` 的成功/失败分支都没有 `b3Publish()`
  （`RBAMDFramebufferB3.cpp:523-544`），且 RESTORE prepare
  （`rb_b3_defer_begin_restore`，`RBAMDFramebuffer.cpp:2263`）也不发布。
- 因此 published `RBFBScaled*` 永远停在“上一次 prepare 前”的状态：
  - before-1：`Active=No/Writes=0`——boot 1440 apply 已提交但从未发布；
  - after-1：`Active=Yes/Idx=0/Writes=1`——boot apply 的 in-memory 状态
    （1440 slot0），不是 1600 slot1；此时实际 `Exp=3200` 证明 in-memory
    已切到 slot1；
  - after-2：`Active=Yes/Idx=1/Writes=2`——切换 1（1600）提交后的状态；
    此时实际 `Exp=2880` 证明 in-memory 已回到 slot0；
  - after-3/before-4：仍为 `Active=Yes/Idx=1/Writes=2/Restores=0`——
    切换 3 的 restore prepare 不发布、commit 也不发布；
  - after-4：`Active=No/Idx=0/Writes=3/Restores=1`——切换 3 restore 提交后
    的状态（也是切换 4 prepare 的发布值）；实际 in-memory 已由切换 4 的
    apply 置为 active slot0（`Exp=2880`、CG 1440），但未发布。
- 结论：`RBFBScaledActiveIdx=0` 初值/陈旧值不能单独证明“当前 slot0”；必须
  结合 `RBFBScaledActive`、`RBFBAmtrFlipPitchExp`、CG 分辨率判读。当前最终
  态的 `ScaledActive=No/ActiveIdx=0` 是陈旧发布，不是功能失败。
- 同类滞后：`RBFBCapPlanHubpPitch` 逐次为 0→2879→2879→3199→3199→3199→
  3199→2879，始终落后一次 capture（boot 1440 plan 2879 在切换 1 的
  prepare 才发布；1600 plan 3199 在切换 2 prepare 发布；1440 apply 的 2879
  在 after-4 发布），与发布时机一致，不表示当前模式不匹配。
- `RBFBReadbackOk`（键名不是 `RBFBScaledReadbackOk`）逐次为 0/1/1/2/2/2/2/3，
  与 `WriteOk` 同步，且同样受发布滞后影响。

### 3.6 用户实机观测 vs 分析判读

- **用户实机观测（用户陈述，非子代理采集）**：UUID `5C1A480E-86EA-3D64-
  BAA4-16D063CD4185` 构建已安装、boot-args 含 `-rbgpufb3defer`、未重启；
  用户目视 4 次切换（1440→1600、1600→1440、1440→1280、1280→1440）均无
  花屏。4 次切换与 8 个快照的时间顺序对应。
- **分析判读（基于快照文件实测值）**：
  1. 4 次切换的稳态 pitch 分别为 3200/3200、2880/2880、2560/2560、
     2880/2880，均满足各自合同；1600/1440 稳态 `Bad=0`，1280 稳态
     `Bad=1` 为切换 3 过渡的一次性计数（未在稳态增长）。
  2. 计数增量与 3 apply + 1 restore 精确对应，无 abort/pending/why。
  3. 发布陈旧在 8 个快照的每一步都能对应解释，与 3bnd-iw 源码结论一致。
  4. `RBFBSwitch*` 都记录的是 `setDisplayMode` 同步窗口，Delta 为 0，
     属于延迟语义预期。

### 3.7 与 3bnd-iw 结论的差异/修正

- **已修正**：3bnd-iw 因缺少逐次快照，将 1600/1280 中间稳态与逐次增量列为
  未验证，并只验证了最终 1440 `Bad=0`；本任务逐次确认了 1600/1440/1280
  稳态与增量，并发现 1280 稳态 `FlipPitchBad=1`（过渡一次失配），需把
  “所有稳态 Bad=0”的隐含说法修正为“1280 稳态 pitch 一致但 Bad 累计为 1，
  不在稳态增长”。
- **保持成立**：3bnd-iw 关于诊断发布缺口（`b3DeferCommitWithFlip()` 未调用
  `b3Publish()`、`RBFBScaledActive*` 停在 prepare 前）、`RBFBSwitch*` 早于
  延迟提交、计数分解（boot 1 apply + 用户 3 apply + 1 restore）的结论均
  逐次被快照证实。
- **功能结论**：“延迟路径功能成功/可用”对本次 4 次切换的稳态仍成立
  （pitch 合同、计数、无 abort、用户目视无花屏）；但证据边界仍需保留：
  1280 过渡有一次 pitch 失配计数、诊断发布仍陈旧、睡眠唤醒/无 flip/长时/
  逐帧视觉未覆盖。

### 3.8 仍未覆盖（不夸大）

逐次快照已覆盖：1600/1440/1280 中间稳态、每次切换的 defer 计数增量、
每次 `Mode*`/`Switch*` 计数与时间顺序、发布陈旧现象。

仍未覆盖：
- 睡眠/唤醒后的状态与是否有残留 `Pending`（8 个快照无唤醒事件）；
- 无 `amtr` flip 的极端场景（所有快照都有 `FlipPitchSets>0`）与 pending
  停留/回退行为；
- 长时间运行（当前观测窗口约 7 分钟，1280 稳态仅约 15 s）；
- 逐帧/录屏视觉证据（只有用户主观“无花屏”，无截图/录屏；不能排除未被
  注意的短暂异常）；
- 延迟提交的解锁后即时读回语义（不做 `b3WaitFrames` 两帧等待）在更多
  工况下的稳定性（本次 `Bad` 有 1 次过渡计数，但没有 readback 失败）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/基线检查 | `git branch --show-current`、`git log --oneline -3`、`git status --short` | `wujie14-680m`，HEAD `60a5a92`；仅 `tools/modeset.m` 已修改、`.vscode/` 与 `tools/re/__pycache__/` 未跟踪（未提交） |
| 快照存在性与顺序检查 | `ls -lT /tmp/rb-defer-*.txt` | 8 个文件全部存在，mtime 递增顺序与文件名一致 |
| 键值提取 | `grep -a -o -E 'RBFB...'` 对 8 个文件逐一提取并排序核对 | 见 3.2/3.3/3.4 |
| 发布路径静态核对 | 阅读 `RBAMDFramebufferB3.cpp:132-167/275-357/364-545/612-805/807-895`、`RBAMDFramebuffer.cpp:2205-2305/2799-2817` | 确认 APPLY 清零 pitch 计数、RESTORE 不清零；`b3DeferCommitWithFlip` 无 `b3Publish()`；prepare 发布点与快照吻合 |
| hosttest / fbkext | 未运行 | 本次无源码/测试改动，不适用 |

## 5. 实机/用户验证

- 用户提供读数/陈述：见 3.1（8 个快照文件）、3.6（UUID、boot-arg、4 次切换
  目视无花屏）。
- 快照文件实测读数：见 3.2–3.5。
- 对照/回归指标：`RBFB3DeferAborts=0`、`Pending=0`、`Why=0` 全程；
  1600 `3200/3200 Bad=0`、1440 `2880/2880 Bad=0`、1280 `2560/2560 Bad=1`、
  最终 1440 `2880/2880 Bad=0`；`CapPlanHubpPitch`/`SnapHubpPitch` 与
  3bnd-iw 一致。
- 未验证项：见 3.8。

## 6. 风险与遗留

- **未闭合问题**：
  1. 诊断发布缺口仍存在：延迟提交后 `RBFBScaled*` 与 `RBFBCap*`（以及
     `RBFBSwitch*` 的 before/after）不能实时反映提交结果；3bnd-iw 建议的
     `b3Publish()` 诊断补丁尚未实施。
  2. 1280 restore 过渡出现 1 次 `FlipPitchBad` 计数；稳态不增长且用户目视
     无花屏，但逐帧视觉与根因帧未采集。
  3. 无 flip 场景的 pending 风险、睡眠唤醒后的状态、长时间稳定性仍未
     验证；当前仍只应保持 opt-in。
  4. 延迟提交读回为解锁后即时读回，弱于原路径两帧等待。
- **回滚路径**：由用户移除 `-rbgpufb3defer` 并重启回到既有行为；不要
  `kmutil unload` framebuffer（会 panic，规则 2sq）。
- **需要总指挥决定的事项**：是否批准 3bnd-iw 提出的诊断发布补丁阶段；
  是否要求用户补充睡眠唤醒/长时/无 flip 场景读数；在拿到这些证据前是否
  保持 opt-in（不建议直接默认化）。

## 7. 子代理结论

- 是否达成阶段目标：是。完成 8 个逐次快照的时间顺序核对、关键键逐次表、
  稳态合同核对、计数增量核对、发布陈旧确认，并修正 3bnd-iw 的“无逐次快照”
  边界与 1280 `Bad=0` 预设。
- 是否可进入下一阶段：延迟路径在 4 次切换的稳态与用户目视层面仍成立，
  但尚不能据此默认化；建议按 3bnd-iw 的最小诊断发布补丁（仅诊断，不写硬件）
  后再复测，并补充睡眠唤醒/无 flip/长时与视觉录屏证据。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
