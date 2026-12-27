# 总指挥验收报告 — B3 raw cursor 坐标诊断分析

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-raw-cursor-diagnostic-analysis.md`
基线：`wujie14-680m` @ `fe7d167`
范围：分析报告验收；本轮未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| raw 数据比例 | 中心 raw 1636/1018 对 AppKit 822/481 约为 2×；右下 raw 3188/1988 对逻辑 1600/0 约为 2× | 通过 |
| 坐标空间判定 | `setCursorState` 收到的是 3200×2000 backing 像素，不是逻辑 1600×1000；报告据此推导正确 | 通过 |
| 裁剪证据 | `RBFBCurPipe0.pos=0x09e00634` 停在 2528×1588（上次有效值），说明 raw 3188/1988 被 `rb_cursor_place` 2560×1600 边界拒绝并 `curHwOff()` | 通过 |
| 对 3bnd-hx 的结论 | 指出 hx 的 backing→scanout 0.8 方向正确，回退是因为同时混入 3bnd-hy 元数据回归导致的错判；建议恢复 hx 换算、保持 hy 回退 | 通过 |
| 修复方向 | 只对 scaledActive 使用 `geoW/scaled_w` 换算并进入 `rb_cursor_place`；验证 raw 3188/1988 → scan 2550/1590 可被接受 | 通过 |
| 边界 | 明确光标图片尺寸、WindowServer 逻辑坐标系仍待单独验证；未宣称已修复 | 通过 |

## 2. 验收结论

**通过（分析报告验收）。** 采集数据明确证明 IOGraphics 传入的是 backing
坐标，3bnd-hx 的坐标换算方向正确，当前没有换算的状态必然把光标限制在
2560×1600/2 = 1280×800 的逻辑区域。下一步应按本报告恢复坐标换算（撤销 hx
回退）、保留 3bnd-hy 回退，并先做 1600×1000 下 raw→scan 的实机验证。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
