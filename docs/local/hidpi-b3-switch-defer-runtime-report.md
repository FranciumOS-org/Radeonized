# 子代理执行报告 — 3bnd-iw：opt-in 延迟 B3 写实机验证运行时分析

## 1. 任务与阶段

- 阶段：3bnd-iw（阶段 3 B3：`-rbgpufb3defer` opt-in 延迟写实机验证结果分析）
- 基线提交：`3039873`
- 分支：`wujie14-680m`
- 对应方案/实现文档：
  `docs/local/hidpi-b3-switch-fade-fix-report.md`（3bnd-iv，本次实机验证的原型）
- 已安装运行态（用户确认）：UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`，
  boot-args 含 `-rbgpufb3defer`，已重启；当前参数未删除、未再次重启。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-defer-runtime-report.md` | 新增本运行时分析报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 `## 3bnd-iw (2026-12-29): ...` 条目 | 否 |

- 本次仅做只读分析与文档，**未改动**任何源码、测试、构建产物或硬件状态；
  未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main；
  未改动 `docs/local/README.md`。
- 未提交用户未提交文件：`tools/modeset.m`、`.vscode/`、
  `tools/re/__pycache__/`。
- 本报告不提交（`docs/local/` 报告按约定留在本地）。

## 3. 实机读数与运行时分析

### 3.1 用户实机观测（用户陈述，非子代理直接采集）

- 用户确认：已安装上述 UUID 构建，已把 `-rbgpufb3defer` 加入 boot-args 并
  重启；当前未删除该参数、未重启。
- 用户目视：依次 1440→1600、1600→1440、1440→1280、1280→1440 四次切换
  **均无花屏**。
- 用户给出的文件名 `rb-defer-before-1.txt` … `rb-defer-after-4.txt`：
  总指挥在 `/tmp`、`/var/tmp`、`/Users/monoku` 下未找到；子代理本次再次
  在 `/tmp`、`/var/tmp`、`/Users/monoku`、仓库目录查找，**均未找到这些
  文件**。因此本报告**不引用这些文件的任何内容**，只按“用户仅提供最终态
  读数与目视陈述，缺少逐次快照”处理。

### 3.2 只读读数（总指挥采集，子代理独立复跑核对）

子代理在 2026-12-29 独立运行：

```sh
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFB(3Defer|Scaled|AmtrFlipPitch|CapPlanHubpPitch|SnapHubpPitch|Switch)'
swift -e 'import CoreGraphics; let d=CGMainDisplayID(); print(CGDisplayPixelsWide(d), CGDisplayPixelsHigh(d))'
```

复跑结果与总指挥读数一致（仅一处显示格式差异见下）：

| 键 | 子代理复跑值 | 判读 |
|---|---|---|
| `RBFB3DeferArmed` | `Yes` | defer 路径已启用 |
| `RBFB3DeferPending` | `0` | 无挂起写 |
| `RBFB3DeferSlot` | `0` | 最近/当前 slot 0 |
| `RBFB3DeferPrepares` | `5` | 5 次成功预检/挂起 |
| `RBFB3DeferCommits` | `4` | 4 次成功 apply 提交 |
| `RBFB3DeferRestores` | `1` | 1 次成功 restore 提交 |
| `RBFB3DeferAborts` | `0` | 无中止 |
| `RBFB3DeferWhy` | `0` | 无失败原因 |
| `RBFBAmtrFlipPitch` | `2880` | 当前 flip 资源 pitch |
| `RBFBAmtrFlipPitchExp` | `2880` | 当前期望 pitch（1440 缩放档） |
| `RBFBAmtrFlipPitchBad` | `0` | pitch 合同未失配 |
| `RBFBCapPlanHubpPitch` | `2879` | 1440 plan 的 HUBP pitch 合同（未变） |
| `RBFBSnapHubpPitch` | `2559` | native 快照 pitch（未变） |
| CG 逻辑分辨率 | `1440x900` | 当前处于 1440 档 |
| `RBFBScaledActive` | `No` | **与 1440 实际激活矛盾，见 3.4** |
| `RBFBScaledActiveIdx` | `0` | 同上（初始/上次发布值） |
| `RBFBScaledWrites` / `WriteOk` | `3` / `3` | 同上（陈旧） |
| `RBFBScaledRestores` | `1` | 与 restore 提交一致 |
| `RBFBScaledRollbacks` / `Why` | `0` / `0` | 无回滚/无错误 |
| `RBFBScaledId0/Id1` | `200` / `201` | 缩放档位 1440/1600 |
| `RBFBSwitchSeq` | `7` | 第 7 次 setDisplayMode 请求 |
| `RBFBSwitchAsked` | `200` | 最后一次请求为 1440（mode 200） |
| `RBFBSwitchRet` | `0` | 最后一次请求返回成功 |
| `RBFBSwitchActiveBefore/After` | `18446744073709551615` | 32 位哨兵 `0xffffffff`（NO_ACTIVE）在 ioreg 中显示为 64 位 -1；总指挥记录的 `4294967295` 是同一哨兵的未符号扩展值 |
| `RBFBSwitchFlipsBefore/After` | `11498` / `11498`（Δ0） | 延迟提交不在 setDisplayMode 同步窗口内 |
| `RBFBSwitchFramesBefore/After` | `76191` / `76191`（Δ0） | 同上 |
| `RBFBSwitchWritesBefore/After` | `3` / `3` | 同上（提交发生在 `amtr` 之后） |
| `RBFBSwitchRestoresBefore/After` | `1` / `1` | 同上 |
| `RBFBModeCur` | `100` | 仍为最后原生档 1280（scaled 档不改 modeCur） |
| `RBFBModeLastAsked` | `200` | 与 SwitchAsked 一致 |
| `RBFBModeSwitches` | `5` | 1 次 boot 切换 + 4 次用户切换 |
| `RBFBModeReqCalls` | `7` | 3 次 boot 请求 + 4 次用户请求（与 3bnd-ir/3bnd-is boot 读数吻合） |
| `RBFBAmtrApplyMarked` | `Yes` | 缩放 apply 已标记 |

