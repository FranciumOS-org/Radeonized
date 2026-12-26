# 子代理执行报告 — B3 预装构建只读运行时验证

## 1. 任务与阶段

- 阶段：B3（预装构建安装后首次启动的只读运行时验证）
- 基线提交：`7b30174`
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-next-report.md`、
  `docs/local/hidpi-b3-acceptance.md`、`docs/local/hidpi-b3-runtime-acceptance.md`
- 性质：**只读**。未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未提交、
  未选择任何显示模式。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-preinstall-runtime-report.md` | 新增本次只读验证报告 | 否 |

## 3. 实现说明

- 做了什么：采集 `nvram boot-args`、`kmutil inspect` UUID、
  `ioreg -rl -c RBAMDFramebuffer` 诊断键、`system_profiler SPDisplaysDataType`，
  以及一段只读 Swift/CoreGraphics（`CGDisplayCopyAllDisplayModes`）模式枚举脚本。
- 新增/修改的 API、诊断键、默认 token：无（本任务只读）。
- 明确未做：未加载/替换 kext；未执行模式选择或 `CGDisplaySetDisplayMode`；
  未写任何寄存器；未改 boot-args；未提交。

## 4. 构建与静态验证

本次为运行时只读验证，未执行构建。

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/提交 | `git rev-parse --abbrev-ref HEAD` / `--short HEAD` | `wujie14-680m` / `7b30174`，工作区仅 `tools/re/__pycache__/` 未跟踪 |
| boot-args | `nvram boot-args` | 四个 opt-in token 均在（见下） |
| kext UUID | `kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids \| grep -i rembrandt` | 匹配（见下） |
| ioreg | `ioreg -rl -c RBAMDFramebuffer` | 已采集，关键读数见第 5 节 |
| 模式枚举 | `system_profiler SPDisplaysDataType` + Swift `CGDisplayCopyAllDisplayModes` | 已枚举 15 个模式，含新增 scaled 模式 |

### 4.1 boot-args（原始）

```
boot-args	alcid=15 keepsyms=1 -lilubetaall -amfipassbeta wujiexhci=1 revpatch=cpuname,sbvmm,asset,pci rbgpuvblhz=119854 -rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler -rbgpufbscaledwrite bt_pcie_srs=1 bt-transport-override=0
```

四个 token 核对：

| token | 是否出现 |
|---|---|
| `-rbgpufbtiming` | 是 |
| `-rbgpufbscaledtiming` | 是 |
| `-rbgpufbscaler` | 是 |
| `-rbgpufbscaledwrite` | 是 |

### 4.2 kext UUID（原始）

```
com.rembrandtgpu.fb	2.0.1	/Library/Extensions/RBAMDFramebuffer.kext	(0CA9A228-B0B8-3CF0-8FD5-E72C0404F4DF)
```

UUID `0CA9A228-B0B8-3CF0-8FD5-E72C0404F4DF` 与 B3 预装构建一致。

### 4.3 CoreGraphics 完整模式列表（只读查询）

主显示器 `CGMainDisplayID=2034416768`，共 15 个模式：

| # | width×height | pixelWidth×pixelHeight | refresh | 备注 |
|---|---|---|---|---|
| 0 | 1280×800 | 2560×1600 | 120.000 Hz | native |
| 1 | 1280×800 | 2560×1600 | 100.000 Hz | native |
| 2 | 1280×800 | 2560×1600 | 90.000 Hz | native |
| 3 | 1280×800 | 2560×1600 | 75.000 Hz | native |
| 4 | 1280×800 | 2560×1600 | 60.000 Hz | native |
| 5 | 1280×800 | 2560×1600 | 50.000 Hz | native |
| 6 | 1280×800 | 2560×1600 | 48.000 Hz | native |
| **7** | **1440×900** | **2880×1800** | **120.000 Hz** | **新增 scaled（B3 预装）** |
| 8 | 2560×1600 | 2560×1600 | 120.000 Hz | native |
| 9 | 2560×1600 | 2560×1600 | 100.000 Hz | native |
| 10 | 2560×1600 | 2560×1600 | 90.000 Hz | native |
| 11 | 2560×1600 | 2560×1600 | 75.000 Hz | native |
| 12 | 2560×1600 | 2560×1600 | 60.000 Hz | native |
| 13 | 2560×1600 | 2560×1600 | 50.000 Hz | native |
| 14 | 2560×1600 | 2560×1600 | 48.000 Hz | native |

`system_profiler SPDisplaysDataType` 当前显示：
`Resolution: 2560 x 1600`、`UI Looks like: 1280 x 800 @ 120.00Hz`（Internal）。

## 5. 实机/用户验证

### 5.1 用户实机读数（本次只读采集）

预装与 SetTiming：

| 键 | 值 |
|---|---|
| `RBFBPreinstallDone` | `Yes` |
| `RBFBPreinstallWhy` | `0` |
| `RBFBSetTimingBaseCalled` | `No` |
| `RBFBSetTimingCalls` | `0` |
| `RBFBSetTimingModes` | `0` |
| `RBFBSetTimingWhy` | `0` |
| `RBFBSetTimingBaseRet` | `0` |

scaled 写路径 / 覆盖层状态：

