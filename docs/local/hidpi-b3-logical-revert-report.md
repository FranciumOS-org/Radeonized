# 子代理执行报告 — 回退 3bnd-hy 逻辑尺寸元数据修改

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未修改源码之外的文件；未安装/加载 kext；未 sudo；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（回退 3bnd-hy 的 scaled mode 逻辑 nominal/HiRes 改动）
- 基线：`wujie14-680m` @ `1c37688`
- 回退提交：`a13fe11` — `Revert "3bnd-hy: report scaled mode logical size and HiDPI flag"`
- 对应分析：`docs/local/hidpi-b3-logical-regression-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebuffer.cpp` | 恢复 scaled 模式 nominal=scaled_w/h、flags 按 `hidpiArmed` 门控（回退 f1f8b97） | 否 |
| `docs/JOURNAL.md` | 回退 3bnd-hy 条目 | 否 |
| `docs/local/hidpi-b3-logical-revert-report.md` | 本报告（未提交） | 否 |

## 3. 实现说明

- 执行 `git revert --no-edit f1f8b97`，生成 `a13fe11`。
- 恢复 `getInformationForDisplayMode()` 与 `validateDetailedTiming()` 的
  scaled 模式元数据到修改前状态：nominal = 3200×2000 backing，
  `rb_b3_mode_flags(hidpiArmed ? 1 : 0, ...)`；由于当前 `RBFBHiDpiArmed=No`，
  flags 回到无 HiRes 状态。
- 未回退其他 B3 写入/读回修复、光标回退、文档。
- 未进行安装/重启/模式切换。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功，UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` |
| 提交 | `git revert --no-edit f1f8b97` | `a13fe11` |

## 5. 实机/用户验证

- 本次未安装/重启；未验证 1600×1000 是否恢复 2×2 前的正常显示。
- 预期：恢复到 `3bnd-hy` 之前的 1600×1000 屏幕正常状态；光标范围问题仍存在
  （这是独立的未解决问题，不能通过改 nominal 规避）。

## 6. 风险与遗留

- `RBFBHiDpiArmed=No` 时 scaled 模式仍无 HiRes 位；CoreGraphics 仍能枚举
  scaled 模式但光标范围问题未修复。
- 光标/点击坐标错位的根因仍在：需按 `hidpi-b3-cursor-mismatch-analysis.md`
  先做 raw x/y 诊断，不要继续改模式元数据。
- `tools/modeset.m` 的未提交修改与 `tools/re/__pycache__` 保持未动。

## 7. 子代理结论

- 是否达成目标：回退完成，hosttest 与 fbkext 构建通过。
- 下一步：用户安装 `6FD45046...` 新构建确认显示恢复；后续再做光标诊断。
- 执行代行签名/日期：总指挥 2026-12-26
