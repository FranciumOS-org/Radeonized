# 子代理检查报告 — 1440 模式请求计数现场

## 1. 任务与阶段

- 阶段：B3 mode 请求/amtr 计数诊断（3bnd-ik）
- 构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
- 条件：`-rbgpufb1440diag` + 四个 B3 token；用户选择 1440×900 后花屏
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-mode-request-diag-report.md`

## 2. 现场读数

```text
RBFBModeReqCalls        = 3
RBFBModeLastRet         = 0
RBFBModeLastAsked       = 201
RBFBAmtrSets            = 2170
RBFBAmtrSetsSinceApply  = 2057
RBFBAmtrApplyMarked     = Yes
```

用户已删除 `-rbgpufb1440diag` 并重启。

## 3. 判读

- `RBFBModeLastRet=0` 表示最后一次模式请求成功返回。
- **关键：`RBFBModeLastAsked=201` 不是 1440 的 mode ID 200，而是 1600×1000
  （slot 1）**。在 diag 模式下 slot 0=2880×1800 (id 200)，slot 1=3200×2000
  (id 201)。因此本次采集时最后一次模式请求实际是 1600 档，不是 1440 档。
- `RBFBAmtrSetsSinceApply=2057` 因此是 1600 档之后正常的 amtr 事务计数，
  不能用于判断 1440 是否停止提交帧。
- 本轮未在“最后一次请求为 1440（id=200）”的瞬间完成采集；可能是系统/用户
  在截图前已回到了 1600，或选择的 mode 与预期不一致。不能用这一轮数据
  否定或确认“1440 后无 amtr”假说。

## 4. 下一步

- 重新在 1440 选择后立刻执行（不切回 1600），确认同时满足：
  - `RBFBModeLastAsked=200`
  - `RBFBModeLastRet=0`
  - `RBFBAmtrApplyMarked=Yes`
  - `RBFBAmtrSetsSinceApply` 是否仍为 0
- 若 `LastAsked=200` 且 `SetsSinceApply=0`，即可确认 WindowServer 停止提交
  帧；若 `LastAsked` 仍显示 201，说明系统在 1440 切换后自动回退/请求了 1600，
  需查 WindowServer 回退原因。
- 1440 保持默认禁用；当前用户已回到安全配置。
