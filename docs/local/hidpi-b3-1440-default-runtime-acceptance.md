# 总指挥验收报告 — 1440×900 默认提升后的启动检查

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-1440-default-runtime-report.md`
构建 UUID：`512E6678-CEB5-3DD4-AB6A-72BA7381530B`
基线：`wujie14-680m` @ `0a40e4a`
范围：只读运行时验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 无 diag token | nvram 中无 `-rbgpufb1440diag`，只有四个 B3 token；UUID 与默认提升构建一致 | 通过 |
| 预装 tier | `PreinstallTiers=4`、`Why0/1=0`、`Why2/3=4`、`ScaledCount=2`、`Id0=200`、`Id1=201` | 通过 |
| 模式列表 | 未过滤 CG 枚举包含 1280×800、1440×900 (pixel 2880×1800)、1600×1000 (pixel 3200×2000) | 通过 |
| 当前 1440 | `ActiveIdx=0`、`CapPlanHubpPitch=2879`、`FlipPitch=2880`、`Bad=0`、`Sets=3979`、`WriteOk=1`、`ReadbackOk=1` | 通过 |
| 回归 | `TimingReady=Yes`、`AtyShifted=Yes`、`CurState refused=0`、`PanelSize=300×190` | 通过 |
| show-all 解释 | 2560/2880/3200 属于 backing/pixel 条目，报告已说明正常 | 通过 |

## 2. 验收结论

**通过（1440×900 默认提升运行时验收）。** 在不带 `-rbgpufb1440diag` 的情况下，
1440×900 已作为正常 B3 档位稳定出现在默认列表并正常显示/刷新；1600×1000 与
既有修复无回归。建议后续继续做 1600↔1440 反复切换和长时间稳定性验证。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
