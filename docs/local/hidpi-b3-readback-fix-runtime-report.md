# 子代理执行报告 — B3 读回/回滚修复后启动只读检查

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 任务与阶段

- 阶段：B3 读回/回滚修复后的启动状态只读检查
- 实现提交：`9cac638`
- 分支：`wujie14-680m`
- 基线：`wujie14-680m` @ `7fc9186`
- 对应报告：`docs/local/hidpi-b3-readback-fix-report.md`

## 2. 运行时读数

### 2.1 启动参数与加载 UUID

```text
rbgpuvblhz=119854
-rbgpufbtiming
-rbgpufbscaledtiming
-rbgpufbscaler
-rbgpufbscaledwrite
```

```text
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(6FD45046-6349-3C7A-A976-7664177CA9B1)
```

UUID 与读回/回滚修复构建一致。

### 2.2 关键 ioreg 读数

```text
RBFBPreinstallDone      = Yes
RBFBPreinstallWhy       = 0
RBFBPreinstallTiers     = 4
RBFBPreinstallWhy0      = 0
RBFBPreinstallWhy1      = 0
RBFBPreinstallWhy2      = 4
RBFBPreinstallWhy3      = 4

RBFBScaledWriteArmed    = Yes
RBFBScaledCount         = 2
RBFBScaledId0           = 200
RBFBScaledId1           = 201
RBFBScaledActive        = No
RBFBScaledWrites        = 0
RBFBScaledWriteOk       = 0
RBFBReadbackOk          = 0
RBFBScaledRestores      = 0
RBFBScaledRollbacks     = 0
RBFBScaledRollbackFails = 0
RBFBScaledWhy           = 0
RBFBScaledActiveIdx     = 0

RBFBTimingReady         = Yes
RBFBTimingH / V         = 2560 / 1600
RBFBTimingClock         = 537466298
RBFBAtyShifted          = Yes
RBFBAmtrSets            = 4544
RBFBHubpWrites          = 4545
RBFBCurState            = on=1 reserved=1 live=1 why=0 images=192 written=192 refused=0
RBFBPanelSizeW / H      = 300 / 190
RBFBPanelSizeWhy        = 0
```

### 2.3 模式枚举与当前模式

带 `kCGDisplayShowDuplicateLowResolutionModes=true` 的只读枚举：

```text
count=16
1440x900 pixel 2880x1800 120.0Hz
1600x1000 pixel 3200x2000 120.0Hz
current 1280x800 pixel 2560x1600 120.0Hz
```

## 3. 解读与结论

- 新 UUID 已加载，预装状态正常；两个 scaled 模式仍在未过滤 CG 列表中。
- **本次启动没有触发 B3 写路径**：`RBFBScaledWrites=0`、
  `RBFBScaledActive=No`、`RBFBScaledRollbacks=0`、
  `RBFBScaledRollbackFails=0`、`RBFBScaledWhy=0`。
- 因此本次只读检查确认了安装与启动安全，但尚未验证上一轮读回/回滚修复
  是否真实有效。下一步仍需受控选择 1600×1000 并读取写/读回/回滚计数。
- 未观察到黑屏或回归；当前模式仍为 native 1280×800。
