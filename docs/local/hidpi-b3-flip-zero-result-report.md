# 子代理检查报告 — 1440 模式下 flip 计数为零的现场结果

## 1. 任务与阶段

- 阶段：B3 1440×900 flip pitch 诊断现场
- 构建 UUID：`C459A25F-6357-3F6F-B696-60B35855260C`
- 条件：`-rbgpufb1440diag` + 四个 B3 token
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-flip-pitch-exp-fix-report.md`

## 2. 1600×1000（正常）

```text
RBFBPreinstallTiers   = 4
RBFBPreinstallWhy     = 0
RBFBPreinstallWhy0    = 0
RBFBPreinstallWhy1    = 0
RBFBPreinstallWhy2    = 4
RBFBPreinstallWhy3    = 4
RBFBScaledCount       = 2
RBFBScaledId0         = 200
RBFBScaledId1         = 201
RBFBScaledDiag1440    = Yes
RBFBCapIdx            = 1
RBFBCapPlanHubpPitch  = 3199
```

## 3. 1440×900（花屏）

```text
RBFBScaledActiveIdx   = 0
RBFBCapIdx            = 0
RBFBCapPlanHubpPitch  = 2879
RBFBCapPlanHubpVpDim  = 117967680
RBFBAmtrFlipPitchSets = 0
RBFBAmtrFlipPitch     = 0
RBFBAmtrFlipPitchExp  = 0
RBFBAmtrFlipPitchBad  = 0
RBFBScaledDiag1440    = Yes
RBFBScaledCount       = 2
```

用户已删除 `-rbgpufb1440diag` 并重启。

## 4. 判读

1. **slot 映射正确**：diag 1440 tier 为 slot 0（`ScaledId0=200`），选择 1440 后
   `ScaledActiveIdx=0`、`CapIdx=0`、`CapPlanHubpPitch=2879`（2880 宽），
   `CapPlanHubpVpDim=117967680`（2880×1800 viewport）。本次不是 slot/ID 错配。
2. **flip 计数为零**：由于 `b3ApplySlot` 在 1440 apply 成功后清零了 flip 探针
   计数，`RBFBAmtrFlipPitchSets=0` 说明切到 1440 之后 **没有捕获到任何一次
   翻转事务**（FlipPitch/PitchExp 也为 0）。上一版 3200 的 pitch 读数来自
   1600 阶段的 flip，并非 1440 模式。
3. 因而“WindowServer 交错使用 3200 宽表面”的行距假说暂不能成立也无法
   证伪；目前的前置事实是 **1440 选择后 flip 事务完全停止**，画面停留在
   最后内容/花屏状态。相比行距不符，更像是 1440 mode 的切换未被
   WindowServer/accelerator 正常完成（例如模式拒绝/超时/显示链路状态）。
4. 驱动层 1440 的写到读回此前显示成功，所以问题更可能在模式/合成器层面；
   目前 1440 仍不可用。

## 5. 建议下一步

- 在 1440 切换期间抓取 WindowServer/IOAccelerator 日志以及模式切换请求的
  返回状态，确认模式切换是否被拒绝或超时；
- 1440 保持禁用，默认可用的 1600×1000 不受影响；
- 如继续，抓取 flips=0 时的 `RBFBCap*` 和 `RBFBScaledActiveIdx` 组合已确认，
  下一步不应再依赖翻转 pitch 数据。
