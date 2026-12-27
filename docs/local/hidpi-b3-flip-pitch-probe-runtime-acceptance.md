# 总指挥验收报告 — flip pitch 探针现场检查

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-flip-pitch-probe-runtime-report.md`
构建 UUID：`83AEA7DA-2BF4-3E4A-8124-C09FEC58AD3F`
基线：`wujie14-680m` @ `5d6ac81`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 1600 模式 | `FlipPitch=3200`、`PitchExp=3200`、`Sets=1674`、`Bad=0`、`ActiveIdx=1` | 通过 |
| 1440 模式 | `FlipPitch=3200`、`PitchExp=3200`、`Sets=2263`、`Bad=0`、`ActiveIdx=0`，屏幕花屏 | 通过 |
| 关键发现 | 1440 花屏时实际 flip 资源 pitch 仍为 3200，与期望 2880 不符；探针 Exp 也被算为 3200，报告明确其采样/索引歧义，不把 Bad=0 当行距正确 | 通过 |
| 安全 | 用户已删除 `-rbgpufb1440diag` 并重启，1440 默认禁用 | 通过 |
| 边界 | 未宣称修复 1440；明确指出下一步需修复探针期望值并用同刻 RBFBCap 交叉确认 | 通过 |

## 2. 验收结论

**通过（现场检查报告验收）。** 探针显示 1440 花屏时 WindowServer 的实际
flip pitch 仍停留在 3200，说明可能是 2880 表面未重建或探针期望值/索引采样
问题；`FlipPitchExp` 的歧义需先修复后再作最终结论。1440 继续保持禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
