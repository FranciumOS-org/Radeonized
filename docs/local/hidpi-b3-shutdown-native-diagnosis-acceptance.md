# 总指挥验收报告 — 关机阶段回退 1280x800 静态诊断

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-shutdown-native-diagnosis-report.md` 及提交 `5743e0c`
基线：`wujie14-680m` @ `dad8ed6`
范围：只读静态诊断验收；不含用户实机观测。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 阶段目标 | 梳理所有 HUBP pitch 写点（仅 `b3ApplySlot` / `b3RestoreNative`）与 `b3RestoreNative` 全部调用点（setDisplayMode 两处、apply 失败回滚、`stop()`） | 通过 |
| 结论边界 | 静态判断最可能为 WindowServer/CoreDisplay 关机时请求 `setDisplayMode(100)`；`stop()` 为次要候选，明确标注未实测 | 通过 |
| 改动范围 | 仅 `docs/JOURNAL.md` 提交；未改源码/测试，未新增诊断键或硬件写，未改 1440/1600 合同 | 通过 |
| 诊断键核对 | 报告引用的 `RBFBModeLastAsked`、`RBFBModeCur`、`RBFBScaledRestores` 在源码中存在 | 通过 |
| 现有诊断评估 | 指出 `RBFBSwitch*`/`RBFBMode*` 仅在 ~2s VBL 周期发布、无跨关机持久化，要求用户轮询落盘 + `/usr/bin/log` 留证 | 通过 |
| hosttest / 构建 | 总指挥复跑：`hosttest: all passed`；`make fbkext` UUID `37015963-3C27-372D-8B27-4EA3D75AF079` 与 3bnd-ip 一致（无代码改动） | 通过 |
| 报告格式 | 符合模板，明确区分静态证据与未采集的用户实机观测；含采集步骤、判读表与回滚 | 通过 |

## 2. 验收结论

**通过（3bnd-iq 关机回退诊断与采集准备）。** 本阶段未改代码，确认驱动侧
唯一自动原生恢复点为 `stop()`，显示睡眠/电源回调只操作背光；关机回退是否为
合成器请求需用户实机采集。批准用户按报告 5.1–5.2 在诊断构建上采集关机前
轮询与 `/usr/bin/log` 证据；在读数前不宣称机制确定，不做行为变更。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
