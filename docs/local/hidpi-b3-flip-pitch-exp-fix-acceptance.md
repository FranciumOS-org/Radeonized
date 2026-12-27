# 总指挥验收报告 — flip pitch 探针歧义修复（3bnd-ij）

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-flip-pitch-exp-fix-report.md` 及提交 `78f5852`
基线：`wujie14-680m` @ `63dadbe`
范围：探针计数按模式重置的实现/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 改动范围 | 仅在 `b3ApplySlot` 成功时清零四个 `amtrFlip*` 探针字段；未改 flip 逻辑、寄存器写路径和默认 token | 通过 |
| 诊断目的 | 避免把 1600 模式的 flip pitch 读数误当成 1440 模式读数；可在下一次测试明确判断 1440 后是否发生 flip | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `C459A25F-6357-3F6F-B696-60B35855260C` | 通过 |
| 边界 | 未安装/未改 boot-args；未宣称 1440 修复；1440 仍默认禁用 | 通过 |

## 2. 验收结论

**通过（探针歧义修复的实现/静态验收）。** 重置后可以清晰区分“1440 模式下无
flip”与“发生 flip 但实际 pitch 仍为 3200”，据此决定行距假说是否成立。
下一步由用户安装新 UUID、复现 1440 并读取 `RBFBAmtrFlipPitchSets/Pitch/PitchExp`。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
