# 总指挥验收报告 — deferred B3 诊断发布缺口修复

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-defer-publish-fix-report.md` 及提交 `e5fd5e6`
基线：`wujie14-680m` @ `29ac101`
范围：源码/静态验收 + 用户实机复测准备；不含用户实机读数。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 修复目标 | `b3DeferCommitWithFlip()` 的锁失败/acquire 失败/program_done 失败/release 或 wrote 失败/读回失败/APPLY 成功/RESTORE 成功各路径在更新内存状态后调用 `b3Publish()`，仅 `setProperty`，无新硬件写 | 通过 |
| 默认路径与合同 | 默认路径、`RBFBSwitch*`/`RBFB3Defer*` 语义、1440/1600/1280 行为与写集均未改 | 通过 |
| hosttest | 总指挥复跑：`hosttest: all passed` | 通过 |
| break-it | 总指挥独立放宽状态守卫后出现真实 `FAIL b3:698`、`hosttest: 1 FAILED`；恢复后全通过 | 通过 |
| fbkext 构建 | `make fbkext` 成功；UUID `B7661C3D-C877-3105-9676-6CC13F964903` 与报告一致 | 通过 |
| 报告判读表 | **两处需修正（非阻塞）**：(a) `RBFBScaledWrites` 只在 APPLY 增加，RESTORE 只增加 `ScaledRestores`，不是“每次 APPLY/RESTORE 递增”；(b) 原生 1280 态 `RBFBCapPlanHubpPitch` 仍保留上次 apply 的 2879（`b3Cap` 仅由 apply 填充），不是 2559。实机判读以本修正为准 | 需注意 |

## 2. 验收结论

**通过（3bnd-iy 诊断发布修复实现/静态验收）。** 修复为最小改动，在所有
延迟提交退出路径补发 `b3Publish()`，不改硬件写集与默认行为。批准用户安装
UUID `B7661C3D-C877-3105-9676-6CC13F964903` 并保持 `-rbgpufb3defer` 复测：
每次切换后 `RBFBScaledActive/ActiveIdx` 应立即对应实际档位（1440 Yes/0、
1600 Yes/1、1280 No/0），`RBFBScaledWrites` 仅 APPLY 增加、`ScaledRestores`
随 restore 增加、`RBFB3DeferAborts=0/Pending=0`、pitch 合同正确；原生 1280 态
`CapPlanHubpPitch` 保持最后一次 apply 值属预期（结合 `FlipPitch=2560` 判读）。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
