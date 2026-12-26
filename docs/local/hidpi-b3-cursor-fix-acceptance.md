# 总指挥验收报告 — B3 光标坐标换算修复（3bnd-hx）

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-cursor-fix-report.md` 及提交 `9cdf953`
基线：`wujie14-680m` @ `113335b`
范围：scaled 模式下光标坐标从 backing 换算到 scanout；不含实机验证与光标尺寸调整。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 根因修复 | `rb_cursor_scan_coord()` 按 `geoW/geoH` 与 scaled slot backing 尺寸换算；`setCursorState()` 仅在 `scaledActive` 且 slot 有效时换算，native 路径不变 | 通过 |
| 坐标边界 | `rb_cursor_place` 仍按 `geoW/geoH` 裁剪；`src_x` 使用换算后的 `scan_x`，`CURSOR_DST_OFFSET` 正确 | 通过 |
| 硬件安全 | 只改光标位置计算；未改 cursor 图像尺寸/class、HUBP/DPP 写入、无新寄存器写路径；默认行为不变 | 通过 |
| 保留行为 | 未改 `getPixelInformation`、ATY、EDID、B3 模式表；native 1280×800/2560×1600 原样 | 通过 |
| 测试/构建 | `make hosttest` 全部通过；break-it 返回恒等时出现 7 条真实 `FAIL cursor:`，恢复后通过；`make fbkext` 成功 UUID `9DF3CCD4-197F-3407-8C32-3778D43A8DC7` | 通过 |
| 边界 | 报告明确未实机验证；光标视觉尺寸 64→约 51px 的缩放问题未处理并留档 | 通过 |

## 2. 验收结论

**通过（修复实现/静态验收）。** 光标坐标已按 backing→scanout 比例换算，
解决了 1600×1000 scaled 模式下超过 1280×800 区域后光标消失的根因。
下一步需用户安装新 UUID 并切换到 1600×1000，实机验证光标全区域可见、
可点击，同时确认 native 模式无回归；光标视觉大小问题如需处理另立任务。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
