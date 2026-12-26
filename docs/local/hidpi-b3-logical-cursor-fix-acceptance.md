# 总指挥验收报告 — B3 scaled mode 逻辑尺寸与 HiDPI 标志修复

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-logical-cursor-fix-report.md`
基线：`wujie14-680m` @ `b70a368`
范围：scaled mode 元数据修复/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 修复落点 | `RBAMDFramebuffer.cpp` 的 `getInformationForDisplayMode` 与 `validateDetailedTiming` 全描述路径：nominal 改为 `scaled_w/2`、`scaled_h/2`，scaled 模式置 HiRes 位 | 通过 |
| 未扩大范围 | 未改 `getPixelInformation` 的 backing 尺寸、mode ID、光标坐标公式、B3 写路径、native 模式或默认 token | 通过 |
| 与现象匹配 | 原 nominal=backing 3200×2000 与缺少 HiRes 标志导致窗口/光标逻辑范围仍像 1280×800；改为 1600×1000 + HiRes 与 `NSScreen` 逻辑尺寸一致 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `52DB1F70-3A63-3E89-B4DB-B8C4B326FF8B` | 通过 |
| 边界 | 报告明确未实机验证；未宣称光标已修复；保留坐标空间诊断下一步 | 通过 |

## 2. 验收结论

**通过（实现/静态验收）。** 逻辑 nominal 与 HiRes 标志已按分析修正，且无硬件
写路径变化。下一步需用户安装新 UUID 并在 1600×1000 模式验证窗口最大化、
Dock 位置、光标全区域可达与点击命中；如仍异常，按分析先采集 raw cursor
坐标，不要再次盲加缩放。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
