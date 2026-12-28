# 总指挥验收报告 — 1440×900 512B 对齐 stride 实验现场

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-1440-stride-result-report.md`
构建 UUID：`6CB3A0AF-6388-33FD-A24C-3FC4C8D62270`
基线：`wujie14-680m` @ `e33e23c`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 1600 基线 | `ActiveIdx=1`、`CapPlanHubpPitch=3199`、`VpDimC=131075200`；切回 1600 后桌面/鼠标正常 | 通过 |
| 1440 对齐生效 | `CapIdx=0`、`CapPlanHubpPitch=2943`（0xB7F）、`VpDimC=117967680`、`ActiveIdx=0` | 通过 |
| 事务恢复 | `AmtrSetsSinceApply=29`、`AmtrSets=2009`；WindowServer 不再出现 `Fallback GPU Display Pipe transaction submission failed` | 通过 |
| 画面 | 1440 仍花屏；但切回 1600 后不再冻结 | 通过 |
| 结论 | 对齐解决事务提交失败；剩余问题在画面布局/缩放语义（2944 对齐面 vs 2880 viewport） | 通过 |

## 2. 验收结论

**通过（对齐实验结果现场验收）。** 512B 对齐 stride 已使 1440 重新获得
amtr/Display Pipe 事务并消除此前的事务提交失败；但 1440 仍然花屏，问题
从“没有帧”推进到“有帧但内容/布局不正确”。下一步应检查 WindowServer
实际提交的 2944 对齐面与 DPP 2880 viewport/ratio 的组合。1440 仍保持默认
禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