### 3.3 计数核对：Prepares=5 / Commits=4 / Restores=1

延迟状态机的计数位置（`src/common/rb_b3.h`）：
`rb_b3_defer_begin_apply()`/`rb_b3_defer_begin_restore()` 各 `prepares++`；
`rb_b3_defer_done(..., ok=1)` 按 `last` 是 APPLY 还是 RESTORE 分别递增
`commits`/`restores`；失败递增 `aborts`。

用户四次切换的预期路径（`setDisplayMode`，`RBAMDFramebuffer.cpp:2205-2305`）：

| # | 切换 | 目标类型 | 预期操作 | prepare | 成功计数 |
|---|---|---|---|---|---|
| 1 | 1440→1600 | 缩放档 slot1 | APPLY | +1 | commits +1 |
| 2 | 1600→1440 | 缩放档 slot0 | APPLY（scaled→scaled 不走 restore） | +1 | commits +1 |
| 3 | 1440→1280 | 原生档 100 | RESTORE | +1 | restores +1 |
| 4 | 1280→1440 | 缩放档 slot0 | APPLY | +1 | commits +1 |
| 用户合计 | | | | **4** | **commits 3 / restores 1** |

观测合计为 prepares=5、commits=4、restores=1：比四次用户切换多出
**1 次 APPLY prepare + commit**。这与开机后从原生 1280 首次切到 1440
（mode 200，登录阶段，3bnd-ir/3bnd-is 已确认）在 `-rbgpufb3defer` 下同样
走延迟 APPLY 完全对应：prepares = 1（boot apply）+ 4（用户）= 5；
commits = 1（boot）+ 3（用户）= 4；restores = 1（用户 1440→1280）。
`ModeSwitches=5`（1 boot + 4 用户）与 `ModeReqCalls=7`（3 boot + 4 用户）
交叉支持该分解。`Aborts=0`、`Why=0`、`Pending=0` 表示这 5 次 prepare 均
成功提交、无中止、也无遗留挂起写。

### 3.4 诊断发布缺口（已确认）

矛盾点：`RBFBScaledActive=No`、`RBFBScaledActiveIdx=0`、
`RBFBScaledWrites/WriteOk=3`，但当前 CG 为 1440x900，
`RBFBAmtrFlipPitch=2880`、`RBFBAmtrFlipPitchExp=2880`、`FlipPitchBad=0`，
`CapPlanHubpPitch=2879`。

源码核对结论：**这是诊断发布陈旧，不是功能失败。**

1. `b3DeferCommitWithFlip()` 成功路径（`RBAMDFramebufferB3.cpp:523-544`）
   更新内存状态：APPLY 时 `scaledWriteCalls++`（第 394 行，在提交前）、
   `scaledWriteOk++`、`scaledReadbackOk++`、`scaledActive=true`、
   `scaledActiveSlot=slot`；RESTORE 时 `scaledActive=false`、
   `scaledRestores++`；随后调用 `rb_b3_defer_done(&b3Defer, 1, 0)`。
   **该函数所有成功/失败返回路径均未调用 `b3Publish()`。**
