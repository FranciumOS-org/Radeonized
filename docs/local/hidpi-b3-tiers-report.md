# 子代理执行报告 — HiDPI B3 多档 16:10 预装

## 1. 任务与阶段

- 阶段：B3（多档 HiDPI 启动预装，仅暴露模式，不写硬件）
- 基线提交：`7d93076`
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-next-report.md`、
  `docs/local/hidpi-b3-preinstall-runtime-report.md`、
  `docs/local/hidpi-scaled-tiers-design.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 4 档 16:10 候选表、按 backing 尺寸参数化的候选构建、纯批量校验/打包 helper | 否（纯计算） |
| `src/fbkext/RBAMDFramebufferB3.cpp` | `b3Preinstall()` 逐档校验并按升序装入 `scaledSlots`，发布 `RBFBPreinstallTiers`、`RBFBPreinstallWhy0..3` | 否（预装无寄存器写） |
| `src/fbkext/RBAMDFramebuffer.hpp` | `preinstallTierWhy[RB_B3_TIER_COUNT]` 诊断数组 | 否 |
| `tools/hosttest/b3_test.c` | 多档表顺序/范围、逐档验证、ID、跳过、槽位上限、门控用例 | 否 |
| `docs/JOURNAL.md` | 新增 `3bnd-ht` 条目 | 否 |
| `docs/local/hidpi-b3-tiers-report.md` | 本报告（未提交） | 否 |

## 3. 实现说明

- 候选表 `rb_b3_tiers[4]`：2880x1800（1440x900）、3200x2000（1600x1000）、
  3840x2400（1920x1200）、4096x2560（2048x1280），全部 <= 5120x3200；
  升序排列。
- `rb_b3_preinstall_candidate_wh()` 接受目标 backing W/H，复制 native V2、
  清零 inset/flags、写入 scaled 尺寸，并走既有 `rb_b3_slot_validate()` 与
  DSCL plan 路径；失败不修改输出槽。`rb_b3_preinstall_candidate()` 保留为
  首档包装。
- `rb_b3_preinstall_all()`（纯 helper，hosttest 使用）逐档装入并记录
  `why[0..3]`；预装实现同样逐档执行，失败档记录拒绝码并继续，成功后按
  接受顺序紧凑写入 `scaledSlots`，`scaledCount` 为接受数，mode ID 由
  `RB_B3_MODE_ID_BASE=200` 起按接受索引分配。
- 以当前 vendored `_116` DSCL 滤波表，2880x1800（1.125x）与 3200x2000
  （1.25x）通过，分配 ID 200/201；3840x2400（1.5x）与 4096x2560（1.6x）
  因无对应滤波表以 `RB_B3_E_PLAN` 跳过，并在 `RBFBPreinstallWhy2/3` 可见。
- 门控不变：仅当 `-rbgpufbscaledwrite`、`-rbgpufbscaledtiming`、
  B1 timing ready、`-rbgpufbscaler` 全部就绪才预装；默认关闭行为不变。
  启动路径无任何寄存器写；运行时写路径仍只在 `b3ApplySlot`/`b3RestoreNative`。
- getter 仍按 slot 索引工作，未改 1280x800 HiDPI native 模式。
- 明确未做：未安装/加载 kext、未 sudo、未改 boot-args、未选择模式。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed` |
| break-it | 临时将 tier3 宽度 4096 改为 4097 | 真实 FAIL：`FAIL b3:235`、`FAIL b3:239`，`hosttest: 2 FAILED`；恢复后全通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `B97A4506-A163-3DA2-AE3B-D6AB089DEE4C`（x86_64） |
| 提交 | `git commit` | `753dcd4` |

## 5. 实机/用户验证

- 本次无实机安装/重启；未验证任何硬件行为。
- 预期启动读数（四个 opt-in token 全开）：
  - `RBFBPreinstallDone=Yes`、`RBFBPreinstallWhy=0`；
  - `RBFBPreinstallTiers=4`；`RBFBPreinstallWhy0=0`、`Why1=0`、
    `Why2=4`、`Why3=4`（`RB_B3_E_PLAN`）；
  - `RBFBScaledCount=2`、`RBFBScaledId0=200`、`RBFBScaledId1=201`；
  - 启动无写：`RBFBScaledWrites=0`、`RBFBScaledActive=No`。
- 未验证项：新档被选择后的 HUBP/DPP 写读回与回滚；CoreGraphics 是否接受
  全部预装 ID；3840x2400/4096x2560 档需补齐对应 Linux 滤波表后才可能支持。

## 6. 风险与遗留

- 未闭合问题：后两档目前被 plan 合法跳过，并非已支持；“完整请求档位”仍有
  2 档未实现 DSCL 滤波表。实机模式选择与硬件写路径未验证。
- 回滚路径：移除任一 opt-in token 重启即不预装；预装本身不写寄存器。
- 需要总指挥决定的事项：是否安装新 UUID 做只读枚举验收（预期新增
  1440x900 与 1600x1000 两档），并决定是否后续补齐 1.5x/1.6x 滤波表。

## 7. 子代理结论

- 是否达成阶段目标：多档安全预装表、逐档校验/跳过、诊断与 hosttest 已实现
  并静态验证；后两档因现有 DCSCL 表限制被跳过。
- 是否可进入下一阶段：待总指挥验收；实机先只读枚举，不进入模式选择。
- 子代理签名/日期：Particle-1 / 2026-12-26
