# 子代理执行报告 — B3 1600×1000 模式切换与硬件写路径检查

> 说明：子代理因上游免费模型限流未能启动，本任务按同一清单由总指挥代行完成。
> 只读取证；未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 首次硬件写路径检查（目标 scaled 模式 1600×1000 / 3200×2000）
- 实现/构建：UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1`
- 分支：`wujie14-680m`
- 基线：`9413094`（B3 多档可见性归因后）

## 2. 切换前状态

- 四个 opt-in token 均在：`-rbgpufbtiming`、`-rbgpufbscaledtiming`、
  `-rbgpufbscaler`、`-rbgpufbscaledwrite`。
- 目标模式可用：`1600×1000 pixel 3200×2000 120.0Hz`。
- 当前模式：`1280×800 pixel 2560×1600 120.0Hz`。
- 预装状态：`RBFBPreinstallDone=Yes`、`RBFBScaledCount=2`、
  `ScaledId0=200`、`ScaledId1=201`。

## 3. 检查时实际读数

```text
RBFBScaledWriteArmed      = Yes
RBFBScaledWrites          = 1
RBFBScaledWriteOk         = 0
RBFBReadbackOk            = 0
RBFBScaledActive          = No
RBFBScaledActiveIdx       = 0
RBFBScaledRestores        = 0
RBFBScaledRollbacks       = 0
RBFBScaledRollbackFails   = 2
RBFBScaledWhy             = 9      # RB_B3_E_RESTORE
RBFBCurState              = on=1 reserved=1 live=0 why=0 images=1101 written=1101 refused=0
RBFBAmtrSets              = 316083
RBFBHubpWrites            = 316088
RBFBAtyShifted            = Yes
RBFBPanelSizeW / H / Why  = 300 / 190 / 0
```

当前显示状态仍正常：

```text
system_profiler: Resolution 2560 x 1600, UI Looks like 1280 x 800 @ 120.00Hz,
                 Main Display Yes, Online Yes
CGDisplayCopyDisplayMode: current 1280x800 pixel 2560x1600 120.0Hz
```

## 4. 解读

- 本次启动记录到 **一次** B3 写路径尝试（`RBFBScaledWrites=1`），但没有成功完成：
  `RBFBScaledWriteOk=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`。
- `RBFBScaledWhy=9`（`RB_B3_E_RESTORE`）且 `RBFBScaledRollbackFails=2`：
  初次写入后的读回/恢复路径失败，回滚未能通过校验。按本任务安全规则，
  发现 `RollbackFails>0` 后不得重试模式切换。
- 当前桌面仍运行在 1280×800（2560×1600 原生 raster），显示在线；
  未观察到黑屏或硬件掉线。
- 这确认了：**B3 的 HUBP/DPP 写入与回滚路径在 1600×1000 上尚未通过**，
  需要先修正写/读回/恢复逻辑，再次验证前不得继续选择 scaled 模式。

## 5. 结论

- 1600×1000 模式本身已在 CoreGraphics 中枚举，但 B3 硬件写路径失败并触发
  未通过的回滚校验；当前状态为 native 1280×800，显示仍可用。
- 不具备“B3 硬件写路径已验证”的条件；不得继续尝试切换或宣称支持额外
  HiDPI 档位。
- 下一步应先分析 `RBFBScaledWhy=9` 与 `RollbackFails=2` 的寄存器读回差异，
  修正恢复逻辑后再做一次受控测试。
