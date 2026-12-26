# 子代理执行报告 — HiDPI B3 读回/回滚逻辑修复（LB 分区位掩码）

## 1. 任务与阶段

- 阶段：B3（首次硬件写路径，读回与回滚失败修复）
- 基线提交：`wujie14-680m` @ `73646b1`（B3 多档可见性归因后，未提交的首次硬件尝试改动在工作区）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-1600x1000-runtime-report.md`、`docs/local/b3-readback-fix-report.md`（老分支副本）、`docs/local/subagent-report-template.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | `rb_b3_snapshot_restored()` 对 `dscl_lb_memory_ctrl` 改为保留位掩码比较，去掉 `NUM_PARTITIONS` / `NUM_PARTITIONS_C` 两字段（与 `rb_b3_readback_ok` 同口径）；`rb_b3_readback_ok` 保持 3 参数、不比较瞬态 COEF_SELECT/DATA | 否（纯谓词，不改写序） |
| `tools/hosttest/b3_test.c` | `rb_b3_readback_ok` 调用改为 3 参数，去掉 `dscl_coef_select`/`dscl_coef_data` 赋值与 COEF_DATA 扰动断言；保留 `dscl_lb_memory_ctrl` 硬件分区位的回滚掩码断言 | 否（纯 hosttest） |

## 3. 实现说明

- 做了什么：根因是工作区首次硬件尝试将 `rb_b3_snapshot_restored()` 中的 `dscl_lb_memory_ctrl` 比较从保留位掩码改为全等比较。DCP/LB 的 `NUM_PARTITIONS`（bit 16-22）与 `NUM_PARTITIONS_C`（bit 24-30）是硬件自行后填的字段（Linux v6.6 从不写，现场 Exp=`0x00003f02` vs Act=`0x03033f02`，差分恰这两字段）。恢复写回快照后，硬件再次后填分区位，全等比较必然失败，于是 `b3RestoreNative()` 返回假，`scaledWhy=RB_B3_E_RESTORE`（9）、`scaledRollbackFails++`，显示停留 native 1280x800。修复：在 `rb_b3_snapshot_restored()` 中重设 `lb_keep` 掩码，与 `rb_b3_readback_ok()` 完全一致；COEF_SELECT/DATA 继续不参与比较（`mode_w2` 在系数写之后覆写 `SCL_MODE` 的 `COEF_SELECT`，瞬态端口不属于写/恢复集）。
- 新增/修改的 API、诊断键、默认 token：无。纯内联谓词改动，不新增诊断键，不改默认（`-rbgpufbscaledwrite` 等四个 opt-in 仍默认关闭，无启动写入）。
- 明确未做：未动 OTG 钟/光栅/PHY/链路/背光/电压，只碰 HUBP/DPP；未改 `b3ApplySlot`/`b3RestoreNative` 的锁/等待/写序（已由老分支可移植代码覆盖）；未安装/加载 kext；未 sudo；未改 boot-args；未重启；未选 scaled 模式；未提交 `tools/modeset.m`（工作区预有的无关改动）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed`（含 b3 断言） |
| break-it | 临时将 `rb_b3_snapshot_restored` 还原为 `dscl_lb_memory_ctrl` 全等比较（并去掉 `lb_keep`） | 真实 FAIL：`FAIL b3:459: rb_b3_snapshot_restored(&act, &snap)`，`hosttest` 非零退出；恢复后全通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `6FD45046-6349-3C7A-A976-7664177CA9B1`（x86_64） |
| 提交 | 待 `git commit` | `3bnd-hw` 条目下提交 source/tests/JOURNAL |

## 5. 实机/用户验证

- 用户提供读取：`docs/local/hidpi-b3-1600x1000-runtime-report.md` 记录 `RBFBScaledWrites=1`、`WriteOk=0`、`ReadbackOk=0`、`Active=No`、`Why=9`（`RB_B3_E_RESTORE`）、`Rollbacks=0`、`RollbackFails=2`，显示 native 1280x800；未黑屏，未掉线。
- 对照/回归指标：`make hosttest` 全过；`make fbkext` UUID 因源码改动而移动（`6FD45046-...`）；break-it 产生真实 FAIL 并恢复；`rb_b3_snapshot_restored` 与 `rb_b3_readback_ok` 对 `LB_MEMORY_CTRL` 口径一致。
- 未验证项：实机再次选 scaled 模式（需 `RBFBScaledWrite` 成功、ReadbackOk=1、Why=0、Panic=0）；回滚路径在真实分区位后填行为下的跨次一致性。

## 6. 风险与遗留

- 未闭合问题：读回本身在 `b3WaitFrames`（两帧计数器递增）上的超时未在实机排除（未安装无法复现）；硬件分区位后填的动者与时刻仍 UNKNOWN，掩码只接受已观测的硬件状态过门。
- 回滚路径：`git revert` 本次 commit 即可恢复全等比较；但全等比较在实机上会导致回滚校验失败，不建议回退。
- 需要总指挥决定的事项：是否安装新 UUID 做受控硬件写验证（`RBFBScaledWrite` 开 → 1600x1000），并决定后续阶段。

## 7. 子代理结论

- 是否达成阶段目标：达成（最小化谓词修复、hosttest 新增/保留回滚掩码覆盖、break-it 真实 FAIL/恢复、fbkext 构建成功、UUID 记录）。
- 是否可进入下一阶段：待总指挥验收；建议在用户批准后安装新 UUID 进行只读/受控写验证。
- 子代理签名/日期：Kilo / 2026-12-26
