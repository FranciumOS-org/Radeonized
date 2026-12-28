# 子代理执行报告 — 1440×900 512B 对齐 stride 实验（3bnd-il）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 1440×900 Display Pipe 事务失败后的行距对齐实验
- 基线：`wujie14-680m` @ `ed48977`
- 实现提交：`8c81b96`
- 对应现场：`docs/local/hidpi-b3-fallback-tx-failure-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_dscl.h` | 新增 `rb_dscl_aligned_stride_px` / `rb_dscl_aligned_bytes_per_row`：宽度按 512B（128px）对齐；2880→2944（11776B），3200 不变 | 否（纯计算） |
| `src/common/rb_dscl_regs.h` | `rb_dscl_words_build` 的 HUBP pitch 使用对齐 stride：2880 档 2943（0xB7F）；viewport/ratio 仍用 2880 | 是（但属于既有 HUBP0 写集，实验路径） |
| `src/fbkext/RBAMDFramebuffer.cpp` | `getPixelInformation()` 返回对齐 bytesPerRow（1440 为 11776） | 否（getter 值） |
| `tools/hosttest/b3_test.c` | 2880 pitch 期望更新为 0xB7F，1600 保持 0xC7F | 否 |
| `docs/JOURNAL.md` | 3bnd-il 记录 | 否 |

## 3. 实验假设

WindowServer 日志反复报 `DisplaySurface Size: (2880x1800) Format:BGRA` /
`Fallback GPU Display Pipe transaction submission failed`，而 1600 档正常。
两者差异之一是行距：2880×4=11520 仅 256B 对齐，3200×4=12800 为 512B 对齐。
本实验让 1440 backing 的 bytesPerRow=11776（2944px×4，512B 对齐）并写
HUBP pitch=2943，同时保留 2880 的 active/viewport/ratio。1600 档完全不变。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `6CB3A0AF-6388-33FD-A24C-3FC4C8D62270` |
| 未做 | 安装/重启/选择 1440 | 未验证 |

## 5. 用户验证步骤

1. 安装新 UUID 并重启；添加 `-rbgpufb1440diag`（保留四个 B3 token）；
2. 选择 1440×900；
3. 若屏幕恢复：确认 `RBFBCapPlanHubpPitch=2943`、`RBFBCapHubpVpDim=117967680`、
   `RBFBScaledActiveIdx=0`、`RBFBAmtrSetsSinceApply>0`；
4. 若仍花屏：立即采集 `RBFBCap*` 与 WindowServer 日志中的
   `DisplaySurface Size` / `Fallback GPU Display Pipe` 行，然后删除 diag
   token 并重启；
5. 期望 1600×1000 路径不受影响（pitch 仍 3199、bytesPerRow 仍 12800）。

## 6. 边界

- 1440 仍未默认启用；实验失败时不得再增加硬件写集。
- 如果 512B 对齐仍不能修复，需检查 surface BGRA/tiling/format 与 accelerator
  事务路径；本实验仅验证行距对齐假说。
