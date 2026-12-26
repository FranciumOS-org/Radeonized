# 子代理执行报告 — 回退 3bnd-hx 光标坐标缩放（B3 1600×1000）

## 1. 任务与阶段

- 阶段：B3（HiDPI scaled tier）光标坐标修复回退
- 基线提交：`f8a197d`（`docs(local): B3 cursor mismatch analysis and acceptance`）
- 回退目标：`9cdf953`（`fbkext: map B3 scaled cursor coordinates from backing to scanout [3bnd-hx]`）
- 回退提交：`c354cd1`（`Revert "fbkext: map B3 scaled cursor coordinates from backing to scanout [3bnd-hx]"`）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-cursor-mismatch-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebufferCursor.cpp` | 删除 `scaledActive` 下的 backing→scanout 坐标缩放，恢复直接把 IOGraphics 传入的 x/y 交给 `rb_cursor_place()`（回到 hx 之前行为） | 否（仅光标定位值来源还原，无写路径变化） |
| `src/common/rb_cursor.h` | 删除 `rb_cursor_scan_coord()` 辅助函数 | 否 |
| `tools/hosttest/cursor_test.c` | 删除 hx 新增的坐标缩放测试 | 否 |
| `docs/JOURNAL.md` | 删除 hx 追加的 `3bnd-hx` 记录 | 否 |

## 3. 实现说明

- 做了什么：
  - 执行 `git revert --no-edit 9cdf953`，生成回退提交 `c354cd1`（4 files changed, 1 insertion(+), 93 deletions(-)）。
  - 回退后 `setCursorState()` 再次以原始 `x, y` 调用 `rb_cursor_place(x, y, curCls, curCls, geoW, geoH, ...)`。
  - 未触碰 B3 写入路径修复、光标分析/验收文档及其他无关提交；`docs/local/` 保持未改动（本报告为新增未提交文件）。
- 新增/修改的 API、诊断键、默认 token：无新增；移除 `rb_cursor_scan_coord()`；无诊断键/boot-arg/默认行为变更。
- 明确未做什么：
  - 未修改 scaled mode 的 `nominalWidth/Height`、HiRes 标志等元数据（分析文档指出的更上层 1280×800 限制仍待后续单独修复）；
  - 未修改光标图像尺寸/class、HUBP/DPP 写路径；
  - 未安装/加载/卸载 kext，未 sudo，未改 boot-args，未切换显示模式；
  - 工作区原有的未提交 `tools/modeset.m` 与未跟踪 `tools/re/__pycache__/` 未纳入本次提交。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`，`0 FAIL`） |
| fbkext 构建 | `make fbkext` | 构建成功；UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` (x86_64) |
| 其他 | `git show --stat HEAD` / `git diff HEAD~1 HEAD` 确认仅回退 hx 的 4 个文件；`git status` 确认 `docs/local/` 未改动、仅保留原有 `tools/modeset.m` 与 `tools/re/__pycache__/` | — |

## 5. 实机/用户验证

- 用户提供读数（如有）：本报告未新增实机读数；回退依据为 `docs/local/hidpi-b3-cursor-mismatch-analysis.md` 记录的 B3 1600×1000 现象（`CGDisplayBounds (0,0,1600,1000)`、`NSScreen.main.frame (0,0,1600,1000)`、`RBFBScaledActive=Yes`、`RBFBHubpActiveW=2560`、`RBFBCurPipe0 pos=048e03d3`，即光标/点击被限制在 1280×800 且与点击错位）。
- 对照/回归指标：预期回退后光标 range 恢复为 hx 之前的映射（不再额外乘 0.8），需实机确认光标可覆盖当前逻辑范围且点击不错位；native 1280×800/2560×1600 行为不变。
- 未验证项：尚未在实机加载 `6FD45046-...` 构建确认光标/点击恢复情况；`docs/local/hidpi-b3-cursor-mismatch-analysis.md` 指出的窗口最大化/Dock 仍按 1280×800 的限制尚未解决。

## 6. 风险与遗留

- 未闭合问题：
  - 回退只移除 hx 的 0.8 缩放；分析文档 3.2 节的更上层问题仍在：scaled mode 的 `nominalWidth/Height` 仍报告 backing 3200×2000、`kDisplayModeValidForHiResFlag` 未置位（`RBFBHiDpiArmed=No`），窗口系统逻辑工作区仍可能表现为 1280×800。
  - IOGraphics 在 Tahoe 26.7.x 送入 `setCursorState` 的精确坐标空间（逻辑 vs backing）仍需实机诊断键（原始 x/y 与逻辑宽高）确认。
  - 光标 64px 在 backing 3200 模式下的视觉尺寸是否需缩放未定。
- 回滚路径：本回退提交 `c354cd1` 可随时 `git revert` 恢复 hx 行为；无硬件写路径/默认值变更，风险低。
- 需要总指挥决定的事项：下一步按分析文档第 5 节建议，先修正 `getInformationForDisplayMode()` 对 scaled slot 的逻辑 nominal 与 HiRes 标志（并新增 hosttest 锁定），再实机确认 IOGraphics 光标坐标范围后决定是否需要任何缩放。

## 7. 子代理结论

- 是否达成阶段目标：是。已按授权回退 `9cdf953`，hosttest 全过，fbkext 重新构建并记录新 UUID。
- 是否可进入下一阶段：是（待总指挥/用户决策是否实施 scaled mode 元数据逻辑尺寸修复）。
- 子代理签名/日期：Particle-1 / 2026-12-26
