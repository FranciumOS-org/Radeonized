# 子代理执行报告 — HiDPI B3（opt-in scaled mode 实现）

> 执行说明：子代理过程中受上游免费模型限流，部分实现落盘后由总指挥继续完成
> 构建修复与验证；本报告按 `docs/local/subagent-report-template.md` 落盘。

## 1. 任务与阶段

- 阶段：B3（Phase 3，真实缩放模式的受控、opt-in 路径）
- 基线提交：`643664f`
- 分支：`wujie14-680m`
- 对应文档：`docs/local/hidpi-scaled-tiers-design.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_dscl.h`、`rb_dscl_regs.h`、`rb_b3.h`（新增） | DCN3.1.2 HUBP/DPP DSCL 纯 plan、系数 program、readback/rollback/preflight 判定、slot 校验 | 否（纯计算） |
| `src/fbkext/RBAMDFramebufferB3.cpp`（新增） | 仅在 B3 开启时快照/写/读回/回滚 HUBP+DPP；诊断计数 | 是（opt-in） |
| `src/fbkext/RBAMDFramebuffer.cpp/.hpp` | `setDetailedTimings` override、scaled mode ID（200+）、mode table/getter 集成、validate 在 B3 下可安装、token `-rbgpufbscaledwrite` | 是（仅 opt-in 路径） |
| `tools/hosttest/b3_test.c`（新增）、`Makefile`、`hosttest.c` | B3 纯层 hosttest 与 Linux v6.6 offset/mask 断言 | 否 |
| `docs/JOURNAL.md` | 3bnd-hr 条目 | 否 |

## 3. 实现说明

- 新 token `-rbgpufbscaledwrite`：默认关闭，显式 opt-in，且受
  `-rbgpustock`/`-rbgpuoff` 关闭约束；B1/B2 的 token 仍默认关闭。
- `setDetailedTimings` 接受 OSData V2 数组，逐项通过 B2/B3 校验后分配 scaled
  mode ID；任一项失败不改现有模式表。`validateDetailedTiming` 只有在
  B3 开启、B1 native V2 就绪、plan/preflight 全部通过时才可能返回成功。
- HUBP viewport/pitch 与 DPP DSCL 写入前读取快照，写后读回；失败恢复快照。
  不触碰 OTG/PHY/DP link/背光/电压，不写 DSCL_UPDATE（按旧分支结论）。
- 诊断包括 `RBFBScaledWriteArmed/Count/Active/Writes/WriteOk/Restores/
  Rollbacks/RollbackFails/Why/Id0..3`、`RBFBSetTimingCalls/Modes/Why/BaseRet`。
- 默认路径：B3 token 关闭时模式表、getInformation/getPixelInformation 行为
  与 B2 完全相同。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`，含 b3 纯层测试） |
| break-it | 把 `rb_b3_slot_validate` 的未 armed 返回改为 OK | FAIL：`b3_test.c:177 rb_b3_slot_validate(...) == RB_B3_E_NOT_ARMED`；恢复后通过 |
| fbkext 构建 | `make fbkext` | 初版 UUID `81F5E73F-7CC1-3D98-AB38-1D2DFD9B0EE9`；安全修复后重新构建 UUID `17282481-AA65-3456-B3AB-45F099F8D685` |
| 静态布局 | `b3_test.c` 中 Linux v6.6 offset/mask `_Static_assert` | 通过 |
| 修复的记录 | 初次编译 `setDetailedTimings` stack frame 1208>1024；改为单 slot 临时结构+seen 数组后构建通过 | 已修复 |

## 5. 实机/用户验证

- **尚未安装/重启**。B3 的真实硬件行为（scaled 模式切到 2880×1800 等、
  DPP/HUBP 写读回、回滚、桌面稳定性）尚未验证。
- 预期测试条件：`-rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler
  -rbgpufbscaledwrite`，再在系统设置选择新 scaled 模式；若失败应自动回滚到 native。
- 关闭 `-rbgpufbscaledwrite` 时应恢复 B2 行为（validate 仍拒绝安装）。

## 6. 风险与遗留

- 这是首个可能真正写入 HUBP/DPP 像素路径的阶段，**必须由用户实机验证**；
  B3 实现通过静态验收不等于硬件已验证。
- 手动/系统选择 scaled 模式存在黑屏/花屏风险；需要保存快照、读回、回滚
  及救援启动流程。
- `-rbgpufbscaledwrite` 尚未实机使用；`setDetailedTimings` 的失败回滚与
  OS 模式表交互仍需运行时证据。

## 7. 子代理结论

- 是否达成阶段目标：实现与静态验证通过；**硬件验证未完成**。
- 是否可进入下一阶段：需总指挥验收后再由用户做真实 scaled 模式试验。
- 执行代行签名/日期：总指挥 2026-12-26
