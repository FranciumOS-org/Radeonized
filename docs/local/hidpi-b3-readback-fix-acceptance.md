# 总指挥验收报告 — B3 读回/回滚逻辑修复（3bnd-hw）

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-readback-fix-report.md` 及提交 `9cac638`
基线：`wujie14-680m` @ `73646b1`
范围：B3 读回/回滚逻辑修复；不含实机重新选择 1600×1000 的验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 根因 | `rb_b3_snapshot_restored` 对 `LB_MEMORY_CTRL` 全字段比较，而 `NUM_PARTITIONS/_C` 为硬件后填字段；恢复写回后必然不等 → 恢复校验失败 | 通过 |
| 修复范围 | `rb_b3_snapshot_restored` 与 `rb_b3_readback_ok` 统一 LB 掩码；读回比较排除 COEF_SELECT/DATA 瞬态端口；补充 `rb_otg_lock.h` 的锁定/解锁与两帧等待（借鉴已证实旧分支） | 通过 |
| 硬件安全 | 仍只写 HUBP/DPP；未触碰 OTG 时钟/光栅/PHY/链路/背光/电压；默认关闭；无启动写 | 通过 |
| 测试/构建 | `make hosttest` 全部通过；break-it 恢复全等比较时 `FAIL b3:459` 后恢复通过；`make fbkext` 成功 UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` | 通过 |
| 未越界 | 报告与日志明确仍需实机复测；未宣称硬件写路径已验证 | 通过 |

## 2. 验收结论

**通过（读回/回滚修复实现与静态验收）。** 修复了 B3 回滚校验对硬件自填分区位
的全等比较错误，并补齐旧分支已验证的锁定/等待序列；hosttest 与 fbkext 构建通过。
下一步需用户安装新 UUID，重新以 opt-in 方式选择 1600×1000，确认
`RBFBScaledWrites`、`RBFBScaledWriteOk`、`RBFBReadbackOk`、`RBFBScaledActive`
与 `RBFBScaledRollbackFails` 的实际读数；在此之前不得继续宣称 B3 硬件可用。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
