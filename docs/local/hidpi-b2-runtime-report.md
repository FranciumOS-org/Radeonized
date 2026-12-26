# 子代理执行报告 — HiDPI B2 实机运行时验证

> 执行说明：子代理因上游免费模型限流无法启动，本任务按同一清单由总指挥代行完成；
> 报告按 `docs/local/subagent-report-template.md` 落盘。

## 1. 任务与阶段

- 阶段：B2（validateDetailedTiming dry-run）运行时验证
- 实现提交：`79934a5`
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-scaled-tiers-design.md`

## 2. 运行时证据（只读命令）

### 2.1 启动参数与加载产物

```text
$ nvram boot-args | tr ' ' '\n' | grep -E 'rbgpu|rbgpufb'
rbgpuvblhz=119854
-rbgpufbtiming
-rbgpufbscaledtiming
-rbgpufbscaler
```

```text
$ kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i rembrandt
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(579AD91A-8098-34C8-99C2-65CD408F0026)
```

UUID 与 B2 构建产物一致。

### 2.2 RBAMDFramebuffer 读数

```text
RBFBTimingArmed        = Yes
RBFBTimingReady        = Yes
RBFBTimingConvertWhy   = 0
RBFBTimingWhy          = 0
RBFBTimingAsks         = 14
RBFBTimingValid        = 8
RBFBTimingH            = 2560
RBFBTimingV            = 1600
RBFBTimingClock        = 537094157

RBFBScalerArmed        = Yes
RBFBScalerPublished    = Yes
RBFBScalerMaxW         = 5120
RBFBScalerMaxH         = 3200

RBFBValidateArmed      = Yes
RBFBValidateCalls      = 2
RBFBValidateRefused    = 0
RBFBValidateDryRuns    = 2
RBFBValidateWhy        = 101
RBFBValidateLayout     = 2        # 0xcc full IOFBDisplayModeDescription
RBFBValidateReqW       = 2560
RBFBValidateReqH       = 1600
RBFBValidateScaledW    = 2560
RBFBValidateScaledH    = 1600
RBFBValidateInsetH     = 0
RBFBValidateInsetV     = 0
RBFBValidateFlags      = 0
RBFBValidateInstall    = 0

RBFBPanelSizeW         = 300
RBFBPanelSizeH         = 190
RBFBPanelSizeWhy       = 0
RBFBCurState           = on=1 reserved=1 live=0 why=0 images=180 written=180 refused=0 ...
RBFBAmtrSets           = 15465
RBFBHubpWrites         = 15466
RBFBAtyShifted         = Yes
```

### 2.3 模式列表

```text
count=7
2560x1600 pixel 2560x1600 120.0Hz
2560x1600 pixel 2560x1600 100.0Hz
2560x1600 pixel 2560x1600 90.0Hz
2560x1600 pixel 2560x1600 75.0Hz
2560x1600 pixel 2560x1600 60.0Hz
2560x1600 pixel 2560x1600 50.0Hz
2560x1600 pixel 2560x1600 48.0Hz
```

`system_profiler`：AMD Radeon 680M、Metal 3、2560×1600、
UI looks like 1280×800 @ 120.00Hz、Main Display Online。

## 3. 与设计的一致性

| 检查 | 预期 | 实际 | 结论 |
|---|---|---|---|
| B2 校验被执行 | 可能 calls > 0 | calls=2、dry runs=2、layout=2 | 已执行 |
| OS 传参布局 | 全量 `IOFBDisplayModeDescription` | Layout=2 (0xcc) | 符合 |
| 请求的 raster | native 2560×1600 | ReqW/H=2560/1600、ScaledW/H=2560/1600 | 符合 |
| 干跑不安装 | 任何情况 `Install=0`，始终返回 unsupported | `Install=0`，Why=101（全部纯检查通过但不授权） | 符合 |
| 模式列表 | 不新增档位 | 仍 7 档，全部 2560×1600 | 符合 |
| 回归 | 光标/ATY/显示管线/EDID 不退化 | `AtyShifted=Yes`、`AmtrSets/HubpWrites` 增长、`PanelSize=300×190`、`CurState refused=0` | 符合 |

## 4. 风险与遗留

- B2 仅为 dry-run。`RBFBValidateWhy=101` 表示纯校验全部通过（当前 OS 请求的
  scaled 尺寸与 native 相同），但 `validateDetailedTiming` 仍返回
  `kIOReturnUnsupported`，所以没有安装任何新档位。不能据此宣称已支持
  1440×900 等额外缩放档位。
- `RBFBValidateScaledW/H=2560/1600` 说明本次系统发起的 preflight 是原生尺寸
  的 timing；尚未观察到 2880×1800 等真正 scaled 请求。
- B3（setDetailedTimings 成功、HUBP viewport/pitch、DPP DSCL 写入、回滚）
  尚未实现。

## 5. 子代理结论

- 是否达成阶段目标：是。B2 validate 被真实调用并按干跑策略拒绝安装，系统无回归。
- 是否可进入下一阶段：B3 前需先设计/验证真实 scaler 写入路径与回滚，不能直接
  开启模式安装。
- 执行代行签名/日期：总指挥 2026-12-26
