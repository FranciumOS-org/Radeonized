# 总指挥验收报告 — 恢复 3bnd-hx 光标坐标换算

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-raw-cursor-fix-report.md` 及提交 `3dfe771`
基线：`wujie14-680m` @ `ce98617`
范围：根据 raw 诊断恢复坐标换算；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 依据 | raw 数据（1636/1018 ↔ 822/481；3188/1988 ↔ 1600/0）证明输入为 2× backing 坐标 | 通过 |
| 改动正确性 | `setCursorState` 在 scaledActive 时使用 `rb_cursor_scan_coord` 换算 x/y 后再 `rb_cursor_place`；`src_x` 随换算结果；raw 诊断保留；native 路径不变 | 通过 |
| 未越界 | `getInformationForDisplayMode` 的 nominal/flags 仍为 3bnd-hy 回退后状态；未改 HUBP/DPP/OTG/PHY；默认 token 不变 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `14953A61-5B69-3CA5-9291-F2B8EC2F37E2` | 通过 |
| 边界 | 报告明确未实机验证，元数据/Dock/窗口范围问题仍独立 | 通过 |

## 2. 验收结论

**通过（恢复坐标换算的实现/静态验收）。** 诊断证明上一轮回退是误判，
现已恢复 hx 的 backing→scanout 换算；待用户安装新 UUID、选择 1600×1000 后
验证光标能否覆盖完整逻辑区域以及点击是否对齐。不要再次回退此换算，除非
出现新的反证。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
