# 子代理执行报告 — B3 光标双重缩放修复（3bnd-ib）

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未操作硬件写路径；未安装/加载 kext；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（缩放模式光标范围和点击错位修复）
- 基线：`wujie14-680m` @ `1308b8f`
- 实现提交：`b7f9cf6`
- 对应分析：`docs/local/hidpi-b3-cursor-dpp-scale-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebufferCursor.cpp` | `setCursorState()` 不再将 raw 坐标乘 0.8；`scaledActive` 时用 scaled slot 的 3200×2000 作为 `rb_cursor_place` 的裁剪边界，native 仍 2560×1600；raw 诊断保留 | 否（仅 cursor 坐标边界，沿用原寄存器写路径） |
| `src/common/rb_cursor.h` | 删除 `rb_cursor_scan_coord()` | 否 |
| `tools/hosttest/cursor_test.c` | 删除 hx 坐标缩放测试（已不适用） | 否 |
| `docs/JOURNAL.md` | 3bnd-ib 条目 | 否 |

## 3. 实现说明

- 依据 `RBFBCurRaw` 实测：raw 坐标为 2× backing 坐标，hx 的 0.8 缩放让
  `CURSOR_POSITION` 数值变成 scanout 坐标；但 DPP 也对光标平面做了 0.8
  缩放，导致第二次缩放，可见范围止于逻辑 1280×800，点击错位。
- 新逻辑：`x/y` 保持 raw backing 坐标直接传给 `rb_cursor_place`；
  `screen_w/screen_h` 在 scaled 模式下取 `scaledSlots[idx].scaled_w/h`
  （3200×2000），使 raw 3188,1988 不再被 2560×1600 边界拒绝；
  `src_x`/`CURSOR_DST_OFFSET` 随 raw 坐标保持；native 行为不变。
- 未改 `getInformationForDisplayMode` 的 nominal/flags（3bnd-hy 回退保持）、
  HUBP/DPP 写路径或默认 token。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `FBCA0B74-254D-3163-95E7-762F3E59050C` |
| 提交 | `git commit` | `b7f9cf6` |

## 5. 实机/用户验证

- 尚未安装/重启；未验证 1600×1000 光标范围恢复。
- 预期：raw=3188,1988 被接受（active 3200×2000），光标经 DPP 缩放后到
  屏幕右下；点击位置与光标一致；`RBFBCurState live=1`、`refused=0`。
- 注意：`CURSOR_DST_OFFSET` 与图片尺寸仍沿用原路径；如果静态检查出现视觉
  尺寸问题，另行处理。

## 6. 风险与遗留

- 若 DPP 实际不缩放光标，则 raw 3200 坐标会超出屏幕；以实机结果为准，
  当前实测数据支持 DPP 会缩放。
- 窗口最大化/Dock 逻辑范围问题可能独立存在；如仍有问题，使用 raw/scan
  诊断后另行分析。
- `tools/modeset.m` 未提交改动与 `tools/re/__pycache__` 未动。

## 7. 子代理结论

- 是否达成目标：完成实现与静态验证，待用户安装复测。
- 执行代行签名/日期：总指挥 2026-12-27
