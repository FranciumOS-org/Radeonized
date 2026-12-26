# 子代理执行报告 — HiDPI B3 实机运行时验证（只读）

> 执行说明：本任务仅执行只读命令（`nvram`/`kmutil`/`ioreg`/`system_profiler`/
> CoreGraphics 查询），未修改源码、未安装/加载 kext、未使用 sudo、未改
> boot-args、未切换显示模式、未提交。报告按
> `docs/local/subagent-report-template.md` 落盘。运行时读数与仓库内
> 构建/静态证据严格分列。

## 1. 任务与阶段

- 阶段：B3（opt-in scaled HiDPI，`-rbgpufbscaledwrite`）运行时验证
- 基线提交：`0f16e92`（fix B3 BAR5 segment base (hardware safety)）
- 前序实现提交：`c1d5c5f`（3bnd-hr: add opt-in B3 scaled HiDPI path）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-scaled-tiers-design.md`
- 环境：macOS 26.7.4 (25G429)，AMD Radeon 680M，`0f16e92` 下工作区干净
  （仅有未跟踪的 `tools/re/__pycache__/`）

## 2. 改动范围

本任务只读，无源码改动。

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-runtime-report.md` | 新增本报告 | 否 |

## 3. 实现说明

- 做了什么：逐项采集 boot-args、kext UUID、`RBAMDFramebuffer` 诊断属性、
  显示模式列表与显示在线状态，并对 B3 安全/行为做运行时解读。
- 明确未做什么：未写入任何寄存器（未触发模式切换），未加载/卸载 kext，
  未改 boot-args，未 sudo，未提交。

## 4. 构建与静态验证（仓库证据，非本次运行时读数）

以下来自仓库提交与既有报告，本次未重新构建或运行 hosttest：

- `docs/local/hidpi-b3-report.md`：`make hosttest` all passed；break-it 通过；
  `make fbkext` 成功；安全修复后重新构建 UUID
  `17282481-AA65-3456-B3AB-45F099F8D685`。
- `0f16e92` 修复：`RBAMDFramebufferB3.cpp` 中 `RB_DSCL_REG_SEG`（BASE_IDX 2）
  误作 BAR5 dword 下标的问题改为 `kB3Seg2 = 0x34c0u`（`b3ApplySlot` 与
  `b3RestoreNative` 两处），修复前会写到错误寄存器。
- 静态源码约束（本次阅读确认，非硬件执行）：
  - `rb_b3_slot_validate` 要求 `scaled_w > dst_w` / `scaled_h > dst_h`
    （`rb_dscl_plan_build` 对 `src <= dst` 返回 `RB_DSCL_E_RATIO`）。
  - `RB_B3_VALIDATE_E_PLAN = 14`，`RB_B3_SETTIMING_E_WRITE = 13`。
  - 硬件写入仅在 `setDisplayMode()` 实际切到 scaled slot 时经
    `b3ApplySlot()` 发生；未选中 scaled 模式时不会写寄存器。

## 5. 实机/用户验证（本次运行时读数）

### 5.1 boot-args

命令：

```text
$ nvram boot-args
boot-args	alcid=15 keepsyms=1 -lilubetaall -amfipassbeta wujiexhci=1 revpatch=cpuname,sbvmm,asset,pci rbgpuvblhz=119854 -rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler -rbgpufbscaledwrite bt_pcie_srs=1 bt-transport-override=0
```

rbgpu 相关 token 共 5 个：

- `rbgpuvblhz=119854`
- `-rbgpufbtiming`
- `-rbgpufbscaledtiming`
- `-rbgpufbscaler`
- `-rbgpufbscaledwrite`（B3 opt-in，已开启）

### 5.2 已加载 framebuffer kext UUID

命令：

```text
$ kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i rembrandt
com.rembrandtgpu.fb	2.0.1	/Library/Extensions/RBAMDFramebuffer.kext	(17282481-AA65-3456-B3AB-45F099F8D685)
```

UUID 与 B3 安全修复构建
`17282481-AA65-3456-B3AB-45F099F8D685` 一致。

### 5.3 RBAMDFramebuffer 诊断属性

命令：

```text
$ ioreg -l -w0 -c RBAMDFramebuffer
```

B3 读数：

| 键 | 值 |
|---|---|
| `RBFBScaledWriteArmed` | `Yes` |
| `RBFBScaledCount` | `1` |
| `RBFBScaledActive` | `No` |
| `RBFBScaledActiveIdx` | `0` |
| `RBFBSetTimingCalls` | `1` |
| `RBFBSetTimingModes` | `1` |
| `RBFBSetTimingWhy` | `0` |
| `RBFBSetTimingBaseRet` | `18446744073172681415`（= `0xE00002C7`，signed `-536870201`，即 `kIOReturnUnsupported`） |
| `RBFBScaledWrites` | `0` |
| `RBFBScaledWriteOk` | `0` |
| `RBFBReadbackOk` | `0` |
| `RBFBScaledRestores` | `0` |
| `RBFBScaledRollbacks` | `0` |
| `RBFBScaledRollbackFails` | `0` |
| `RBFBScaledWhy` | `0` |
| `RBFBScaledId0` | `200` |
| `RBFBScaledId1` | `0` |
| `RBFBScaledId2` | `0` |
| `RBFBScaledId3` | `0` |

