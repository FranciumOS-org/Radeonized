# 子代理执行报告 — B3 1600×1000 受控切换复测（成功路径）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 仅只读取证；未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 硬件写路径复测（选择 1600×1000 / 3200×2000 scaled 模式）
- 实现构建：UUID `6FD45046-6349-3C7A-A976-7664177CA9B1`
- 分支：`wujie14-680m`
- 基线：`851679a`（读回/回滚修复后只读检查）

## 2. 切换结果

用户在系统设置中选择了 `1600×1000`。

当前显示状态：

```text
CGDisplayCopyDisplayMode: current 1600x1000 pixel 3200x2000 120.0Hz
system_profiler: Resolution: 3200 x 2000
                 UI Looks like: 1600 x 1000 @ 120.00Hz
                 Main Display: Yes, Online: Yes
```

## 3. B3 运行时读数

```text
RBFBScaledWriteArmed      = Yes
RBFBScaledCount           = 2
RBFBScaledId0             = 200
RBFBScaledId1             = 201
RBFBScaledActive          = Yes
RBFBScaledActiveIdx       = 1

RBFBScaledWrites          = 1
RBFBScaledWriteOk         = 1
RBFBReadbackOk            = 1
RBFBScaledRestores        = 0
RBFBScaledRollbacks       = 0
RBFBScaledRollbackFails   = 0
RBFBScaledWhy             = 0

RBFBSetTimingCalls        = 0
RBFBSetTimingModes        = 0
RBFBSetTimingBaseCalled   = No
RBFBSetTimingBaseRet      = 0

RBFBTimingReady           = Yes
RBFBTimingH / V           = 2560 / 1600
RBFBTimingClock           = 537466298
RBFBAtyShifted            = Yes
RBFBAmtrSets              = 39288
RBFBHubpWrites            = 39292
RBFBCurState              = on=1 reserved=1 live=0 why=0 images=440 written=440 refused=0 states=8500 cls=128
RBFBPanelSizeW / H        = 300 / 190
RBFBPanelSizeWhy          = 0
```

## 4. 解读

- B3 写路径已实际执行并成功：`RBFBScaledWrites=1`、`RBFBScaledWriteOk=1`、
  `RBFBReadbackOk=1`、`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=1`（1600×1000）。
- 读回与回滚修复有效：`RBFBScaledWhy=0`、`RBFBScaledRollbackFails=0`。
- 当前显示已切至 3200×2000 backing / 1600×1000 UI @ 120Hz，主屏在线，无黑屏。
- 既有回归项正常：`RBFBAtyShifted=Yes`、`RBFBCurState refused=0`、
  `RBFBPanelSizeW/H=300/190`、`RBFBTimingReady=Yes`。
- 未验证：切换到 1440×900 或再切回原模式的实际行为（本次未操作）。

## 5. 结论

**1600×1000 scaled 模式与 B3 HUBP/DPP 写路径首次通过实机验证。**
硬性限制仍是当前仅验证该档位；后续可再做 1440×900 或恢复 native 的切换，
并在确认稳定后再决定是否默认启用。
