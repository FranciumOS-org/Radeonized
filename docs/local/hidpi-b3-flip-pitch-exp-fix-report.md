# 子代理执行报告 — flip pitch 计数按模式重置（3bnd-ij）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 只新增只读探针复位；未安装/加载 kext；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 1440×900 flip pitch 探针歧义修复
- 基线：`wujie14-680m` @ `63dadbe`
- 实现提交：`78f5852`
- 对应报告：`docs/local/hidpi-b3-flip-pitch-probe-runtime-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebufferB3.cpp` | `b3ApplySlot` 成功时清零 `amtrFlipPitch/PitchExp/PitchSets/PitchBad` | 否 |
| `docs/JOURNAL.md` | 3bnd-ij 记录 | 否 |

## 3. 分析及实现

- 上一轮 1440 花屏时 `FlipPitch=3200`、`FlipPitchExp=3200`，但该读数可能在
  1600 模式期间累计：`FlipPitchSets` 从 1674 增至 2263，不能证明这些 flips
  发生在 1440 模式之后。
- 现在每次 B3 scaled apply 成功都会清零上述四个探针字段；切到 1440 后，
  `PitchSets` 只统计新模式下的 flips，`PitchExp` 将是该模式的实际期望宽度
  （1440 diag 下为 2880）。若 Sets>0 且 Pitch=3200 则说明 WindowServer 确实
  未重建 2880 表面；若 Sets=0 则说明没有 1440 后的翻转。
- 不改 B3 写入、快照、恢复、默认启用状态。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `C459A25F-6357-3F6F-B696-60B35855260C` |
| 提交 | `git commit` | `78f5852` |

## 5. 用户验证

安装新 UUID 并重启；若复现 1440，需带 `-rbgpufb1440diag`。选择 1440 花屏后
不切回，立即执行：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E \
'RBFBAmtrFlipPitch|RBFBAmtrFlipPitchExp|RBFBAmtrFlipPitchSets|RBFBAmtrFlipPitchBad|RBFBScaledActiveIdx'
```

判读：
- `PitchSets=0` → 1440 后暂无 flip，不能判断行距；
- `PitchSets>0` 且 `PitchExp=2880`、`Pitch=2880` → 行距正确，排除该轴；
- `PitchSets>0` 且 `PitchExp=2880`、`Pitch=3200` → WindowServer 未重建 2880 面，
  行距假说成立。

## 6. 边界

- 修改仅影响诊断计数，不影响显示行为；默认仍禁用 1440。
