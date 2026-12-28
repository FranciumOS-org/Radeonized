# 子代理检查报告 — 1440×900 默认提升后的启动检查

## 1. 任务与阶段

- 阶段：1440×900 默认 B3 tier 提升后的启动验证
- 构建 UUID：`512E6678-CEB5-3DD4-AB6A-72BA7381530B`
- 条件：已删除 `-rbgpufb1440diag`，仅保留四个 B3 token，重启后处于 1440×900
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-promotion-report.md`

## 2. 启动参数与加载状态

```text
-rbgpufbtiming
-rbgpufbscaledtiming
-rbgpufbscaler
-rbgpufbscaledwrite
```

```text
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(512E6678-CEB5-3DD4-AB6A-72BA7381530B)
```

`-rbgpufb1440diag` 已不存在；`RBFBScaledDiag1440=Yes` 由 `scaledWriteArmed`
自动置位，说明旧 token 已不再需要。

## 3. 预装与模式列表

```text
RBFBPreinstallTiers = 4
RBFBPreinstallDone  = Yes
RBFBPreinstallWhy   = 0
RBFBPreinstallWhy0  = 0      # 2880x1800 (1440) accepted
RBFBPreinstallWhy1  = 0      # 3200x2000 (1600) accepted
RBFBPreinstallWhy2  = 4      # 3840x2400 rejected (ratio)
RBFBPreinstallWhy3  = 4      # 4096x2560 rejected (ratio)
RBFBScaledCount     = 2
RBFBScaledId0       = 200
RBFBScaledId1       = 201
```

CoreGraphics（show low-resolution duplicates）：

```text
count=16
1280x800 pixel 2560x1600 120/100/90/75/60/50/48Hz
1440x900 pixel 2880x1800 120.0Hz
1600x1000 pixel 3200x2000 120.0Hz
current 1440x900 pixel 2880x1800 120.0Hz
```

## 4. 当前 1440 运行状态

```text
RBFBScaledActive     = Yes
RBFBScaledActiveIdx  = 0
RBFBCapPlanHubpPitch = 2879      # actual 2880 flip pitch contract
RBFBAmtrFlipPitch    = 2880
RBFBAmtrFlipPitchExp = 2880
RBFBAmtrFlipPitchBad = 0
RBFBAmtrFlipPitchSets= 3979
RBFBScaledWriteOk    = 1
RBFBReadbackOk       = 1
RBFBTimingReady      = Yes
RBFBAtyShifted       = Yes
RBFBCurState         = on=1 reserved=1 live=1 why=0 images=183 written=183 refused=0
RBFBPanelSizeW / H   = 300 / 190
```

## 5. 结论

默认提升成功：删除 `-rbgpufb1440diag` 后，1440×900 仍作为正常 B3 tier 出现在
默认列表并可切换到当前 1440 模式；`Pitch=2880`、`PitchExp=2880`、
`Bad=0`、`PitchSets=3979`，显示/刷新/光标正常。1600×1000 也仍在，show-all
中的 2560/2880/3200 是正常 backing/pixel 条目。1440 的默认启用验收通过。
