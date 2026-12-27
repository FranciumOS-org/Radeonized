# 总指挥验收报告 — 1440 模式下 flip 计数为零的现场检查

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-flip-zero-result-report.md`
构建 UUID：`C459A25F-6357-3F6F-B696-60B35855260C`
基线：`wujie14-680m` @ `f7e8886`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| slot 映射 | 1440 时 `ScaledActiveIdx=0`、`CapIdx=0`、`CapPlanHubpPitch=2879`（2880 宽），1600 时 `CapIdx=1`、pitch=3199 | 通过 |
| flip 结果 | 1440 后重置的 `PitchSets=0`、Pitch/PitchExp=0；1600 时正常模式有计数 | 通过 |
| 结论修正 | 报告没有沿用“pitch=3200 说明表面未重建”的旧推断，明确 3200 来自 1600 阶段 flip | 通过 |
| 安全 | 1440 保持禁用，用户已移除 diag token 并重启；1600 默认路径不变 | 通过 |
| 边界 | 未宣称 1440 修复；将下一步定位为 WindowServer/模式切换日志检查 | 通过 |

## 2. 验收结论

**通过（现场检查报告验收）。** 1440 选择后 slot 映射其实正确（slot 0、
2880 宽），但 flip 事务完全停止（`PitchSets=0`），因此当前问题是模式切换/
合成器未继续翻转，而非已证的 flip 行距错配。1440 继续保持禁用；下一步需
检查 WindowServer/IOAccelerator 在切换时的模式请求状态或日志。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