2. `RBFBScaled*` 只在 `b3Publish()` 中 `setProperty`
   （`RBAMDFramebufferB3.cpp:132-167`）。VBL 周期发布块只发布
   `RBFBSwitch*` 与 `RBFB3Defer*` 等键（`RBAMDFramebufferVBL.cpp:804-827`），
   不含 `RBFBScaled*`。
3. 最后一次调用 `b3Publish()` 是第 4 次用户切换（1280→1440）的
   `b3DeferPrepareSlot()` 末尾（`RBAMDFramebufferB3.cpp:355`）。当时处于
   第 3 次切换 restore 成功之后、第 4 次 apply 提交之前，快照为
   `scaledActive=false`、`scaledActiveSlot=0`、`scaledWriteCalls=3`、
   `scaledWriteOk=3`、`scaledRestores=1`——与当前读到的陈旧值逐项吻合。
   第 4 次 apply 提交把它在内存中改成 `scaledActive=true`、
   `scaledWriteCalls=4`、`scaledWriteOk=4`、`scaledActiveSlot=0`，但没有发布。
4. 内存中 `scaledActive` 实际为 true 的独立证据：
   `RBFBAmtrFlipPitchExp` 由 `(scaledActive && scaledActiveSlot < MAX) ?
   scaledSlots[scaledActiveSlot].scaled_w : geoW` 计算
   （`RBAMDFramebuffer.cpp:2807-2810`），实测 2880 即 1440 缩放档位
   `scaled_w`（`RBFBScaledId0=200`），且当前 CG 1440x900、
   `FlipPitch=2880 Bad=0`、`CapPlanHubpPitch=2879` 与 1440 合同一致。
   因此 `RBFBScaledActive=No`/`Writes=3` 是 prepare 前旧值的残留。
5. 同类现象：`RBFBSwitch*` 的 `ActiveBefore/After` 与
   `WritesBefore/After` 也停在 `0xffffffff` 与 3/3，因为
   `b3SwitchEnd()` 在 `setDisplayMode` 内同步执行，早于首个 `amtr`
   触发的延迟提交；这是延迟语义的预期结果，不是发布 bug（`RBFBSwitch*`
   本身由 VBL 周期块发布）。`RBFBScaledRestores=1` 之所以是最新值，是因为
   restore 发生在最后一次 `b3Publish()` 之前。

结论：`RBFBScaled*` 在延迟提交后无法反映最新内存状态，属于**诊断发布缺口**；
延迟路径本身已成功提交（`Commits=4/Restores=1`），但只看 `RBFBScaled*`
会把当前 1440 误判为“未激活”。

### 3.5 目视“均无花屏”与计数的对应及边界

支持延迟路径工作的证据：

- 计数：`Prepares=5`、`Commits=4`、`Restores=1` 与 boot 首次 1440 apply +
  用户四次切换完全对应；`Aborts=0`、`Pending=0`、`Why=0` 说明没有记录到
  任何提交失败、锁定失败、回读失败或中止。
- 最终态：当前 1440x900，`RBFBAmtrFlipPitch=2880`、`Exp=2880`、`Bad=0`，
  `CapPlanHubpPitch=2879`、`SnapHubpPitch=2559`，与已验证的 1440 pitch
  合同一致（`Bad=0` 也说明提交后 flip pitch 与期望一致）。
- 用户目视四次切换均无花屏，与“延迟写后不再以新 pitch/viewport 扫描旧
  surface”的原型假设方向一致。

结论边界（不得夸大）：

1. 缺少用户逐次快照：用户列出的 `rb-defer-before-1..4.txt` /
   `rb-defer-after-1..4.txt` 实际未找到；无法用 ioreg 逐次核对 1600
   （期望 3200/3200）、1280（期望 2560/2560）的中间稳态，也无法确认每次
   切换之间的计数器增量。现有结论仅基于**最终态读数 + 聚合计数 + 用户
   目视陈述**。
2. 目视为用户主观陈述，无截图、录屏或逐帧采集；不能排除未被用户注意到的
   短暂异常，也不能证明不存在任何过渡闪烁/变暗（本原型本就不实现
   dark/blank 渐变）。
3. 延迟提交只做解锁后的即时读回（不做 `b3WaitFrames` 两帧等待），读回
   语义比原路径弱；`Aborts=0` 只能说明即时读回未失败。
