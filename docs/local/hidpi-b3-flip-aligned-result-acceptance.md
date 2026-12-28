# 总指挥验收报告 — 对齐 stride 后 flip pitch 实测结果

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-flip-aligned-result-report.md`
构建 UUID：`D1225267-73E7-3670-99A9-33FD2666D561`
基线：`wujie14-680m` @ `d2bbc9c`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 1600 基线 | `FlipPitch=3200`、`PitchExp=3200`、`Bad=0`、`Sets=780` | 通过 |
| 1440 实测 | `FlipPitch=2880`、`PitchExp=2944`、`Bad=23`、`Sets=23`、`ActiveIdx=0`，仍有 23 次 flip | 通过 |
| 关键判断 | WindowServer 实际提交的 flip 面仍是 2880 行距，而驱动报告对齐 2944 并写 HUBP pitch 2943；两者不一致是当前花屏直接原因 | 通过 |
| 改进事实 | 512B 对齐让事务提交成功、amtr 恢复；1600 路径无变化；切回 1600 后桌面/鼠标正常 | 通过 |
| 安全 | 1440 默认禁用；用户已删除 diag token 并重启；未改硬件写集 | 通过 |

## 2. 验收结论

**通过（对齐 stride 实测报告验收），1440 仍未修复。** 实测证明对齐
`bytesPerRow` 仅使事务通过，实际 WindowServer flip 行距仍为 2880；当前写入
HUBP pitch=2943 与实际面 2880 不匹配。下一步建议保持报告对齐 bytesPerRow
通过事务，同时将 HUBP pitch 恢复为 2879 的受控实验；或查清如何让
WindowServer 真正使用 2944 stride。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
