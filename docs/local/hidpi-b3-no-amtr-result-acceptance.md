# 总指挥验收报告 — 1440 模式切换成功但无 amtr 事务（确认）

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-no-amtr-result-report.md`
构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
基线：`wujie14-680m` @ `c2e74aa`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 模式请求 | `LastAsked=200`（1440）、`LastRet=0`、`ReqCalls=4`，切到 1440 请求成功 | 通过 |
| 当前 slot | `ScaledActiveIdx=0`、`CapIdx=0`、`CapPlanHubpPitch=2879`，确认是 1440 的 2880 plan | 通过 |
| 事务状态 | 等待 10 秒后 `AmtrSetsSinceApply=0`、`ApplyMarked=Yes`，无 1440 后 amtr 事务 | 通过 |
| 旧值纠正 | 明确上一轮 201/2057 是发布滞后旧值，本轮延长等待后已排除歧义 | 通过 |
| 安全 | 用户已删除 diag token 并重启；1440 默认禁用 | 通过 |

## 2. 验收结论

**通过（确认性现场报告验收）。** 1440 模式的驱动切换与 plan 均成功，但之后
WindowServer/IOAccelerator 停止提交 amtr 事务（10 秒内为 0），导致画面
停留在花屏状态。问题已定位到“1440 模式成功后上层不再提交帧”，而不是
HUBP/DPP 写入、slot 映射或 flip pitch；1440 继续禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
