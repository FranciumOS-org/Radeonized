# 子代理执行报告 — 1440×900 重新启用可行性核查（未重新启用）

## 1. 任务与阶段

- 阶段：B3（1440×900 潜在重新启用；根因核查 + 安全判定）
- 基线提交：`34e7f96`
- 分支：`wujie14-680m`
- 对应方案/分析文档：
  - `docs/local/hidpi-b3-1440-failure-analysis.md`
  - `docs/local/hidpi-b3-1440-disable-report.md`
  - 旧分支 `/Users/monoku/Desktop/Radeonized copy` 的
    `b3-objcc-semantics-report.md`、`b3-variant-fix-report.md`、
    `b3-dscl-latch-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/JOURNAL.md` | 追加 `3bnd-id` 记录 | 否 |
| `docs/local/hidpi-b3-1440-fix-report.md` | 本报告（新增，未提交） | 否 |

- 未改 `src/common/rb_dscl.h`、`src/common/rb_b3.h`、`tools/hosttest/`；
- 未重新启用 1440 档，未修改 tier 表、比例门限、DSCL 系数或写路径；
- 未安装/加载 kext，未改 boot-args，未 sudo，未 commit；
- 既存工作树改动 `tools/modeset.m` 与 `tools/re/__pycache__` 未触碰。

## 3. 实现说明

### 3.1 根因核查结论

**未找到可安全重新启用 1440×900 的具体修复依据。** 5:4 精确门限不是
花屏原因，而是禁用时才加的后验策略；旧分支在没有任何 5:4 门限时
`2880×1800 → 2560×1600` 已通过完整 plan 和 words 构建，却仍然花屏。

核查要点：

1. **系数表覆盖 9:8。** `src/common/rb_dscl.h` 携带的
   `rb_dscl_coef_4tap_116` / `rb_dscl_coef_3tap_116` 对应 Linux
   `get_filter_4tap_64p()` / `get_filter_3tap_64p()` 的
   `1.0 <= ratio < 4/3` 区间，1.125（2880/2560）和 1.25（3200/2560）
   都在同一表内；旧报告“`_116` 仅供 5:4”的判断不成立。
2. **旧 plan 参数与当前公式一致。** 旧分支 `b3_test.c` 已钉住
   2880×1800 的完整 plan/words；当前 `rb_dscl_plan_build()` 除精确
   5:4 门限外，公式与旧构建路径相同，因此移除门限只会复现旧值，
   不会改变任何 plan 参数。
3. **旧根因仍未闭合。** 旧 `b3-objcc-semantics-report.md` 明确记录
   H2880 花屏根因 **UNKNOWN**；`b3-dscl-latch-report.md` 以形态推演
   将“缺 DSCL_UPDATE / 锁存”假说降为 D 级，将系数 bank 错位判为
   不相容；剩余候选集中在 DMUB lock 路径缺席、HUBP
   surface-config（格式/ADDR_CONFIG/TILING_CONFIG）从未写、
   IOSurface tiling 布局 UNKNOWN。
4. **首轮现场缺少失败快照。** `hidpi-b3-1440-failure-analysis.md` §6
   记录：切换 1440 时未保存 `RBFBScaledWriteOk/ReadbackOk/Why` 的
   实时值，无法判断花屏发生在系数写入、readback 还是显示输出阶段。

### 3.2 旧 2880×1800 plan 值与当前对照

| 项 | 旧 2880×1800（旧 hosttest 钉值） | 当前 3200×2000（现行 hosttest 钉值） |
|---|---|---|
| gap q19 / ratio field | `0x90000` / `0x01200000` | `0xa0000` / `0x01400000` |
| h_init q19 / field | `0x188000` / `0x03100000` | `0x190000` / `0x03200000` |
| v_init q19 / field | `0x148000` / `0x02900000` | `0x150000` / `0x02a00000` |
| v_init_bot field | `0x03b00000` | `0x03e00000` |
| taps (h/v) | 4 / 3 | 4 / 3 |
| LB config / word | `LB_2` / `0x00003f02` | `LB_2` / `0x00003f02` |
| HUBP pitch | `0x00000b3f` | `0x00000c7f` |
| HUBP viewport dim | `0x07080b40` | `0x07d00c80` |
| tap control | `0x00003232` | `0x00003232` |

