# 子代理执行报告 — B3 1600×1000 光标裁剪修复（3bnd-hx）

## 1. 任务与阶段

- 阶段：B3（HiDPI scaled tier）光标坐标映射修复
- 基线提交：`113335b`（`docs(local): B3 cursor area analysis and acceptance`）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-cursor-area-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_cursor.h` | 新增纯函数 `rb_cursor_scan_coord()`：backing→scanout 坐标换算（向零截断，零/相等尺寸为恒等） | 否 |
| `src/fbkext/RBAMDFramebufferCursor.cpp` | `setCursorState()` 在 `scaledActive` 时读取 active slot 的 `scaled_w/h`，换算 x/y 后交给 `rb_cursor_place()`；`src_x` 随之使用换算后坐标 | 否（仅光标寄存器定位值来源变化，无新增写路径） |
| `tools/hosttest/cursor_test.c` | 新增正向/负向缩放、边缘、1600×1000/3200×2000 与 2560×1600、2880×1800、无缩放恒等、裁剪边界测试 | 否 |
| `docs/JOURNAL.md` | 追加 `3bnd-hx` 记录 | 否 |

## 3. 实现说明

- 做了什么：
  - `rb_cursor_scan_coord(v, scan, backing)` 使用 `(int64_t)v * scan / backing`，C 整数除法向零截断，正负坐标行为一致；`scan == 0`、`backing == 0` 或两者相等时原样返回 `v`。
  - `RBAMDFramebuffer::setCursorState()` 仅在 `scaledActive && scaledActiveSlot < RB_B3_MAX_MODES` 时调用换算，`scan_x/scan_y` 传给 `rb_cursor_place(..., geoW, geoH, ...)`，`rb_cursor_place()` 产出的 `src_x` 自动为 scanout 坐标并用于 `CURSOR_DST_OFFSET`。
  - IOGraphics 在 scaled 模式下按 `getPixelInformation()` 返回的 backing 尺寸（如 3200×2000）传坐标；硬件光标平面位于 2560×1600 scanout 坐标系，因此 1600×1000 逻辑模式下 0.8 缩放将逻辑 1280×800 映射回全屏。
- 新增/修改的 API、诊断键、默认 token：新增 `rb_cursor_scan_coord()` 纯函数；无新诊断键，无新 boot-arg，无默认行为改变。
- 明确未做什么：
  - 未修改光标图像尺寸/class、`curAttributes()`、HUBP/DPP 写路径；
  - 未修改 `getPixelInformation()` 返回 backing 尺寸的行为；
  - 未做 DPP DSCL 光标缩放或 64→约 51 px 视觉尺寸调整（见第 6 节）；
  - 未安装/加载 kext，未 sudo，未改 boot-args，未切换显示模式。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`） |
| break-it | 临时将 `rb_cursor_scan_coord()` 改为 `return v`，`make hosttest` 出现 7 条真实 `FAIL cursor:`（含 `hosttest: 7 FAILED`），恢复后再次 `make hosttest` 全部通过 | 破坏点被测试捕获，恢复通过 |
| fbkext 构建 | `make fbkext` | 构建成功；UUID `9DF3CCD4-197F-3407-8C32-3778D43A8DC7` (x86_64) |
| 其他 | `git diff` 确认仅预期源码/测试/文档变更（工作区另有未提交的 `tools/modeset.m` 与 `tools/re/__pycache__/`，不属于本次提交） | — |

提交：`9cdf953` — `fbkext: map B3 scaled cursor coordinates from backing to scanout [3bnd-hx]`，包含 source/tests/JOURNAL。

## 5. 实机/用户验证

- 用户提供读数（如有）：本报告未新增实机读数；分析依据为 `docs/local/hidpi-b3-cursor-area-analysis.md` 记录的 B3 成功切换后状态（`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=1`、`RBFBScaledWriteOk=1`、`RBFBReadbackOk=1`、`RBFBModeCur=100`、`RBFBHubpActiveW=2560`）。
- 对照/回归指标：
  - 修复后应在 1600×1000 逻辑 / 3200×2000 backing 模式下，光标可移动到逻辑右下角（约 1599,999），`RBFBCurPipe0` 的 x/y 不超过 2560×1600 扫描范围；
  - 无 scaled 模式（native 1280×800 / 2560×1600）行为不变；
  - `RBFBCurState refused=0`、`RBFBScaledWriteOk=1`、`RBFBReadbackOk=1` 保持。
- 未验证项：尚未安装/加载新 kext，未在实机验证光标位置与视觉尺寸。

## 6. 风险与遗留

- 未闭合问题：
  - 硬件 cursor 平面是否可被 DPP DSCL 缩放尚未实机确认；当前方案按“不缩放，仅位置换算”实施。
  - 光标图像在 scaled 模式下的物理大小是否应随逻辑尺寸缩小（64→约 51 px）尚未确认；如需处理，应另行评估 cursor 寄存器侧或软件 cursor 方案，不与位置修复混合。
  - 负坐标经向零截断后与 `rb_cursor_place()` 的 hot-spot/裁剪边界交互已在 hosttest 固定，但实机负坐标（光标移出边缘）行为仍建议回归。
- 回滚路径：单独回退提交 `9cdf953` 即可恢复原行为；无硬件寄存器写路径变化，无 boot-arg/默认值变更。
- 需要总指挥决定的事项：是否安装新构建并切换到 1600×1000 做实机光标位置验收。

## 7. 子代理结论

- 是否达成阶段目标：是。最小位置换算修复已实现并通过 hosttest、break-it 与 fbkext 构建。
- 是否可进入下一阶段：是（待用户实机验证 1600×1000 光标区域恢复情况；光标视觉尺寸问题另开阶段评估）。
- 子代理签名/日期：Particle-1 / 2026-12-26
