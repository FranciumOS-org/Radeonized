# 子代理检查报告 — 1440 模式下 Display Pipe 事务提交失败

## 1. 任务与阶段

- 阶段：B3 1440×900 WindowServer/IOAccelerator 状态定位
- 构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
- 条件：`-rbgpufb1440diag` + 四个 B3 token；选择 1440×900 花屏
- 分支：`wujie14-680m`
- 对应方案：`docs/local/hidpi-b3-1440-ws-state-capture.md`

## 2. 现场结果

### 2.1 CoreGraphics / WindowServer 状态

```text
id=2034416768 online=1 asleep=0
bounds=(0.0, 0.0, 1440.0, 900.0)
mode=1440x900 pixel=2880x1800 120.0Hz
nsscreen=(0.0, 0.0, 1440.0, 900.0) backing=2.0
```

WindowServer 进程正常（`Ss` 状态）。

### 2.2 WindowServer 日志

反复出现：

```text
[com.apple.CoreDisplay:default] [ERROR] - DisplaySurface Size: (2880x1800) Format:BGRA
[com.apple.CoreDisplay:default] [ERROR] - Fallback GPU Display Pipe transaction submission failed
[com.apple.CoreDisplay:default] [ERROR] - Transaction Target State
```

### 2.3 驱动侧

```text
RBFBModeLastRet         = 0
RBFBModeLastAsked       = 200
RBFBScaledActiveIdx     = 0
RBFBCapPlanHubpPitch    = 2879
RBFBAmtrSetsSinceApply  = 0
```

## 3. 判读

1. CoreDisplay/WindowServer **认为显示在线且模式正确**：1440×900 / pixel
   2880×1800 / backing 2.0，排除了之前“display offline”或“模式回退”方向。
2. WindowServer 在尝试提交 Display Pipe 事务时明确报：
   `Fallback GPU Display Pipe transaction submission failed`，并打印
   `DisplaySurface Size: (2880x1800) Format:BGRA`。
3. 驱动侧 `RBFBAmtrSetsSinceApply=0` 与此一致：GPU pipe transaction 没有
   到达 driver 的 `amtr` 回调，所以没有 HUBP/DPP 写入后续帧。之前我们看到的
   HUBP/DPP plan/写读回成功只说明模式切换阶段正确，但后续 flip 事务被上层
   提交路径拒绝/失败。
4. 因此根因已缩小到 **WindowServer 的 2880×1800 BGRA DisplaySurface 事务
   提交路径失败**，不是驱动寄存器计划、slot 映射或 flip pitch。1440 档因此
   无法刷新，屏幕花屏/冻结。

## 4. 下一步建议

- 1440 继续保持禁用；1600×1000 不受影响；
- 下一步需要确定 “Fallback GPU Display Pipe transaction submission failed”
  的失败原因：检查做提交调用的 GPU/accelerator 侧是否对 2880×1800 的
  surface 尺寸/BGRA 格式/资源 pitch 有检查，或者是否在 `setAttribute('amtr')`
  之前就需要驱动响应某个属性；可以在现有驱动 `setAttribute`/相关回调增加只读
  未识别值/返回计数，以确认失败发生在哪一层；
- 在取得具体拒绝点前不再改 DSCL/HUBP 计划，也不再重复做 1440 花屏试验。
