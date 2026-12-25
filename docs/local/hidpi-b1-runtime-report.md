# 子代理执行报告 — HiDPI B1 实机运行时验证

> 执行说明：子代理因上游免费模型限流无法启动，本任务按同一清单由总指挥代行完成；
> 报告按 `docs/local/subagent-report-template.md` 落盘。

## 1. 任务与阶段

- 阶段：B1（只读 native detailed timing）运行时验证
- 实现提交：`210e5c1`
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-scaled-tiers-design.md`

## 2. 运行时证据（只读命令）

### 2.1 启动参数与加载产物

```text
$ nvram boot-args | tr ' ' '\n' | grep -E 'rbgpu|rbgpufb|rbgpuno'
rbgpuvblhz=119854
-rbgpufbtiming
```

```text
$ kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i rembrandt
com.rembrandtgpu.fb 2.0.1 /Library/Extensions/RBAMDFramebuffer.kext
(F2F9DE60-08F5-3934-B0EC-4AC015C6EF9D)
```

UUID 与 B1 构建产物完全一致；boot-args 已包含 `-rbgpufbtiming`。

### 2.2 RBAMDFramebuffer 读数

```text
RBFBTimingArmed      = Yes
RBFBTimingReady      = Yes
RBFBTimingConvertWhy = 0
RBFBTimingWhy        = 0
RBFBTimingAsks       = 14
RBFBTimingValid      = 8
RBFBTimingH          = 2560
RBFBTimingV          = 1600
RBFBTimingClock      = 537000001
```

其余回归键：

```text
RBFBPanelSizeW       = 300
RBFBPanelSizeH       = 190
RBFBPanelSizeWhy     = 0
RBFBCurState         = on=1 reserved=1 live=0 why=0 images=284 written=284 refused=0 ...
RBFBAmtrSets         = 42862
RBFBHubpWrites       = 42864
RBFBAtyShifted       = Yes
```

### 2.3 模式列表

只读 Swift/CoreGraphics 枚举：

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

`system_profiler`：`AMD Radeon 680M`、Metal 3、2560×1600、
UI looks like 1280×800 @ 120.00Hz、Main Display Online。

## 3. 与设计的一致性

| 检查 | 设计预期 | 实际 | 结论 |
|---|---|---|---|
| `RBFBTimingReady` | Yes | Yes | 符合 |
| `RBFBTimingConvertWhy` | 0 | 0 | 符合 |
| `RBFBTimingH/V` | 2560/1600 | 2560/1600 | 符合 |
| `RBFBTimingClock` | 约 537 MHz | 537,000,001 Hz | 符合 |
| `RBFBTimingAsks/Valid` | 被调用且成功 | 14 / 8 | 符合 |
| 模式列表 | 不新增任何档位 | 7 档，全部 2560×1600 | 符合 |
| 3bnd-hn/ho 回归 | 不退化 | `AtyShifted=Yes`、`AmtrSets/HubpWrites` 增长、物理尺寸 300×190 | 符合 |
| B1 只读 | 无寄存器写入 | 代码无写路径；本次仅读 | 符合 |

## 4. 风险与遗留

- 本次仅验证 B1 只读接口；B2/B3 尚未实现，不应宣称已支持 1440×900 等
  额外 HiDPI 缩放档位。
- `RBFBCurState live=0` 是采样时鼠标未移动的快照，`reserved=1` 且无 refusal，
  与本修复无关。
- 未验证 60 Hz 模式下 `getTimingInfoForDisplayMode` 的拒绝路径运行时读数；
  仅 hosttest 覆盖。

## 5. 子代理结论

- 是否达成阶段目标：是，B1 只读 detailed timing 在实机被调用并返回正确 native 值。
- 是否可进入下一阶段：待总指挥验收后可进入 B2 设计/实现。
- 执行代行签名/日期：总指挥 2026-12-25
