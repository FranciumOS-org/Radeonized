# 总指挥验收报告 — B3 光标双重缩放修复（3bnd-ib）

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-cursor-double-scale-fix-report.md` 及提交 `b7f9cf6`
基线：`wujie14-680m` @ `1308b8f`
范围：实现/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 根因匹配 | 分析证明 raw 为 backing 2×，hx 的 0.8 与 DPP 的 0.8 叠加导致可见范围止于 1280×800；修复按正确方向移除预缩放 | 通过 |
| 实现正确性 | `setCursorState` 直接用 raw x/y，`scaledActive` 时以 scaled slot 3200×2000 作为 `rb_cursor_place` 裁剪边界；`src_x` 保持 raw；native 路径仍 2560×1600 | 通过 |
| 硬件边界 | 未改 HUBP/DPP/OTG 写入路径与默认 token；raw 诊断保留 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `FBCA0B74-254D-3163-95E7-762F3E59050C` | 通过 |
| 边界 | 报告明确未安装实机验证，并保留窗口逻辑范围问题待后续观察 | 通过 |

## 2. 验收结论

**通过（实现/静态验收）。** 已按数据支持的根因去掉重复的 0.8 坐标缩放，
并以 scaled backing 尺寸作为光标裁剪边界；待用户安装新 UUID 后验证
1600×1000 下 raw 3188,1988 可被接受、光标覆盖全屏且点击命中一致。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
