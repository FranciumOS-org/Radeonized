# 子代理检查报告 — 1440×900 实际 pitch 修复成功现场

## 1. 任务与阶段

- 阶段：B3 1440×900 对齐 bytesPerRow + 实际 HUBP pitch 实验验证
- 构建 UUID：`6622B3B9-7268-38F5-A706-0FE696D9637F`
- 条件：`-rbgpufb1440diag` + 四个 B3 token
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-actual-pitch-report.md`

## 2. 1600×1000（正常）

```text
RBFBAmtrFlipPitchSets = 3366
RBFBCapHubpVpDimC     = 131075200
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 3200
RBFBCapPlanHubpPitch  = 3199
RBFBAmtrFlipPitch     = 3200
RBFBScaledActiveIdx   = 1
```

## 3. 1440×900（成功）

用户肉眼观察：桌面显示正常，鼠标滑动正常。

```text
RBFBAmtrFlipPitchSets = 543
RBFBCapHubpVpDimC     = 117967680
RBFBAmtrFlipPitchBad  = 0
RBFBAmtrFlipPitchExp  = 2880
RBFBAmtrSetsSinceApply= 543
RBFBCapPlanHubpPitch  = 2879
RBFBAmtrFlipPitch     = 2880
RBFBScaledActiveIdx   = 0
```

切换到 1600×1000 后，用户观察桌面/鼠标正常，未发现冻结；当前停在 1440。

## 4. 判读

1. 窗口/合成器实际翻转面行距为 **2880**，与 `RBFBAmtrFlipPitch` 一致，
   `FlipPitchBad=0`；`FlipPitchExp=2880` 也正确。
2. 驱动写 HUBP pitch=**2879**（`2879+1=2880`），与真实 flip 面匹配；
   同时 `getPixelInformation().bytesPerRow=11776`（512B 对齐）继续让
   Display Pipe 事务提交成功；`AmtrSetsSinceApply=543` 说明 1440 下持续有帧。
3. DPP viewport 仍为 2880×1800（`HubpVpDimC=117967680`），画面正常，
   证明 512B 对齐行距 padding 与实际 2880 pitch 的组合是可用的。
4. 这与上轮 `PitchBad=23`（HUBP pitch 2943 vs 实际 2880）形成对照，确认
   上轮花屏的直接原因是 HUBP pitch 用错；修正后 1440 已正常。

## 5. 结论

**1440×900 在 B3 路径下已成功：显示正常、光标正常、flip 持续且 pitch 一致。**
下一步可考虑将 1440 从 diag token 提升为默认候选（需移除 `-rbgpufb1440diag`
门控并重新验证 1600 与 1440 双向切换），以及验证长期稳定性。当前仍在
1440 且 diag 参数未移除，安全起见先按用户步骤清理。 
