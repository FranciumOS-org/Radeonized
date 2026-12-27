# 总指挥验收报告 — 禁用 1440 档后启动只读检查

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-disable-runtime-report.md`
实现提交：`83e2081`
基线：`wujie14-680m` @ `f2e096c`
范围：只读运行时验收；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 加载 UUID | `5C02C8F2-9D00-33BF-A4A5-A88DD4195419`，与禁用 1440 构建一致 | 通过 |
| 预装状态 | `PreinstallTiers=3`、`Why0=0`、`Why1=4`、`Why2=4`、`ScaledCount=1`、`ScaledId0=200` | 通过 |
| 系统设置 | 只有 1280×800 与 1600×1000；1440×900 不再出现；CG 未过滤枚举 15 档（7 个 1280×800、1600×1000） | 通过 |
| 1600 档工作 | 当前 1600×1000、`ScaledActiveIdx=0`、`WriteOk=1`、`ReadbackOk=1`、`ScaledWhy=0` | 通过 |
| 回归 | `TimingReady=Yes`、`AtyShifted=Yes`、`CurState refused=0`、`PanelSize=300×190`、Online | 通过 |

## 2. 验收结论

**通过（禁用 1440 档后的运行时验收）。** 1440×900 已从预装与系统设置中移除；
仅剩 1600×1000 scaled 档并保持写入/读回/显示正常。后续若恢复 1440，必须先
实现并验证 9:8 的 DSCL 系数表，不可直接改回 tier 列表。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
