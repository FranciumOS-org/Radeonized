# 总指挥验收报告 — 1600×1000 桌面/光标映射错位分析

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-cursor-mismatch-analysis.md`
基线：`wujie14-680m` @ `9415ef8`
范围：只读根因分析；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 运行时证据 | 当前 `CGDisplayMode` 1600×1000/3200×2000；`NSScreen.frame` 1600×1000/backing 2.0；`RBFBScaledActive=Yes`、`ScaledWriteOk=1`、`ReadbackOk=1` | 通过 |
| 3bnd-hx 影响 | `rb_cursor_scan_coord(x, geoW, scaled_w)` 把坐标乘 0.8；若 IOGraphics 传逻辑 1600 坐标，则运动范围变为 1280×800，与用户现象吻合 | 通过（需诊断确认坐标空间） |
| 模式元数据 | 当前 scaled slot 的 nominal 报告为 backing 3200×2000，且未置 HiRes 位；这会使窗口管理器的逻辑范围与 CG 模式不一致 | 通过（记录准确） |
| 关联范围 | 报告将问题定位到 cursor 坐标空间与 scaled mode nominal/flags，未归因到 HUBP/DPP 写路径 | 通过 |
| 未知项 | 明确 IOGraphics 传入坐标空间、HiRes 标志语义、cursor 图片尺寸均需进一步诊断 | 通过 |
| 结论边界 | 未将推测写成已证事实；给出先回退/诊断、修正逻辑/像素元数据的顺序 | 通过 |

## 2. 验收结论

**通过（分析报告验收）。** 报告给出两条可验证的根因链：hx 的 0.8 坐标缩放
可能是点击错位与光标范围限制的直接原因；scaled mode 的 nominal/逻辑尺寸与
HiRes 标志不一致可解释窗口最大化和 Dock 仍按 1280×800 行为。尚未进行实机
诊断/修复；应由下一轮先加 raw cursor 坐标诊断并修正模式元数据，再验证
最大化、Dock、点击命中与光标右下角可达性。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
