# 总指挥验收报告 — 1440 WS/CoreDisplay 状态采集方案

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-1440-ws-state-capture.md`
基线：`wujie14-680m` @ `501aba9`
范围：只读诊断方案验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 采集范围 | 包含 `CGDisplayIsOnline/Asleep`、当前 CG 模式与 bounds、NSScreen frame/scale、WindowServer/GPU 进程状态与 CoreDisplay 日志 | 通过 |
| 判读能力 | 区分显示 offline、在线但无 amtr、模式回退到 1600、合成器进程卡住、仍有 amtr 事务五类情况 | 通过 |
| 关联现场 | 明确与 `ModeLastAsked/LastRet`、`ScaledActiveIdx`、`CapPlanHubpPitch`、`AmtrSetsSinceApply` 对照 | 通过 |
| 安全 | 1440 默认禁用；只读命令；法务/恢复步骤完整 | 通过 |
| 边界 | 未在无数据情况下宣称结论 | 通过 |

## 2. 验收结论

**通过（只读诊断方案验收）。** 该方案能明确区分 1440 后是 CoreDisplay 把显示
判离线、WindowServer 在线但不提交、还是模式被回退/合成器卡住。下一步由用户
在 1440 花屏状态等待 10 秒执行采集并回报 `isOnline/mode` 与驱动计数，再决定
下一步代码修复。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
