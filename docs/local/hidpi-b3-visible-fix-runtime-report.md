# 子代理执行报告 — B3 scaled 模式可见性修复后的只读运行时验证

> 说明：子代理因上游免费模型限流未能启动，本任务按同一清单由总指挥代行完成。
> 未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 任务与阶段

- 阶段：B3 可见性修复（去掉 NotPreset）后的只读启动验证
- 实现提交：`ab387d0`
- 分支：`wujie14-680m`
- 基线：`wujie14-680m` @ `c650adb`
- 对应报告：`docs/local/hidpi-b3-visible-fix-report.md`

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
(E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1)
```

UUID 与可见性修复构建一致。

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
RBFBScaledRollbackFails = 0
RBFBScaledWhy          = 0

RBFBSetTimingCalls     = 0
RBFBSetTimingModes     = 0
RBFBValidateCalls      = 2
RBFBValidateRefused    = 1
RBFBValidateWhy        = 14
RBFBValidateInstall    = 0

RBFBTimingReady        = Yes
RBFBTimingH / V        = 2560 / 1600
RBFBTimingClock        = 536955164
RBFBAtyShifted         = Yes
RBFBAmtrSets           = 29868
RBFBHubpWrites         = 29868
RBFBCurState           = on=1 reserved=1 live=0 why=0 images=227 written=227 refused=0
RBFBPanelSizeW / H     = 300 / 190
RBFBPanelSizeWhy       = 0
```

### 2.3 CoreGraphics 模式列表

```text
count=7
2560x1600 pixel 2560x1600 120.000Hz flags=0x3
2560x1600 pixel 2560x1600 100.000Hz flags=0x3
2560x1600 pixel 2560x1600 90.000Hz flags=0x3
2560x1600 pixel 2560x1600 75.000Hz flags=0x3
2560x1600 pixel 2560x1600 60.000Hz flags=0x3
2560x1600 pixel 2560x1600 50.000Hz flags=0x3
2560x1600 pixel 2560x1600 48.000Hz flags=0x3
```

`system_profiler`：Resolution 2560×1600、UI Looks like 1280×800 @ 120Hz、Main Display Online。

## 3. 对照与结论

| 项目 | 预期 | 实际 | 结论 |
|---|---|---|---|
| 预装内部 | `Tiers=4`，前两档 accepted | `Tiers=4`、`Why0/1=0`、`Two accepted` | 一致 |
| flags 修复 | 去掉 NotPreset 后 CG 列出 scaled 模式 | CG 仍只有 7 档 native，且 native flags 已为 0x3 | **可见性仍未修复** |
| 启动安全 | 无硬件写 | `ScaledWrites=0`、`Active=No`、回滚计数 0 | 通过 |
| 回归 | 原生/ATY/面板正常 | 符合 | 通过 |

## 4. 结论

- 去掉 `kDisplayModeNotPresetFlag` 后，CoreGraphics 仍未列出 1440×900 与
  1600×1000 的 scaled 模式；`RBFBScaledCount=2` 与 `RBFBPreinstallDone=Yes`
  仅说明 kext 内部已接受候选，未转化为 CG 可见列表。
- B3 硬件写路径未触发（`ScaledWrites=0`、`Active=No`），无异常。
- 下一步需继续定位 CG 的模式枚举/过滤条件；在其他问题明确前，不应进入
  模式选择与硬件写验证，也不能宣称支持额外 HiDPI 档位。
