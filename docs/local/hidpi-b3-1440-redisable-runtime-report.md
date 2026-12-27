# 子代理执行报告 — 1440×900 重新禁用后的启动检查

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 只读检查：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：1440×900 安全禁用（3bnd-if）后的启动验证
- 实现提交：`d1249c1`
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-redisable-report.md`

## 2. 运行时读数

```text
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(5C02C8F2-9D00-33BF-A4A5-A88DD4195419)

RBFBPreinstallDone     = Yes
RBFBPreinstallWhy      = 0
RBFBPreinstallTiers    = 3
RBFBPreinstallWhy0     = 0      # 3200x2000 accepted
RBFBPreinstallWhy1     = 4
RBFBPreinstallWhy2     = 4
RBFBScaledCount        = 1
RBFBScaledId0          = 200
RBFBScaledId1          = 0
RBFBScaledId2          = 0
RBFBScaledId3          = 0

RBFBScaledActive       = Yes
RBFBScaledActiveIdx    = 0
RBFBScaledWriteOk      = 1
RBFBReadbackOk         = 1
RBFBScaledWhy          = 0
RBFBTimingReady        = Yes
RBFBAtyShifted         = Yes
RBFBCurState           = on=1 reserved=1 live=1 why=0 images=201 written=201 refused=0 states=1179 cls=128
RBFBPanelSizeW / H     = 300 / 190
RBFBPanelSizeWhy       = 0
```

未过滤的 CoreGraphics 枚举：

```text
count=15
1280x800 pixel 2560x1600 120/100/90/75/60/50/48Hz
1600x1000 pixel 3200x2000 120Hz
```

用户肉眼核对：系统设置只有 `1280×800` 与 `1600×1000`，无 `1440×900`。

## 3. 检查结论

- CoreGraphics 枚举与用户肉眼核对一致：1440 档已不在设置中；预装只接受 1 个 scaled tier
  （3200×2000，ID 200）。
- 1600×1000 仍作为当前 active scaled 模式正常工作（WriteOk=1、ReadbackOk=1、
  ScaledWhy=0），显示/光标/ATY/物理尺寸无回归。
- 1440×900 保持禁用，等待进一步 HUBP/dscl 诊断后再评估恢复。
