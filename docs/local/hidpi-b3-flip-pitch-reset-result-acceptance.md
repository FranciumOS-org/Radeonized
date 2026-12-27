# 总指挥验收报告 — flip pitch 重置后 1440 现场结果

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-flip-pitch-reset-result-report.md`
构建 UUID：`C459A25F-6357-3F6F-B696-60B35855260C`
基线：`wujie14-680m` @ `7d132ad`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 重置效果 | `FlipPitchSets=2837`、`ActiveIdx=0`，计数为新模式后的 flip | 通过 |
| 异常发现 | `PitchExp=3200`、`Pitch=3200`，说明当前 active slot 0 为 3200 宽（并非 1440 的 2880）；报告未据此刻意推断 WindowServer 未重建表面 | 通过 |
| 需补诊断 | 要求同 boot 抓取 `ScaledDiag1440/PreinstallTiers/Count/Id0/1/CapPlanHubpPitch` 以验证 slot 映射 | 通过 |
| 安全 | 用户已删除 diag token 并重启；1440 默认禁用 | 通过 |
| 边界 | 未宣称 1440 修复；指出这是前置的 slot/ID 映射问题 | 通过 |

## 2. 验收结论

**通过（现场检查报告验收）。** 重置逻辑生效，但本轮选择 1440 后 active
slot 0 仍为 3200 宽，需先排查 `-rbgpufb1440diag` 是否使 2880 tier 位于
slot 0（及是否被 setDetailedTimings/启动覆盖）。在映射确认前，不能用本轮
flip pitch 数据确认 WindowServer 表面行距假说。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