B2/B1 读数：

| 键 | 值 |
|---|---|
| `RBFBValidateCalls` | `2` |
| `RBFBValidateRefused` | `1` |
| `RBFBValidateDryRuns` | `0` |
| `RBFBValidateWhy` | `14`（`RB_B3_VALIDATE_E_PLAN`） |
| `RBFBValidateInstall` | `0` |
| `RBFBValidateLayout` | `2`（0xcc `IOFBDisplayModeDescription`） |
| `RBFBValidateReqW` / `ReqH` | `2560` / `1600` |
| `RBFBValidateScaledW` / `ScaledH` | `2560` / `1600` |
| `RBFBValidateInsetH` / `InsetV` | `0` / `0` |
| `RBFBValidateFlags` | `0` |
| `RBFBValidatePlanOk` | `0` |
| `RBFBValidatePlanSrcW/H` | `0` / `0` |
| `RBFBValidatePlanDstW/H` | `0` / `0` |
| `RBFBTimingArmed` | `Yes` |
| `RBFBTimingReady` | `Yes` |
| `RBFBTimingWhy` | `0` |
| `RBFBTimingAsks` | `14` |
| `RBFBTimingH` / `V` | `2560` / `1600` |
| `RBFBTimingClock` | `537394560` |
| `RBFBScalerArmed` | `Yes` |
| `RBFBScalerPublished` | `Yes` |
| `RBFBScalerMaxW` / `MaxH` | `5120` / `3200` |

回归读数：

| 键 | 值 |
|---|---|
| `RBFBAtyShifted` | `Yes` |
| `RBFBAmtrSets` | `14289` |
| `RBFBHubpWrites` | `14289` |
| `RBFBCurState` | `on=1 reserved=1 live=1 why=0 images=219 written=219 refused=0 states=1671 cls=64 sig=319a7de9 sig_changes=0` |
| `RBFBPanelSizeW` / `H` / `Why` | `300` / `190` / `0` |
| `RBFBModeCur` / `RBFBModeCurMhz` | `100` / `119857` |
| `RBFBModeListN` | `7` |
| `RBFBModeList` | `1649@119857 1976@100022 2196@90002 2635@75007 3294@60001 3953@49999 4118@47995` |
| `RBFBModeCount`（观测属性） | `8`（= 7 native + 1 scaled slot） |
| `RBFBHiDpiArmed` / `Asks` / `Given` | `No` / `11` / `0` |
| `RBFBHiDpiLogicalW` / `H` | `1280` / `800` |

内核日志（最近 30 分钟，只读）仅有：

```text
2026-12-26 13:15:04.656 Df kernel[0:871] (IOPCIFamily) [PCIe:0 9125824676 ns] [childPublished()] child RBAMDFramebuffer(0x1000004e3) published
```

### 5.4 显示模式列表与显示状态

`system_profiler SPDisplaysDataType` 摘要：

```text
AMD Radeon 680M
  Metal Support: Metal 3
  Displays:
    Display:
      Resolution: 2560 x 1600
      UI Looks like: 1280 x 800 @ 120.00Hz
      Framebuffer Depth: 24-Bit Color (ARGB8888)
      Main Display: Yes
      Mirror: Off
      Online: Yes
      Connection Type: Internal
```

CoreGraphics 只读查询 `CGDisplayCopyAllDisplayModes`：

```text
display_id=2034416768 count=7
2560x1600 pixel 2560x1600 120.0Hz
2560x1600 pixel 2560x1600 100.0Hz
2560x1600 pixel 2560x1600 90.0Hz
2560x1600 pixel 2560x1600 75.0Hz
2560x1600 pixel 2560x1600 60.0Hz
2560x1600 pixel 2560x1600 50.0Hz
2560x1600 pixel 2560x1600 48.0Hz
current: 1280x800 pixel 2560x1600 120.0Hz
```

与 B2 基线（7 档 × 2560×1600）相比：**没有新增可见 scaled 模式**。但内部
B3 状态显示 `RBFBScaledCount=1`、`RBFBScaledId0=200`、`RBFBSetTimingModes=1`、
`RBFBModeCount=8`，即 kext 内部已分配 1 个 scaled slot/ID 200，只是
CoreGraphics 实际枚举仍为 7 档。

## 6. 安全/行为解读与风险

### 6.1 B3 是否真正写入/读回？是否发生回滚？

