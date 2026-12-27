# 子代理执行报告 — 禁用 1440×900 档并拒绝未验证比例

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未改 boot-args；未写硬件。

## 1. 任务与阶段

- 阶段：B3（禁用不稳定的 1440×900 tier，只保留已验证的 1600×1000）
- 基线：`wujie14-680m` @ `3e291fc`
- 实现提交：`83e2081`
- 对应分析：`docs/local/hidpi-b3-1440-failure-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | tier 表移除 `2880×1800`；`RB_B3_TIER_COUNT` 4→3；首档改为 3200×2000 | 否（纯数据） |
| `src/common/rb_dscl.h` | `rb_dscl_plan_build()` 增加比例检查：仅允许精确 5:4（`src*4==dst*5`）；其他比例返回 `RB_DSCL_E_TABLE` | 否（纯计算） |
| `tools/hosttest/b3_test.c` | 更新 tier 表/预装测试；3200×2000 plan 通过、2880×1800 plan 拒绝；精确 DSCL 计划数值更新 | 否 |
| `docs/JOURNAL.md` | 3bnd-ic 记录 | 否 |

## 3. 实现说明

- 1440×900 的 backing 2880×1800 比值为 9:8，当前 `_116` DSCL 系数表只对
  已验证的 5:4（1600×1000/3200×2000）有效，因此 `rb_b3_tiers` 暂时移除该档；
  注释明确记录 re-add 前必须补齐系数表和 hosttest。
- `rb_dscl_plan_build()` 在所有宽度/高度范围检查之后、计算系数前，增加
  `src_w*4 == dst_w*5 && src_h*4 == dst_h*5` 的精确比例门限；否则返回
  `RB_DSCL_E_TABLE`，避免 2880×1800 这样的比例再次通过预装 plan。
- 1920×1200/2048×1280 仍留在 tier 表但继续被拒绝（其比例也被门限拒绝）。
- 未改 B3 写入路径、光标路径、元数据 nominal/flags、默认 token。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `5C02C8F2-9D00-33BF-A4A5-A88DD4195419` |
| 未做 | 实机安装/重启/模式切换 | 未验证 |

## 5. 预期实机结果

- preinstall：`RBFBPreinstallTiers=3`、`Why0=0`（3200×2000 接受）、
  `Why1=4`、`Why2=4`、`ScaledCount=1`、`ScaledId0=200`；
- 系统设置应只剩 `1600×1000` 一档 scaled（1440×900 不再出现）；
- 选择 1600×1000 仍保持 `WriteOk=1`、`ReadbackOk=1`、`ScaledWhy=0`；
- 如果未来重新加入 2880×1800 而没有匹配系数表，plan 将明确返回
  `RB_DSCL_E_TABLE`，不再误放行。

## 6. 风险与遗留

- 1440×900 被禁用属于回归性移除，待补齐 9:8 DSCL 系数后再恢复；
- 需实机确认 1440 档从设置中消失且 1600 档仍正常；
- `tools/modeset.m` 未提交改动与 `tools/re/__pycache__` 未动。

## 7. 子代理结论

- 是否达成目标：达成，hosttest 与 fbkext 通过；等待用户安装验证。
- 执行代行签名/日期：总指挥 2026-12-27
