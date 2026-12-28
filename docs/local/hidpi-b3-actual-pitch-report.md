# 子代理执行报告 — 1440×900 保留对齐 bytesPerRow、HUBP pitch 改回 2880

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未改 boot-args；无新硬件写集。

## 1. 任务与阶段

- 阶段：B3 1440×900 在对齐 stride 后修正 HUBP pitch
- 基线：`wujie14-680m` @ `b766c35`
- 实现提交：`ca1a1f9`
- 对应现场：`docs/local/hidpi-b3-flip-aligned-result-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_dscl_regs.h` | `rb_dscl_words_build()` 的 HUBP pitch 改回 `src_w - 1`（1440→2879，1600→3199） | 是（既有 HUBP0 pitch 字段写值） |
| `src/fbkext/RBAMDFramebuffer.cpp` | flip pitch 探针 `PitchExp` 改回 scaled 宽度（1440→2880，1600→3200） | 否 |
| `tools/hosttest/b3_test.c` | 2880 期望 pitch 更新回 0xB3F（2879） | 否 |
| `docs/JOURNAL.md` | 3bnd-in 记录 | 否 |

## 3. 实验依据

- 对齐实验实测：WindowServer 实际提交 `FlipPitch=2880`，即使驱动报告
  `bytesPerRow=11776`（2944px）；因此 HUBP pitch 2943 与实际面不匹配。
- 本实验保持对齐 `getPixelInformation().bytesPerRow`（11776）以让 Display
  Pipe 事务继续通过，同时把 HUBP pitch 写回实际 2880 行距（2879）。
  这样保持事务通过且 HUBP 读取行距与 WindowServer 翻转面一致。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `6622B3B9-7268-38F5-A706-0FE696D9637F` |
| 未做 | 安装/重启/选择 1440 | 未验证 |

## 5. 用户验证步骤

1. 安装新 UUID 并重启；若复现 1440，需 `-rbgpufb1440diag` + 四个 B3 token；
2. 选择 1440 并等待 10 秒；
3. 期望：
   - `RBFBCapPlanHubpPitch=2879`、`RBFBCapHubpVpDim=117967680`
   - `RBFBAmtrFlipPitchExp=2880`、`RBFBAmtrFlipPitch=2880`、`Bad=0`
   - `RBFBAmtrSetsSinceApply>0`（事务仍通过）
   - 屏幕应不再花屏；
4. 若仍花屏，记录 `RBFBCap*`、`RBFBAmtrFlipPitch*` 和 WindowServer 是否
   再次出现 `Fallback GPU Display Pipe`，并删除 diag token 重启。

## 6. 边界

- 1440 仍默认禁用；若仍失败，下一步需确认 WindowServer 是否真的按 2880 行距
  分配资源（当前 flip pitch 实测为 2880，支持此配置）。
