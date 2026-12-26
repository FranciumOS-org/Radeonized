# 子代理执行报告 — HiDPI B2（validateDetailedTiming dry-run）

> 执行说明：子代理因上游免费模型限流无法完成；本任务按同一清单由总指挥代行
> 完成并通过严格验收。报告按 `docs/local/subagent-report-template.md` 落盘。

## 1. 任务与阶段

- 阶段：B2（Phase 2）`validateDetailedTiming` 校验/干跑
- 基线提交：`7b751c2`（B1 运行时验证与验收）
- 分支：`wujie14-680m`
- 对应文档：`docs/local/hidpi-scaled-tiers-design.md`、`docs/local/hidpi-scaled-tiers-feasibility.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_timing.h` | B2 布局解析、纯校验、拒绝码、`rb_b2_validate_policy` | 否 |
| `src/fbkext/RBAMDFramebuffer.hpp` | `validateDetailedTiming` 声明；B2 计数器/字段 | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | B2 token 初始化；声明性 `kIOFBScalerInfoKey`（仅 `-rbgpufbscaler`）；`validateDetailedTiming` 实现 | 否（仅读取描述缓冲区） |
| `tools/hosttest/timing_test.c` | B2 hosttest 用例 | 否 |
| `docs/JOURNAL.md` | 3bnd-hq 条目 | 否 |

## 3. 实现说明

- B2 helper 接受两种描述布局：直接 V2（0xa0）与
  `IOFBDisplayModeDescription`（0xcc，V2 在 0x2c）。
- 校验：描述非空/尺寸、`-rbgpufbscaledtiming` 开关、B1 native V2 是否 ready、
  非缩放字段必须与 native 一致（只有 0x00..0x1f 的 mode id/insets/flags/
  hscaled/vscaled 可不同）、scaled 宽高非零且 >= native 且 <= 5120×3200、
  每轴缩放比不超过 4x（拒绝上采样）。
- `rb_b2_validate_policy()` 强制 `install_decision=0`；全部检查通过时返回
  `RB_B2_DRY_RUN=101` 作为诊断码；`validateDetailedTiming` 对任何调用都返回
  `kIOReturnUnsupported`，不安装模式。
- 声明性 `kIOFBScalerInfoKey`（仅 `-rbgpufbscaler`）：48 字节，
  `kIOScaleCanDownSamplePixels`，max 5120×3200；不写任何寄存器。
- 未实现：B3 的 `setDetailedTimings` 成功路径、模式表扩展、HUBP viewport/pitch
  与 DPP DSCL 写入。B1/B2 默认关闭各自 token，默认路径不变。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`） |
| break-it | 禁用 B2 非缩放字段比较 | 2 项 FAIL：`B2 changed base field refuses with its distinct code`、`B2 policy preserves distinct base-field refusal`；恢复后通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `579AD91A-8098-34C8-99C2-65CD408F0026` |
| 布局断言 | 编译期检查 `IOTimingInformation` / `IODetailedTimingInformationV2` 尺寸 | 通过（B1 已有） |

## 5. 实机/用户验证

- 尚未安装/重启；无运行时读数。
- B2 预期：带 `-rbgpufbscaledtiming`（必要时 `-rbgpufbscaler`）时
  `RBFBValidateArmed=1`、`RBFBValidateCalls>0`、`RBFBValidateWhy` 为
  独立拒绝码或 101；`RBFBValidateInstall=0`；模式列表不新增档位；
  无 DCN/HUBP/DPP 写入。

## 6. 风险与遗留

- B2 仍是干跑，不提供任何实际缩放档位；不可宣称已支持 1440×900 等。
- `kIOFBScalerInfoKey` 只是让 OS 可能走到 preflight；没有 scaler 写路径。
- B3 前置未知项（OS 传参长度、getter/backing 期望、DPP DSCL 可用性）尚未闭合。

## 7. 子代理结论

- 是否达成阶段目标：是（B2 只读校验/干跑完成，hosttest/fbkext 通过）。
- 是否可进入下一阶段：需总指挥验收后再决定 B3（并先解决未知项）。
- 执行代行签名/日期：总指挥 2026-12-25
