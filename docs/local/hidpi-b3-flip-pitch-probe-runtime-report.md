# 子代理检查报告 — flip pitch 探针现场结果

## 1. 任务与阶段

- 阶段：B3 1440×900 flip pitch 只读探针验证
- 构建 UUID：`83AEA7DA-2BF4-3E4A-8124-C09FEC58AD3F`
- 条件：`-rbgpufb1440diag` + 四个 B3 token
- 分支：`wujie14-680m`
- 对应实现：`docs/local/hidpi-b3-flip-pitch-probe-report.md`

## 2. 现场读数

### 1600×1000（正常）

```text
RBFBAmtrFlipPitchSets = 1674
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 3200
RBFBAmtrFlipPitch     = 3200
RBFBScaledActiveIdx   = 1
```

### 1440×900（花屏）

```text
RBFBAmtrFlipPitchSets = 2263
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 3200
RBFBAmtrFlipPitch     = 3200
RBFBScaledActiveIdx   = 0
```

## 3. 解读

1. 在 1600×1000 的正常模式下，探针读到 `FlipPitch=3200`，与
   `PitchExp=3200` 完全一致；同时 `FlipPitchSets` 在增长（1674）。
2. 选择 1440×900 后屏幕花屏；`RBFBScaledActiveIdx` 为 0（2880×1800
   diag slot），但探针仍显示 `FlipPitch=3200`、`PitchExp=3200`，而非
   期望的 2880。`FlipPitchSets` 从 1674 增至 2263，说明 flip 事务持续发生。
3. 这说明在 1440 花屏期间，真实 flip 资源的 pitch 没有切到 2880，仍是
   1600 档的 3200；同时 `PitchExp` 也显示 3200，说明探针读到的
   `scaledActiveSlot`/`scaledSlots` 与 2880 slot 不一致，或探针在切换
   时序中错过了实际 2880 活动。需要结合 `RBFBCapIdx`/`RBFBCapPlanHubpPitch`
   在同一时刻再确认。
4. 无论 `Exp` 的计算如何，实测 `FlipPitch=3200` 是花屏期间关键的 Surface
   行距事实：如果 HUBP/DPP 被设置成 2880 宽度而实际 flip 面仍是 3200 宽，
   画面必然错位。当前 `PitchBad=0` 只是因为 `Exp` 也取了 3200，不能作为
   “行距正确”的证据；**该探针的期望值计算存在采样/索引歧义**。

## 4. 结论

- 1440 花屏时 WindowServer 实际翻转资源的行距仍为 **3200**（至少最后一次
  观测），没有随 1440 模式切到 2880；这解释了“HUBP 写 2880、实际面 3200”
  的内容错乱方向。
- 同时 `PitchExp=3200` 暴露探针的期望宽度计算在 diag 1440 场景存在歧义，
  需要用同一时刻的 `RBFBCapIdx`/`RBFBCapPlanHubpPitch`/`Slot` 信息交叉
  确认；不能仅凭当前 Exp/Bad 数值下结论。
- 1440 继续保持禁用。下一步可修复探针期望值（确保 diag slot 0 期望 2880），
  并验证 WindowServer 是否从不重建 2880 surface；这可能比继续调 DSCL 更接近
  根因。

## 5. 边界

- 本报告只读；未修改源码/安装/改 boot-args。
- 用户已删除 `-rbgpufb1440diag` 并重启，回到安全默认。
