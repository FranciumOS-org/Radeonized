# 总指挥验收报告 — B3 预装构建只读运行时验证

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-preinstall-runtime-report.md`
基线：`wujie14-680m` @ `7b30174`
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args、未选择模式。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数 | 四个 opt-in token 均在：`-rbgpufbtiming`、`-rbgpufbscaledtiming`、`-rbgpufbscaler`、`-rbgpufbscaledwrite` | 通过 |
| 加载 UUID | AuxKC 中 framebuffer UUID 为 `0CA9A228-B0B8-3CF0-8FD5-E72C0404F4DF`，与预装构建一致 | 通过 |
| 预装结果 | `RBFBPreinstallDone=Yes`、`Why=0`、`RBFBScaledCount=1`、`RBFBScaledId0=200` | 通过 |
| scaled 模式枚举 | CoreGraphics 共 15 个模式，新增 index 7：`1440×900` 逻辑 / `2880×1800` 像素 @ 120 Hz；7 个 native 模式保留 | 通过 |
| 启动安全 | `RBFBScaledWrites=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`、`RBFBScaledRollbacks=0`、`RollbackFails=0`；启动未写任何 B3 寄存器 | 通过 |
| 当前激活 | 仍为 1280×800（2560×1600 @120）；用户尚未选择 scaled 模式 | 记录准确 |
| 回归 | `RBFBTimingReady=Yes`、`RBFBAtyShifted=Yes`、`RBFBAmtrSets=8535`、`RBFBHubpWrites=8535`、`RBFBCurState refused=0`、`RBFBPanelSizeW/H=300/190` | 通过 |
| 边界 | 报告明确未验证 scaled 模式选择后的 HUBP/DPP 写入、读回、回滚 | 通过 |

## 2. 验收结论

**通过（B3 预装与枚举可见性验收）。** B3 预装在启动阶段无损地暴露了 ID 200，
CoreGraphics 已能枚举 `1440×900` 逻辑 / `2880×1800` backing 的 scaled 模式；
启动时没有发生任何寄存器写入，现有显示与全部回归项正常。

下一步才是首次硬件写路径验证：选择该 scaled 模式，观察
`RBFBScaledWrites`、`RBFBReadbackOk`、`RBFBScaledActive`、`RBFBScaledRollbacks/
Fails` 与画面稳定性；此前不得宣称 B3 硬件写路径已验证。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
