# 子代理执行报告 — 禁用 1440 档后启动只读检查

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 只读检查：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：禁用 1440×900 tier（3bnd-ic）后的启动验证
- 实现提交：`83e2081`
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-disable-report.md`

## 2. 运行时读数

### 2.1 加载 UUID 与预装

```text
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(5C02C8F2-9D00-33BF-A4A5-A88DD4195419)

RBFBPreinstallDone     = Yes
RBFBPreinstallWhy      = 0
RBFBPreinstallTiers    = 3
RBFBPreinstallWhy0     = 0      # 3200x2000 (1600x1000) accepted
RBFBPreinstallWhy1     = 4      # RB_B3_E_PLAN
RBFBPreinstallWhy2     = 4      # RB_B3_E_PLAN
RBFBScaledCount        = 1
RBFBScaledId0          = 200
RBFBScaledId1          = 0
RBFBScaledId2          = 0
RBFBScaledId3          = 0
```

### 2.2 当前模式与写路径

```text
RBFBScaledActive       = Yes
RBFBScaledActiveIdx    = 0       # slot 0 is now 1600x1000
RBFBScaledWrites       = ...
RBFBScaledWriteOk      = 1
RBFBReadbackOk         = 1
RBFBScaledWhy          = 0
RBFBTimingReady        = Yes
RBFBAtyShifted         = Yes
RBFBCurState           = on=1 reserved=1 live=1 why=0 images=169 written=169 refused=0
RBFBPanelSizeW / H     = 300 / 190
RBFBPanelSizeWhy       = 0
```

显示状态：

```text
current 1600x1000 pixel 3200x2000 120.0Hz
system_profiler: Resolution 3200 x 2000, UI Looks like 1600 x 1000 @ 120.00Hz, Online Yes
```

### 2.3 模式枚举（未过滤 CG）

```text
count=15
1280x800 pixel 2560x1600 120/100/90/75/60/50/48Hz
1600x1000 pixel 3200x2000 120Hz
```

用户肉眼核对：系统设置中只有 `1280×800` 与 `1600×1000`，无 `1440×900`。

## 3. 检查结论

- 1440×900 已被成功禁用：预装只剩 1 个 scaled slot（3200×2000，ID 200），
  1920×1200/2048×1280 仍因比例门限被拒绝（Why=4）。
- 1600×1000 仍可正常作为 scaled mode 使用，当前 active index 为 0，
  `WriteOk=1`、`ReadbackOk=1`、`ScaledWhy=0`，显示在线、无回归。
- 用户肉眼核对与 CG 枚举、ioreg 一致。
- 1440 档对应的 9:8 DSCL 系数仍缺失；在补齐并通过 hosttest 前不应重新加入 tier 表。
