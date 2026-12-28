# 总指挥验收报告 — 1440×900 mode 请求/amtr 计数诊断

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-mode-request-diag-report.md` 及提交 `b401a10`
基线：`wujie14-680m` @ `425df56`
范围：只读诊断计数实现/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 诊断范围 | 仅新增 `modeReqCalls/modeLastRet/amtrSetsAtApply/amtrApplyMarked` 及发布键；不改 setDisplayMode 返回、不改硬件写路径 | 通过 |
| 可用性 | `RBFBModeReqCalls/LastRet/LastAsked` 可判断模式请求；`RBFBAmtrSetsSinceApply` 可判断切换后是否仍有 amtr 事务 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `028AAE55-6B3A-356D-8FD6-8C656B03ADD5` | 通过 |
| 安全 | 1440 默认禁用；未安装/加载 kext；未改 boot-args | 通过 |
| 边界 | 报告未宣称 1440 修复，并给出明确的判读表 | 通过 |

## 2. 验收结论

**通过（诊断计数实现/静态验收）。** 新计数可把当前问题区分为“模式请求被
拒绝”与“请求成功但 WindowServer 不再提交 amtr 事务”。下一步由用户安装
新 UUID、在 diag 模式复现 1440 并回报这些键；1440 仍保持禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