- **没有写入，也没有读回**：`RBFBScaledWrites=0`、`RBFBScaledWriteOk=0`、
  `RBFBReadbackOk=0`、`RBFBScaledActive=No`。
- **没有回滚，也没有回滚失败**：`RBFBScaledRollbacks=0`、
  `RBFBScaledRollbackFails=0`、`RBFBScaledRestores=0`。
- `RBFBScaledWhy=0` 表示尚未触发写路径错误；`RBFBScaledWriteArmed=Yes` 仅代表
  `-rbgpufbscaledwrite` 已生效，不代表写过寄存器。
- 结论：本次启动未选择 scaled 模式，`setDisplayMode()` 没有进入
  `b3ApplySlot()` 的实际写/读回/回滚代码，B3 硬件写入路径**未被实际执行**。

### 6.2 `RBFBSetTimingCalls > 0` 的解读

- `RBFBSetTimingCalls=1`、`RBFBSetTimingModes=1`、`RBFBSetTimingWhy=0`：
  B3 的 `setDetailedTimings` override 被 OS 调用 1 次，数组含 1 个 timing，
  slot 校验/plan 通过，B3 层返回成功并登记 `RBFBScaledCount=1`、
  `RBFBScaledId0=200`。
- 但 `RBFBSetTimingBaseRet=0xE00002C7`（`kIOReturnUnsupported`）：
  其内部调用的基类 `IOFramebuffer::setDetailedTimings(array)` **拒绝**了该
  timing 数组。因此不是完整的 OS 层接受；`getDisplayModeCount` 观测为 8，
  但 CoreGraphics 列表仍为 7 档，未出现新 scaled 模式。
- `RBFBValidateCalls=2`、`Refused=1`、`DryRuns=0`、`Why=14`
  （`RB_B3_VALIDATE_E_PLAN`）、`Install=0`：最后一次
  `validateDetailedTiming` 收到的是 2560×1600 / scaled 2560×1600 的 1:1
  请求（`ReqW/H=ScaledW/H=2560/1600`）。静态源码中
  `rb_dscl_plan_build` 要求 `src > dst`，1:1 返回 `RB_DSCL_E_RATIO`，
  因而映射为 `RB_B3_VALIDATE_E_PLAN(14)` 并拒绝。由于只保留最后一次计数，
  两次 validate 的调用顺序及各次 payload 无法从本次读数还原。

### 6.3 显示在线与回归

- 显示仍在线：`system_profiler` 显示 `Online: Yes`、Main Display: Yes，
  当前 `2560×1600` 光栅、UI `1280×800 @ 120Hz`。
- 回归键正常：`RBFBAtyShifted=Yes`；`RBFBCurState live=1 refused=0`；
  `RBFBPanelSizeW/H=300/190`、`Why=0`；Amtr/Hubp 计数在增长；
  `RBFBTimingReady=Yes`、`RBFBTimingH/V=2560/1600`、
  `RBFBTimingClock=537394560`。
- 本次未切换显示模式，未改任何配置。

### 6.4 未闭合问题与未知

- 被 `setDetailedTimings` 接受的 slot 0 具体 scaled 尺寸（可能为 2880×1800 或
  其它）在 ioreg 中没有对应属性，无法从运行时读出。
- 基类 `IOFramebuffer::setDetailedTimings` 返回 `kIOReturnUnsupported` 的原因
  未知，且因此 ID 200 未出现在 CoreGraphics 模式列表。
- B3 写路径、读回校验、失败回滚在真实 scaled 模式下是否正常工作，仍完全
  未被硬件执行验证。
- 两次 `validateDetailedTiming` 的先后与各自请求尺寸无法从最终计数还原。

### 6.5 回滚路径

- 本任务未做任何变更，无需回滚。
- 若需回退 B3 行为：移除 boot-args 中 `-rbgpufbscaledwrite` 即可回到
  B2/B1 行为（本次未执行）。

## 7. 子代理结论

- 是否达成阶段目标：**只读运行时验证已完成**。
- B3 硬件路径是否被实际执行：**否（未验证）**。依据：
  `RBFBScaledWrites=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`，且未出现
  可见 scaled 模式；仅 `setDetailedTimings`/`validate` 入口被调用。
- 当前启动安全性：未触发任何 B3 寄存器写入/读回/回滚，无回滚失败，显示在线，
  回归键正常；相对 B2 无新增可见模式，未造成显示退化。
- 不可宣称已支持 1440×900/2880×1800 等额外 HiDPI 缩放档位；B3 仍需在确认
  `RBFBSetTimingBaseRet` 非 `Unsupported` 且真正选中 scaled 模式（触发
  `RBFBScaledWrites>0`、`RBFBReadbackOk>0`、`RBFBScaledActive=Yes`）后重新
  验收。
- 执行签名/日期：Particle-1（子代理） 2026-12-26
