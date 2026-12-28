# 子代理执行报告 — flip pitch 探针按对齐 stride 比较（3bnd-im）

> 未安装/加载 kext；未修改 boot-args；无硬件寄存器写。

## 1. 任务与阶段

- 阶段：B3 1440×900 512B 对齐 stride 实验后的 flip pitch 探针修正
- 基线提交：`0021847`（分支 `wujie14-680m`）
- 实现提交：见提交 `3bnd-im`
- 对应现场：`docs/local/hidpi-b3-1440-stride-result-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebuffer.cpp` | `setAttribute('amtr')` 只读探针在 `scaledActive` 时用 `rb_dscl_aligned_stride_px(scaled_w)` 作为 `PitchExp`；native 仍用 `geoW` | 否（只读） |
| `tools/hosttest/b3_test.c` | 新增对齐 stride 断言：3200→3200、2880→2944，bytesPerRow 12800/11776 | 否 |
| `docs/JOURNAL.md` | 3bnd-im 记录 | 否 |

## 3. 实现说明

- 做了什么：3bnd-il 后驱动已向 WindowServer 报告对齐 bytesPerRow
  11776（2944 px），但探针仍拿 2880 比较，导致误报 mismatch。现在
  scaled 模式下期望值改为 `rb_dscl_aligned_stride_px(scaled_w)`，native
  保持 `geoW` 不变。
- 新增/修改的 API、诊断键、默认 token：无新增诊断键；既有
  `RBFBAmtrFlipPitch` / `RBFBAmtrFlipPitchExp` / `RBFBAmtrFlipPitchSets` /
  `RBFBAmtrFlipPitchBad` 语义不变。1440 仍默认禁用。
- 明确未做什么：未改 flip 逻辑、未写寄存器、未改 1600 路径、未安装/加载
  kext、未改 boot-args。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过（新增 3200→3200、2880→2944 断言） |
| break-it | 将 `rb_dscl_aligned_stride_px` 临时改为向下取整 | 真实 `FAIL b3:481` / `b3:483` / `b3:506`（3 FAILED）；恢复后字节一致并通过 |
| fbkext 构建 | `make fbkext` | 成功，UUID `D1225267-73E7-3670-99A9-33FD2666D561`（x86_64） |

## 5. 实机/用户验证

- 用户提供读数（如有）：待用户安装新 UUID 后采集。
- 期望关键值：
  - 1440×900（需 `-rbgpufb1440diag`）：`RBFBAmtrFlipPitchExp = 2944`；
    `RBFBAmtrFlipPitch = 2944` 时 `RBFBAmtrFlipPitchBad` 不再增长。
  - 1600×1000：`RBFBAmtrFlipPitchExp = 3200`（与之前一致）。
- 用户采集步骤：
  1. 安装新 UUID `D1225267-73E7-3670-99A9-33FD2666D561` 并重启；1440 测试需
     加 `-rbgpufb1440diag` 并保留四个 B3 token。
  2. 切到 1440×900（或 1600×1000）后执行：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E 'RBFBAmtrFlipPitch|RBFBAmtrFlipPitchExp|RBFBAmtrFlipPitchSets|RBFBAmtrFlipPitchBad|RBFBScaledActiveIdx'
```

  3. 判读：1440 下 `Exp=2944` 且 `Pitch=2944`、`Bad=0` 说明 WindowServer
     实际 flip 面与对齐 stride 一致，行距假说可排除/确认；`Sets=0` 表示
     未捕获到 flip，不能作结论。
- 未验证项：实际安装与实机读数尚未进行。

## 6. 风险与遗留

- 未闭合问题：1440 仍花屏（已有 29 次 amtr，问题可能在 HUBP/DPP 对
  2944 对齐面与 2880 active/viewport 的处理）。
- 回滚路径：回退本次提交即可，探针恢复 2880 期望；不影响显示写路径。
- 需要总指挥决定的事项：是否基于新的对齐 pitch 读数继续排查 64px 行尾
  填充与 DPP 缩放宽度。

## 7. 子代理结论

- 是否达成阶段目标：是（探针期望已对齐，测试通过）。
- 是否可进入下一阶段：待用户实机确认 `PitchExp=2944` 后继续。
- 子代理签名/日期：Particle-1 / 2026-12-28
