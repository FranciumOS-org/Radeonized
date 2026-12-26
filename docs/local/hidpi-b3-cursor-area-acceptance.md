# 总指挥验收报告 — B3 1600×1000 光标区域分析

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-cursor-area-analysis.md`
基线：`wujie14-680m` @ `52843f9`
范围：只读根因分析；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 现象与数据 | 1600×1000/3200×2000 模式 active；`RBFBCurPipe0` 与 `RBFBScaled*` 读数支持；可见区域边界 1280×800 与 0.8 比例吻合 | 通过 |
| 代码证据 | `RBAMDFramebufferCursor.cpp:160-170` 使用 `geoW/geoH` 作为裁剪边界；`getPixelInformation` 对 scaled slot 返回 3200×2000 backing；cursor 位置未做 backing→scanout 换算 | 通过 |
| 根因链 | IOGraphics 以 backing 像素传光标坐标；硬件光标平面不随 DPP DSCL 缩放；x>2560 或 y>1600（逻辑 1280×800）被裁剪/写入越界导致消失 | 通过 |
| 受影响范围 | 仅 cursor 消费者（`setCursorState` / `rb_cursor_place`）；不影响主平面/缩放器/ATY/EDID；native 模式不受影响 | 通过 |
| 最小修复方向 | 按 `geoW/activeW`、`geoH/activeH` 将 backing 坐标换算为扫描坐标后再写入 cursor 位置，并同步 `src_x`；不把光标大小缩放与位置修复混在一起 | 通过 |
| 边界 | 报告明确未实机验证修复，未宣称光标问题已解决；图片大小与 DSCL 的交互列为未知 | 通过 |

## 2. 验收结论

**通过（根因分析）。** 问题可定位到 B3 scaled 模式下的光标坐标没有从
backing 尺寸（3200×2000）换算到扫描尺寸（2560×1600），以及 `geoW/geoH`
裁剪边界错误；并非显示/缩放器回归。下一步应实现坐标换算修复，再按报告
步骤验证 1600×1000 光标可达右下角与 native 回归。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
