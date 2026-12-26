# 总指挥验收报告 — B3 读回/回滚修复后启动只读检查

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-readback-fix-runtime-report.md`
实现提交：`9cac638`
基线：`wujie14-680m` @ `7fc9186`
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args、未切换模式。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数/UUID | 四个 opt-in token 都在；UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` 与修复构建一致 | 通过 |
| 预装状态 | `PreinstallDone=Yes`、`Tiers=4`、`ScaledCount=2`、`Id0=200`、`Id1=201` | 通过 |
| 模式可见性 | 未过滤 CG 枚举 16 档，包含 `1440×900/2880×1800` 与 `1600×1000/3200×2000`；当前 native 1280×800 | 通过 |
| 启动安全 | `ScaledWrites=0`、`ScaledActive=No`、`RollbackFails=0`、`ScaledWhy=0` | 通过 |
| 回归 | `TimingReady=Yes`、`AtyShifted=Yes`、`AmtrSets/HubpWrites` 增长、`CurState refused=0`、`PanelSize=300×190` | 通过 |
| 验证边界 | 只读阶段，未选择模式，未执行写路径；报告明确未验证修复后的写/回滚 | 通过 |

## 2. 验收结论

**通过（安装后只读检查）。** 新 UUID 已成功加载，预装模式可见、启动无写入、
既有修复无回归。B3 的读回/回滚修复仍需通过受控选择 1600×1000 才能验证；
本轮不宣称硬件写路径通过。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
