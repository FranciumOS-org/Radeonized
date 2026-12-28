# 总指挥验收报告 — 1440 模式请求计数现场

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-mode-request-result-report.md`
构建 UUID：`028AAE55-6B3A-356D-8FD6-8C656B03ADD5`
基线：`wujie14-680m` @ `972120d`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 模式请求 | `ReqCalls=3`、`LastAsked=201`（1600 slot 1）、`LastRet=0`，并非 1440 的 id 200 | 通过 |
| amtr 状态 | `ApplyMarked=Yes`、`Sets=2170`、`SetsSinceApply=2057`，是 1600 档后的正常事务 | 通过 |
| 结论边界 | 报告没有用该轮数据判定 1440 后是否无 amtr；明确未在 LastAsked=200 时刻采集 | 通过 |
| 安全 | 用户已删除 diag token 并重启；1440 默认禁用 | 通过 |
| 已记录下一步 | 复现 1440 后立刻在同一状态确认 `LastAsked=200` / `SetsSinceApply=0` | 通过 |

## 2. 验收结论

**通过（现场检查报告验收）。** 本轮未捕获到 1440 模式（LastAsked=201，即
1600 档），不能据此判断 WindowServer 是否在 1440 后停止 amtr 事务。需按
报告重新采集 LastAsked=200 的瞬间；1440 当前继续禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
