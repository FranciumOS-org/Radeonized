# 子代理执行报告 — B3 多档预装只读运行时验证

> 说明：子代理因上游免费模型限流未能启动，本任务按同一清单由总指挥代行完成。
> 未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 任务与阶段

- 阶段：B3 多档预装（`3bnd-ht`）启动后只读验证
- 实现提交：`753dcd4`
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-tiers-report.md`

## 2. 运行时证据

### 2.1 启动参数与加载 UUID

```text
$ nvram boot-args | tr ' ' '\n' | grep -E 'rbgpu|rbgpufb'
rbgpuvblhz=119854
-rbgpufbtiming
-rbgpufbscaledtiming
-rbgpufbscaler
-rbgpufbscaledwrite
```

```text
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(B97A4506-A163-3DA2-AE3B-D6AB089DEE4C)
```

UUID 与多档预装构建一致。

### 2.2 关键 ioreg 读数

```text
RBFBPreinstallDone     = Yes
RBFBPreinstallWhy      = 0
RBFBPreinstallTiers    = 4
RBFBPreinstallWhy0     = 0
RBFBPreinstallWhy1     = 0
RBFBPreinstallWhy2     = 4
RBFBPreinstallWhy3     = 4

RBFBScaledWriteArmed   = Yes
RBFBScaledCount        = 2
RBFBScaledId0          = 200
RBFBScaledId1          = 201
RBFBScaledActive       = No
RBFBScaledWrites       = 0
RBFBReadbackOk         = 0
RBFBScaledRestores     = 0
RBFBScaledRollbacks    = 0
RBFBScaledRollbackFails= 0
RBFBScaledWhy          = 0

RBFBModeCount          = 9       # 7 native + 2 scaled slots
RBFBSetTimingCalls     = 0
RBFBSetTimingModes     = 0
RBFBValidateCalls      = 2
RBFBValidateRefused    = 1
RBFBValidateWhy        = 14
RBFBValidateInstall    = 0

RBFBTimingReady        = Yes
RBFBTimingH / V        = 2560 / 1600
RBFBTimingClock        = 537210731
RBFBAtyShifted         = Yes
RBFBAmtrSets           = 75143
RBFBHubpWrites         = 75146
RBFBCurState           = on=1 reserved=1 live=0 why=0 images=259 written=259 refused=0
RBFBPanelSizeW / H     = 300 / 190
RBFBPanelSizeWhy       = 0
```

### 2.3 CoreGraphics 模式列表（实际）

```text
count=7
2560x1600 pixel 2560x1600 120.000Hz
2560x1600 pixel 2560x1600 100.000Hz
2560x1600 pixel 2560x1600 90.000Hz
2560x1600 pixel 2560x1600 75.000Hz
2560x1600 pixel 2560x1600 60.000Hz
2560x1600 pixel 2560x1600 50.000Hz
2560x1600 pixel 2560x1600 48.000Hz
```

`system_profiler`：当前 2560×1600、UI Looks like 1280×800 @ 120Hz、Main Display Online。

## 3. 与预期对照

| 项目 | 预期 | 实际 | 结论 |
|---|---|---|---|
| 预装候选 | 4 档，前景两档通过 | `Tiers=4`、`Why0/1=0`、`Why2/3=4` | 与设计一致 |
| 接受模式 | `ScaledCount=2`、`Id0=200`、`Id1=201` | 实际一致 | 预装内部成功 |
| 启动零写入 | `ScaledWrites=0`、`Active=No` | 实际一致 | 安全 |
| CoreGraphics 可见性 | 应出现 1440×900 与 1600×1000 两个 scaled 模式 | **仍为 7 档原生模式，未见任何新增 scaled 模式** | **未达成可见性** |
| 回归 | 原生/ATY/面板尺寸不变 | 符合 | 通过 |

## 4. 分析

- 预装内部数据是正确的：`RBFBPreinstallDone=Yes`、`RBFBScaledCount=2`、ID 200/201。
- 但 CoreGraphics 只看到 7 个 2560×1600 模式；`system_profiler` 显示 UI 为
  1280×800 @ 120Hz，说明 native HiDPI 逻辑仍存在，但新增 scaled 模式没有进入
  CG 列表。
- 与上一版单档预装（曾出现 1440×900）相比，本次唯一的区别是
  `scaledCount=2` 和多档预装；因此怀疑问题位于多档 `getDisplayModes/
  getInformationForDisplayMode` 的枚举路径，或系统对第二档/新 ID 的接受条件，
  需下一步专项排查。不能把本次结果判定为“多档可见已成功”。

## 5. 结论与边界

- **多档预装内部成功，但运行时可见性未达成**：两个候选 accepted 在 kext 中，
  CoreGraphics 仍只列出原生 7 档。
- B3 硬件写入路径未执行（`RBFBScaledWrites=0`、`RBFBScaledActive=No`），
  因此没有硬件风险事件；显示与既有修复无回归。
- 不可宣称已支持 1440×900/1600×1000/1920×1200 等额外 HiDPI 档位。
- 下一步应先定位“多档预装不出现在 CG 列表”的枚举问题，再继续硬件验证。
