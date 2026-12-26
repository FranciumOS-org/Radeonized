# 总指挥验收报告 — B3 scaled 模式 CoreGraphics 可见性修复

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-visible-fix-report.md` 及提交 `ab387d0`
基线：`wujie14-680m` @ `e329cac`
范围：最小标志位修复/静态验收；不含实机枚举与硬件写验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 改动范围 | 仅修改 `rb_b3_mode_flags()` 去掉 `0x200u` NotPreset 位，并更新 hosttest 断言；未改 mode ID/计数/getter/PI/nominal | 通过 |
| 默认边界 | 仅影响 B3 预装 scaled 模式；四个 opt-in token 关闭时默认行为不变；无启动寄存器写 | 通过 |
| 回归风险判断 | B3 flags 变为 `Valid|Safe[+ValidForHiRes]`，与 native 模式一致；没有新增 Default 标志；未改动 B1/B2 | 通过 |
| 测试/构建 | `make hosttest` 全部通过；break-it 恢复 NotPreset 时出现 3 处真实 FAIL 后恢复通过；`make fbkext` 成功 UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1` | 通过 |
| 证据边界 | 报告明确尚未实机验证 CG 枚举；未宣称硬件写路径已验证；保留 `tools/modeset.m` 未提交 | 通过 |

## 2. 验收结论

**通过（可见性修复的实现/静态验收）。** 本次去掉 NotPreset 标志是针对 CG
列表过滤的最小化修复，hosttest 与构建通过。仍需用户实机安装新 UUID 后做只读
枚举，确认 1440×900 与 1600×1000 scaled 模式出现在 CoreGraphics 列表；
若仍不出现，应保留读数并继续定位，不得进入模式选择或硬件写验证。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
