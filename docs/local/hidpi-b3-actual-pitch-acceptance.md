# 总指挥验收报告 — 1440×900 保持对齐 bytesPerRow、HUBP pitch=2880

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-actual-pitch-report.md` 及提交 `ca1a1f9`
基线：`wujie14-680m` @ `b766c35`
范围：受控 pitch 实验实现/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 修改范围 | HUBP pitch 恢复为 `src_w - 1`；`getPixelInformation` 保持 512B 对齐 bytesPerRow；探针 Exp 改回 2880/3200 | 通过 |
| 与实测一致 | 实测 WindowServer flip pitch=2880；本次让 HUBP pitch=2879 与其一致，同时 bytesPerRow=11776 维持事务通过 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `6622B3B9-7268-38F5-A706-0FE696D9637F` | 通过 |
| 安全 | 1440 仍默认禁用；无非法写集；未安装/不改 boot-args | 通过 |
| 边界 | 未宣称 1440 修复，报告明确失败后采集与移除 diag token | 通过 |

## 2. 验收结论

**通过（受控 pitch 实验实现/静态验收）。** 本实验验证“WindowServer 实际
2880 行距 + 对齐 bytesPerRow 通过事务”的组合；下一步由用户安装新 UUID 并
复测 1440，确认花屏是否消失。若仍花屏，则问题进一步收窄到 DPP viewport/ratio
或其它内容布局因素。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
