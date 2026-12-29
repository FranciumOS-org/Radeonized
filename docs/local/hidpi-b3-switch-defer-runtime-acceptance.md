# 总指挥验收报告 — 延迟 B3 写（`-rbgpufb3defer`）实机验证运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-switch-defer-runtime-report.md` 及提交 `5856aec`
基线：`wujie14-680m` @ `3039873`
运行构建：UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`，boot-args 含 `-rbgpufb3defer`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 只读读数复跑 | 总指挥复跑 ioreg：`3DeferArmed=Yes`、`Pending=0`、`Prepares=5`、`Commits=4`、`Restores=1`、`Aborts=0`、`Why=0`、`AmtrFlipPitch=2880/2880`、`Bad=0`、`CapPlanHubpPitch=2879`、当前 CG 1440x900，与报告一致 | 通过 |
| 计数推导 | `Prepares=5 = boot 首次 1440 apply + 4 次用户切换(3 APPLY+1 RESTORE)`；`Commits=4`、`Restores=1`；`ModeSwitches=5` 交叉一致 | 通过 |
| 诊断发布缺口核实 | 总指挥查源码确认 `b3DeferCommitWithFlip()` 成功/失败路径均无 `b3Publish()`，`RBFBScaled*` 仅在 `b3Publish()` 发布；`scaledActive` 内存为 true 由 `Exp=2880`/CG 推断；报告把 `ScaledActive=No`/`Writes=3` 判为陈旧而非功能失败，正确 | 通过 |
| 缺失数据如实处理 | 用户列出的 `rb-defer-*.txt` 文件在磁盘上未找到，报告未引用其内容并明确列为未验证项 | 通过 |
| 结论边界 | 基于最终态 + 聚合计数 + 用户四次目视“均无花屏”，未夸大为完整验证；逐次快照、1600/1280 中间稳态、睡眠/无 flip 风险均列为未验证 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`5856aec`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，含用户实机观测、只读读数、判读与遗留 | 通过 |

## 2. 验收结论

**通过（3bnd-iw 运行时分析）。** 4 次切换（含开机首次 1440）在 `-rbgpufb3defer`
下均成功提交、无 abort/pending，用户目视 4 次切换均无花屏，当前 1440 稳态
pitch 合同正确。延迟路径功能上得到支持；但需注意：
1. 存在诊断发布缺口（`RBFBScaled*` 在延迟提交后陈旧），仅影响可观测性；
2. 缺少逐次快照，尚未做逐次硬件对照；
3. 该原型仍为 opt-in，暂不默认化、不宣称“正规 Mac 变暗过渡”已实现。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
