# 总指挥验收报告 — 回退 3bnd-hx 光标坐标缩放

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-cursor-revert-report.md` 及回退提交 `c354cd1`
基线：`wujie14-680m` @ `f8a197d`
范围：回退已有光标坐标缩放改动；不包含后续模式元数据修复。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 回退范围 | `git revert 9cdf953` 生成 `c354cd1`，仅还原 `RBAMDFramebufferCursor.cpp`、`rb_cursor.h`、`cursor_test.c`、3bnd-hx JOURNAL；其他 B3/EDID/ATY 修复未受影响 | 通过 |
| 当前行为 | `setCursorState()` 回到 hx 前：原始 x/y 交给 `rb_cursor_place(... geoW, geoH ...)`，无 0.8 缩放 | 通过 |
| 测试/构建 | `make hosttest` 全通过；`make fbkext` 成功 UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` | 通过 |
| 文档/边界 | 回退报告明确说明只解决 hx 错误缩放，未解决 scaled mode nominal/HiRes 元数据与窗口逻辑范围问题 | 通过 |
| 硬件安全 | 未改 HUBP/DPP 写路径、未安装/加载 kext、未改 boot-args | 通过 |

## 2. 验收结论

**通过（回退验收）。** 已按批准撤回造成坐标二次缩放的 3bnd-hx 提交；
回退可恢复光标移动范围，但分析文档指出的更上层问题——scaled mode 的
`nominalWidth/Height` 仍按 backing 3200×2000 报告且 HiRes 标志未置位——
仍需后续单独修复并实机验证。用户安装 `6FD45046...` 构建后先确认光标
不再被额外限制/点击错位，再进入元数据修复。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
