# 子代理检查报告 — 1440×900 512B 对齐 stride 实验结果

## 1. 任务与阶段

- 阶段：B3 1440×900 512B 对齐 stride 实验（3bnd-il）现场检查
- 构建 UUID：`6CB3A0AF-6388-33FD-A24C-3FC4C8D62270`
- 条件：`-rbgpufb1440diag` + 四个 B3 token
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-stride-align-report.md`

## 2. 1600×1000 基线

```text
RBFBScaledActive        = Yes
RBFBScaledActiveIdx     = 1
RBFBCapPlanHubpPitch    = 3199
RBFBCapHubpVpDimC       = 131075200
```

1600 档路径未受本次对齐实验影响。

## 3. 1440×900（花屏）现场

```text
RBFBCapIdx              = 0
RBFBCapPlanHubpPitch    = 2943      # 0xB7F，2944px 对齐 stride
RBFBCapHubpVpDimC       = 117967680 # 2880x1800 viewport
RBFBScaledActiveIdx     = 0
RBFBModeLastAsked       = 200
RBFBModeLastRet         = 0
RBFBAmtrSetsSinceApply  = 29        # 09/10 秒内有 29 次 amtr
RBFBAmtrSets            = 2009
```

WindowServer 最近日志（13:53 左右）：

- 不再出现此前的 `DisplaySurface Size: (2880x1800)` +
  `Fallback GPU Display Pipe transaction submission failed`；
- 出现 `CoreDisplay: Reconfiguration started/finished` 和亮度探测失败
  （`Set linear-brightness-probe ... failed`）等既有错误，但无显式的 Display
  Pipe 提交失败。

用户切回 1600×1000 后，肉眼观察桌面/鼠标正常，暂未发现冻结。

## 4. 判读

1. **512B 对齐 stride 假说得到验证**：`CapPlanHubpPitch=2943`、cap/plan
   与 `AmtrSetsSinceApply=29` 表明 Display Pipe 事务不再被 WindowServer
   拒绝，`amtr` 事务已恢复（此前为 0），WindowServer 的
   `Fallback GPU Display Pipe transaction submission failed` 日志也消失。
2. 但 1440 画面仍然花屏，说明**对齐只解决了事务提交失败**；现在实际有
   amtr/flip 帧到达，问题转向 1440 的画面内容/布局/缩放语义（或 2944 对齐
   行距下 HUBP/DPP 对 2880 active 宽度与 padding 的处理）。
3. 切回 1600 后桌面正常、无冻结，说明 1440 的失败不再把后续模式切换卡死。
4. 仍需在 1440 状态下采集 `DisplaySurface Size` 实际值与 flip pitch，确认
   WindowServer 是否真的按 11776B 行距/2944px 宽度提交；以及 DPP 的 viewport
   /ratio 是否应以对齐后的 stride 为准（当前 ratio 仍 2880→2560）。

## 5. 结论

- 对齐 stride 使 1440 从“事务提交失败/无 amtr”变为“有 amtr 但仍花屏”；
  这是明确的进展，当前不再需要回退该对齐逻辑。
- 1440 仍默认禁用；下一次应检查 2944 对齐面与 DPP 2880 viewport 的组合，
  必要时测试是否有 64px 行尾填充与展示/缩放宽度不一致的问题。