4. 只读读数无法直接读取内核内存；`scaledActive=true` 由 `Exp=2880`、
   CG 模式、`FlipPitch` 合同共同推断。
5. 未验证：1600 档是否也能在延迟路径下保持一致、长时间使用/睡眠唤醒后
   是否有残留 `Pending`、以及无 `amtr` flip 的极端场景（原型已知风险）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/基线检查 | `git branch --show-current`、`git log --oneline -3` | `wujie14-680m`，HEAD `3039873` |
| 只读读数复跑 | ioreg + swift CG 命令（见 3.2） | 与总指挥一致 |
| 缺失快照查找 | `ls`/`find` `/tmp`、`/var/tmp`、`/Users/monoku`、仓库 | 未找到 `rb-defer-*.txt` |
| 发布路径静态核对 | 阅读 `RBAMDFramebufferB3.cpp`、`RBAMDFramebufferVBL.cpp`、`RBAMDFramebuffer.cpp`、`rb_b3.h` | 确认 `b3DeferCommitWithFlip` 无 `b3Publish()`；`RBFBScaled*` 仅 `b3Publish()` 发布 |
| hosttest / fbkext | 未运行 | 本次无源码/测试改动，不适用 |

## 5. 实机/用户验证

- 用户提供读数：见 3.1（UUID、boot-arg、四次切换目视无花屏）。
- 子代理/总指挥只读读数：见 3.2。
- 对照/回归指标：`RBFB3DeferAborts=0`、`Pending=0`、`Why=0`；
  `RBFBAmtrFlipPitch=2880/2880`、`Bad=0`；`CapPlanHubpPitch=2879`。
- 未验证项：逐次快照、1600/1280 中间稳态、睡眠唤醒、无 flip 场景、
  长时间运行、视觉录屏证据。

## 6. 风险与遗留

- **未闭合问题**：
  1. 诊断发布缺口：`RBFBScaled*` 在延迟提交后停留在 prepare 前旧值，容易
     造成“未激活”的误判；`RBFBSwitch*` 也看不到延迟提交结果（预期行为）。
  2. 缺少逐次快照文件，无法完成逐切换的硬件对照核验。
  3. 原 3bnd-iv 遗留：依赖 WindowServer 在 `setDisplayMode` 后必送 `amtr`
     flip；无 flip 时写会停留 pending（当前无自动回退）。
  4. 读回为解锁后即时读回，弱于原路径两帧等待。
- **回滚路径**：由用户移除 `-rbgpufb3defer` 并重启即回到既有行为；不要
  `kmutil unload` framebuffer（会 panic，规则 2sq）。
- **最小下一步建议**：
  1. **建议补一个只读/诊断补丁（需总指挥批准，另开阶段）**：在
     `b3DeferCommitWithFlip()` 成功提交后（APPLY/RESTORE 两个成功分支，
     以及失败分支记录 Why 后）调用 `b3Publish()`，或至少只刷新受影响的
     `RBFBScaled*`/`RBFB3Defer*` 键；不新增任何硬件写。注意 `RBFBSwitch*`
     由 VBL 周期块从 `switchRec` 发布，调用 `b3Publish()` 不会刷新它；
     若要看到延迟提交后的 Switch before/after，需要在提交后更新
     `switchRec`（更大改动，非最小补丁），或在文档中明确该键在 defer 下
     只反映 `setDisplayMode` 同步窗口。补丁后需重新构建、用户重新安装
     并复测（至少一次切换后确认 `RBFBScaledActive=Yes`、`Writes=4`）。
  2. **是否提升为默认**：需用户决策与新一轮构建/安装验证，且建议先补上述
     诊断缺口并拿到逐次快照；当前保持 opt-in，不改变默认路径。还要考虑
     无 flip 挂起风险（是否加回退或保持现状）及是否需要 dark/blank 过渡
     （方案 B/C，另行批准）。
- **需要总指挥决定的事项**：是否批准诊断补丁阶段；是否要求用户重新采集
  逐次快照；是否推进默认化及过渡外观方案。

## 7. 子代理结论

- 是否达成阶段目标：是。完成只读复跑核对、计数推导、诊断发布缺口确认与
  结论边界说明，并落盘报告与 JOURNAL。
- 是否可进入下一阶段：延迟路径的实机结果与用户“无花屏”目视一致，支持
  原型方向有效；但因缺少逐次快照且存在诊断发布陈旧，尚不足以宣称完整
  验证或直接默认化。建议先补诊断发布补丁/补采逐次快照，再由总指挥与用户
  决定是否默认化。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
