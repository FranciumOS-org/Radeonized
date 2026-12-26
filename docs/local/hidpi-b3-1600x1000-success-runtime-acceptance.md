# 总指挥验收报告 — B3 1600×1000 受控切换复测成功

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-1600x1000-success-runtime-report.md`
构建 UUID：`6FD45046-6349-3C7A-A976-7664177CA9B1`
基线：`wujie14-680m` @ `851679a`
验证方式：只读检查用户在系统设置中选择 1600×1000 后的状态。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 当前模式 | CG/系统显示为 1600×1000 逻辑 / 3200×2000 backing @ 120Hz，主屏 Online | 通过 |
| 写路径 | `RBFBScaledWrites=1`、`RBFBScaledWriteOk=1`、`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=1` | 通过 |
| 读回/回滚 | `RBFBReadbackOk=1`、`RBFBScaledWhy=0`、`RBFBScaledRollbackFails=0`、`RBFBScaledRollbacks=0` | 通过 |
| 回归 | `RBFBAtyShifted=Yes`、`RBFBCurState refused=0`、`RBFBPanelSize=300×190`、`RBFBTimingReady=Yes`、Amtr/Hubp 计数正常 | 通过 |
| 边界 | 仅验证 1600×1000；未验证 1440×900、恢复 native 或更长时间稳定性 | 记录准确 |

## 2. 验收结论

**通过（1600×1000 B3 首次硬件写路径验证）。** 上一轮修复的读回/回滚逻辑
已在实机生效：HUBP/DPP 写入成功、读回成功、模式 active，回滚计数为 0，
显示为 1600×1000 @120，无黑屏。仍需继续做 1440×900 与恢复 native 的
切换验证及稳定性观察，在确认前不得默认开启或宣称完整档位全部验证。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