上述数值与 Linux 公式逐项一致（ratio = src/dst，taps 4/3，init =
`(ratio + (taps+1)<<19) >> 1`，LB 搜索顺序与 line_size 计算未变），
未发现异常参数。

### 3.3 明确未做什么

- 未移除/放宽精确 5:4 门限；
- 未把 2880×1800 加回 `rb_b3_tiers`；
- 未猜测系数或改写 DSCL 写序；
- 未写任何硬件寄存器。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest 基线 | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过；`665` 个 `^ok`，`0 FAIL`，exit 0 |
| break-it | 临时把 `rb_dscl_plan_build()` 门限中 `dst_w * 5ull` 改为 `dst_w * 4ull`，随后恢复 | 真实 FAIL：首条 `FAIL b3:118: rb_dscl_plan_build(3200, 2000, 2560, 1600, &p) == RB_DSCL_OK`，共 `39 FAIL`，exit 2；恢复后 `cmp` 相同，复跑通过 |
| fbkext 构建 | `env -u DYLD_INSERT_LIBRARIES make fbkext` | 成功，exit 0；UUID `5C02C8F2-9D00-33BF-A4A5-A88DD4195419`（x86_64，与 3bnd-ic 相同，因源码未变） |
| 其他 | `git diff --stat -- src tools/hosttest` | 无源码差异 |

## 5. 实机/用户验证

- 用户提供读数：本轮未进行实机验证；沿用既有记录
  `hidpi-b3-1440-disable-runtime-report.md`（禁用后系统仅显示
  `1280×800` 与 `1600×1000`，无 `1440×900`）。
- 对照/回归指标：1600×1000 既有成功路径保持不变；2880×1800 继续
  被 `RB_DSCL_E_TABLE` 拒绝。
- 未验证项：1440×900 实际切换、DSCL 写/读回状态、HUBP surface
  config/tiling 现场值、DMUB lock 分支。

## 6. 风险与遗留

- **核心阻塞项**：旧分支 H2880 花屏根因 UNKNOWN，且没有 1440 切换
  时的 `RBFBScaledWriteOk/ReadbackOk/Why` 快照；现有证据不足以定位
  到可安全修改的单一寄存器或参数。
- **候选调查方向（非结论）**：
  1. 在只读/诊断前提下抓取 1440 切换时的 HUBP surface config
     （`DCSURF_SURFACE_CONFIG`、`ADDR_CONFIG`、`TILING_CONFIG`）现场值，
     判断 IOSurface 实际 tiling 与 HUBP 固件字是否一致；
  2. 补读 Linux `dcn20_hwseq.c` DMUB lock 分支（`dcn20_pipe_control_lock`
     `:1291` 起）与 `dcn10_dpp_dscl.c:613-708` 全文，确认当前 tg lock
     路径在 DCN31/DMCUB 在场时是否等效；
  3. 增加 1440 切换失败时的诊断快照发布，先取得失败阶段证据，再
     评估参数/系数修正。
- **回滚路径**：无需回滚；源码未变，1440 保持禁用。
- **需要总指挥决定的事项**：是否批准上述只读诊断轮；在拿到根因证据
  前不应重新启用 1440。

## 7. 子代理结论

- 是否达成阶段目标：达成“核查并安全决策”目标——确认 5:4 门限不是
  花屏原因，未找到具体修复，按任务要求保持 1440 禁用。
- 是否可进入下一阶段：否（需先补只读诊断证据）。
- 子代理签名/日期：Particle-1 2026-12-27
