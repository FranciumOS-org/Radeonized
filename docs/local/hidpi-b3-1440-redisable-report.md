# 子代理执行报告 — 失败现场采集后重新禁用 1440×900

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未修改硬件写路径、未安装/加载 kext、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（根据 1440 失败现场快照执行安全回退）
- 基线：`wujie14-680m` @ `613a51e`
- 回退提交：`d1249c1`
- 对应分析：`docs/local/hidpi-b3-1440-failure-capture-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 重新禁用 2880×1800 tier（恢复 3200×2000/3840×2400/4096×2560 三项） | 否 |
| `src/common/rb_dscl.h` | 恢复精确 5:4 比例判定（`RB_DSCL_E_TABLE` 拒绝 2880×1800） | 否 |
| `tools/hosttest/b3_test.c` | 恢复禁用后的 hosttest 预期 | 否 |
| `docs/JOURNAL.md` | 3bnd-if 记录 | 否 |

## 3. 实现说明

- 现场快照显示 1440×900 的 `ScaledWriteOk=2`、`ReadbackOk=2`、
  `ScaledWhy=0`，但屏幕花屏且切回 1600 后冻结；不能让它继续暴露给用户。
- 执行 `git revert c69daaf` 恢复到 3bnd-ic 的禁用状态，仅保留已验证的
  1600×1000 scaled tier。
- 未改 B3 写路径、光标路径、EDID/ATY 修复；未新增诊断 token。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `5C02C8F2-9D00-33BF-A4A5-A88DD4195419` |
| 提交 | `git revert c69daaf` | `d1249c1` |

## 5. 用户验证

- 尚未安装/重启；需安装新 UUID 后确认系统设置只剩 1280×800、1600×1000。
- 1600×1000 的 slotted/cursor/write 行为应保持已验证状态。

## 6. 后续方向

- 若要继续定位 1440：下次必须同时采集 HUBP surface config/tiling 与完整
  DSCL words 快照，并先修复失败后恢复冻结的路径；
- 当前不重新启用 1440，也不宣称支持该档。

## 7. 子代理结论

- 是否达成目标：完成安全回退，hosttest/fbkext 通过。
- 执行代行签名/日期：总指挥 2026-12-27
