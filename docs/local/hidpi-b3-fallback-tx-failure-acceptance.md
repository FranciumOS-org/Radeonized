# 总指挥验收报告 — 1440 模式 Display Pipe 事务提交失败

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-fallback-tx-failure-report.md`
构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
基线：`wujie14-680m` @ `bdfd058`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 显示状态 | `CGDisplayIsOnline=1`、当前模式 1440×900 / pixel 2880×1800、NSScreen 1440×900 backing 2.0 | 通过 |
| WindowServer 错误 | 明确出现 `DisplaySurface Size: (2880x1800) Format:BGRA` 与 `Fallback GPU Display Pipe transaction submission failed`，重复出现 | 通过 |
| 驱动侧一致 | `ModeLastRet=0`、`ModeLastAsked=200`、`CapPlanPitch=2879`、`AmtrSetsSinceApply=0` | 通过 |
| 结论修正 | 不再把问题归因于显示离线、slot 映射或 flip pitch；定位到后续 Display Pipe 事务未能到达驱动 | 通过 |
| 安全 | 1440 保持禁用；用户已删除 diag token 并重启 | 通过 |

## 2. 验收结论

**通过（Display Pipe 事务失败现场报告验收）。** 1440 模式下 CoreDisplay/
WindowServer 在线且模式正确，但 2880×1800 BGRA DisplaySurface 的 GPU 事务
提交反复失败，驱动侧从未收到 amtr 事务；这是当前 1440 花屏的直接原因。
1440 继续保持禁用；下一步应定位 GPU/accelerator 侧对 2880×1800
DisplaySurface 事务的拒绝/失败路径（包括 setAttribute 之前或 amtr 之前）。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
