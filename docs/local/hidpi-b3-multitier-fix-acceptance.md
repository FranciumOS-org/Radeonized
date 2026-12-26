# 总指挥验收报告 — HiDPI B3 多档预装可见性归因（3bnd-hv）

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-multitier-fix-report.md` 及提交 `3e1ff4c`
基线：`wujie14-680m` @ `d465c4c`
范围：归因报告 + getter 合同 hosttest 锁定；不含模式选择/硬件写验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 根因归因 | kext 的 `getDisplayModes/getInformationForDisplayMode/getPixelInformation` 在单档与多档下代码逐字节一致；两槽均对外正确报告（ID 200/201、nominal=backing、bytesPerRow=backing*4、timing active=2560×1600 / scaled=backing） | 通过 |
| 默认 CG 过滤 | CoreGraphics 默认枚举只返回 7 个 native 模式；`kCGDisplayShowDuplicateLowResolutionModes` 过滤未被设置的查询会隐藏 HiDPI/scaled 记录，不是 kext 缺陷 | 通过 |
| 实机补充验证（总指挥只读复核） | 带 `kCGDisplayShowDuplicateLowResolutionModes=true` 的 `CGDisplayCopyAllDisplayModes` 返回 16 档，包含 `1440×900 pixel 2880×1800` 与 `1600×1000 pixel 3200×2000`（均 120Hz，flags=0x3），native 7 档保留 | 通过 |
| 代码/测试 | 仅改 `tools/hosttest/b3_test.c` 与 `docs/JOURNAL.md`；`make hosttest` 全通过；break-it 16 条真实 FAIL 后恢复通过；`make fbkext` UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1` | 通过 |
| 边界 | 未改 kext，无硬件写；未选模式；保留未提交 `tools/modeset.m` | 通过 |

## 2. 验收结论

**通过（归因与 getter 合同验收）。** 多档预装内部正确且 CoreGraphics 在
未过滤枚举下确实能看到 1440×900 与 1600×1000；默认列表差异来自 CG 的
`kCGDisplayShowDuplicateLowResolutionModes` 过滤，而非本仓库 bug。两个 scaled
模式已具备可见性，下一步可在用户确认系统设置显示后，再进入模式选择与 B3
硬件写路径验证；在此之前仍不得宣称已支持额外 HiDPI 档位。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
