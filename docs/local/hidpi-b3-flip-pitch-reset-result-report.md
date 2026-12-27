# 子代理检查报告 — flip pitch 重置后 1440 现场结果

## 1. 任务与阶段

- 阶段：B3 1440×900 flip pitch 探针（3bnd-ij）现场检查
- 构建 UUID：`C459A25F-6357-3F6F-B696-60B35855260C`
- 条件：`-rbgpufb1440diag` + 四个 B3 token；用户选择 1440×900 后花屏
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-flip-pitch-exp-fix-report.md`

## 2. 现场读数

```text
RBFBAmtrFlipPitchSets = 2837
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 3200
RBFBAmtrFlipPitch     = 3200
RBFBScaledActiveIdx   = 0
```

用户已删除 `-rbgpufb1440diag` 并重启。

## 3. 判读

1. 与上一版不同，本次 `b3ApplySlot` 成功时会清零 flip 探针计数，因此
   `FlipPitchSets=2837` 是**切到当前模式后新产生的 flip 数**，不是 1600
   模式遗留的计数。
2. 但 `FlipPitchExp=3200` 仍为 3200 而不是 2880，且 `ActiveIdx=0`：
   这说明当前 active slot 0 的 `scaled_w` 是 3200（1600×1000 tier），
   而不是 diag 1440 的 2880。可能原因：
   - 本次启动的 `-rbgpufb1440diag` 未使 diag tier 位于 slot 0 / 未被接受；
   - 或 `setDetailedTimings`/启动时区覆写了 `scaledSlots[0]`；
   - 或系统“1440”选择对应了另一个 mode ID，而不是 2880 slot。
3. 因此本次数据**不能证明**“1440 模式下 WindowServer 仍使用 3200 面”，
   因为它实际观察到的 active slot 0 就是 3200 宽；也可能是 id 映射错位
   导致画面花屏。需要下一次在同一 boot 同时抓取：
   - `RBFBScaledDiag1440`、`RBFBPreinstallTiers`、`RBFBScaledCount`、
     `RBFBScaledId0/1`
   - `RBFBCapPlanHubpPitch`（应为 2879 时才是 1440 slot）
   - `RBFBAmtrFlipPitchExp/Pitch/PitchSets`
   才能确认 active slot 与显示请求是否一致。

## 4. 结论

- 重置逻辑生效（flip 计数反映新模式的 2837 次 flip），但本次 1440 现场
  的 active slot 0 实际宽度为 3200，`PitchExp=3200`，与“2880 面”假设
  不一致；这提示可能存在 diag tier 顺序/被覆盖或 mode ID 映射问题。
- 继续推断“WindowServer 未重建 2880 面”尚缺乏本轮有效证据；先解决
  “选择 1440 后 active slot 0 仍为 3200”这个更前置的问题。
- 1440 保持默认禁用；用户已回到安全默认配置。
