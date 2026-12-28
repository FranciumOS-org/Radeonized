# 子代理检查报告 — 1440 模式切换成功但无 amtr 事务（确认）

## 1. 任务与阶段

- 阶段：B3 mode 请求/amtr 计数诊断（3bnd-ik）
- 构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
- 条件：`-rbgpufb1440diag` + 四个 B3 token；选择 1440×900 花屏
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-mode-request-result-report.md`

## 2. 现场读数（切换到 1440 后等待 10 秒）

```text
RBFBModeReqCalls        = 4
RBFBModeLastRet         = 0
RBFBModeLastAsked       = 200        # 1440 slot
RBFBScaledActiveIdx     = 0          # 2880x1800 slot
RBFBCapIdx              = 0
RBFBCapPlanHubpPitch    = 2879       # (2880-1): 1440 plan
RBFBAmtrApplyMarked     = Yes
RBFBAmtrSets            = 1425
RBFBAmtrSetsSinceApply  = 0
```

## 3. 判读

- `RBFBModeLastAsked=200`、`RBFBModeLastRet=0`：切换请求明确是 1440 的
  mode ID 200，且驱动返回成功。
- `RBFBScaledActiveIdx=0`、`RBFBCapIdx=0`、`RBFBCapPlanHubpPitch=2879`：
  运行中的 scaled slot/plan 确实是 1440 的 2880×1800，不是 1600。
- `RBFBAmtrSetsSinceApply=0`（等待 10 秒后仍为 0，而 1600 模式下该计数会
  快速增长到 2000+）：**切换到 1440 后没有任何 amtr 翻转事务**。
- 因此上一轮 `LastAsked=201`、`SetsSinceApply=2057` 只是 VBL 发布滞后读到
  的切换前/旧值；本轮延长等待后已确认实际状态。
- 结论：驱动层的模式切换已成功接受并设置好 1440 plan，但上层
  WindowServer/IOAccelerator 之后不再提交帧事务；屏幕因此停留在花屏
  状态。这不是 HUBP/DSCL 写入失败，也不是 flip pitch 读数问题（该模式下
  没有 flip 可读）。

## 4. 下一步

- 1440 保持禁用；1600 档不受影响；
- 要修复需查清 WindowServer 在 1440 模式切换后为何停止提交 amtr 事务：
  检查 CoreDisplay/WindowServer 是否认为该模式不可用/离线，或 accelerator
  在 `setDisplayMode` 成功后的状态机；
- 可在后续把 `getInformationForDisplayMode`/`validateDetailedTiming` 对该
  mode 返回的字段（nominal/flags/imageSize）与 1600 对照，并在 WindowServer
  切换瞬间实时打日志确认其是否放弃该模式。