| 键 | 值 |
|---|---|
| `RBFBScaledCount` | `1` |
| `RBFBScaledId0..3` | `200 / 0 / 0 / 0` |
| `RBFBScaledWriteArmed` | `Yes` |
| `RBFBScaledActive` | `No` |
| `RBFBScaledActiveIdx` | `0` |
| `RBFBScaledWrites` | `0` |
| `RBFBScaledWriteOk` | `0` |
| `RBFBReadbackOk` | `0` |
| `RBFBScaledRestores` | `0` |
| `RBFBScaledRollbacks` | `0` |
| `RBFBScaledRollbackFails` | `0` |
| `RBFBScaledWhy` | `0` |
| `RBFBScalerArmed` | `Yes` |
| `RBFBScalerPublished` | `Yes` |
| `RBFBScalerMaxW/H` | `5120 / 3200` |

Validation：

| 键 | 值 |
|---|---|
| `RBFBValidateArmed` | `Yes` |
| `RBFBValidateCalls` | `2` |
| `RBFBValidateRefused` | `1` |
| `RBFBValidateDryRuns` | `0` |
| `RBFBValidateWhy` | `14`（`RB_B3_VALIDATE_E_PLAN`：1:1 native 请求拒绝） |
| `RBFBValidateInstall` | `0` |
| `RBFBValidatePlanOk` | `0` |
| `RBFBValidatePlanSrcW/H` | `0 / 0` |
| `RBFBValidatePlanDstW/H` | `0 / 0` |
| `RBFBValidateReqW/H` | `2560 / 1600` |
| `RBFBValidateScaledW/H` | `2560 / 1600` |
| `RBFBValidateLayout` | `2` |

回归指标：

| 键 | 值 |
|---|---|
| `RBFBTimingReady` | `Yes` |
| `RBFBTimingH` / `V` | `2560` / `1600` |
| `RBFBTimingClock` | `537493200` |
| `RBFBAtyShifted` | `Yes` |
| `RBFBAmtrSets` | `8535` |
| `RBFBHubpWrites` | `8535` |
| `RBFBCurState` | `on=1 reserved=1 live=0 why=0 images=214 written=214 refused=0 states=901 cls=64 sig=7563921f sig_changes=0` |
| `RBFBPanelSizeW` / `H` | `300` / `190` |
| `RBFBPanelSizeWhy` | `0` |

当前激活模式（只读查询）：

- `CGDisplayCopyDisplayMode`：`1280×800 px 2560×1600 @ 120.0 Hz`
- `system_profiler`：`UI Looks like: 1280 x 800 @ 120.00Hz`

### 5.2 安全性确认

- 启动阶段无 B3 硬件写：`RBFBScaledWrites=0`、`RBFBScaledActive=No`、
  `RBFBReadbackOk=0`、`RBFBScaledRestores/Rollbacks/RollbackFails=0`。
- 用户**尚未**选择 scaled 模式：当前激活模式仍为 1280×800（2560×1600@120），
  `RBFBSetTimingCalls=0`、`RBFBSetTimingBaseCalled=No`。
- 子代理本次未触发任何模式选择。

### 5.3 对照/回归指标

- 7 档 native 模式（1280×800@48–120、2560×1600@48–120）全部保留。
- 新增 1 档 scaled 模式：`1440×900` 逻辑 / `2880×1800` 背板 @ `120.000 Hz`
  （CG 列表第 7 项，即 `CGDisplayMode` width=1440、height=900、
  pixelWidth=2880、pixelHeight=1800、refreshRate=120）。
- `RBFBPreinstallDone=Yes`、`RBFBPreinstallWhy=0`、`RBFBScaledCount=1`、
  `RBFBScaledId0=200`，与预装预期一致。

### 5.4 未验证项

- scaled 模式被用户选中后的 HUBP/DPP 写入、读回与回滚路径；
  `RBFBScaledWrites`/`RBFBReadbackOk`/`RBFBScaledActive` 仍未发生真实变化，
  不得声称硬件写路径已验证。
- 重启后持久性、长时间稳定性。

## 6. 风险与遗留

- 未闭合问题：scaled 模式尚未被实际选择，写入/读回/回滚未验证。
- 回滚路径：移除任意一个 opt-in token 后重启；或切回 native 1280×800 模式。
- 需要总指挥决定的事项：是否进入下一步（由用户手动选择 1440×900 scaled 模式后
  再做只读运行时采集，验证写入/读回/回滚）。

## 7. 子代理结论

- 是否达成阶段目标：达成（只读验证完成）。
- 结论：B3 预装构建已正确安装并加载（UUID 匹配），四个 opt-in token 齐全；
  **scaled 模式已成功枚举**——CoreGraphics 新增
  `1440×900 (pixel 2880×1800) @ 120 Hz` 条目（索引 7）；
  启动预装未写硬件（`RBFBScaledWrites=0`、`RBFBScaledActive=No`），
  用户尚未选择该模式（`RBFBSetTimingCalls=0`、`RBFBSetTimingBaseCalled=No`）。
- 是否可进入下一阶段：可进入“用户手动选择 scaled 模式”后的下一次只读运行时验证；
  在此之前不宣称硬件写路径验证通过。
- 子代理签名/日期：Particle-1 子代理 / 2026-12-26
