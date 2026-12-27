# 子代理执行报告 — 恢复 3bnd-hx 光标坐标换算

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未改变硬件写路径；未安装/加载 kext；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（按 raw cursor 诊断结果恢复 backing→scanout 坐标换算）
- 基线：`wujie14-680m` @ `cac568f`
- 分支：`wujie14-680m`
- 对应分析：`docs/local/hidpi-b3-raw-cursor-diagnostic-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_cursor.h` | 恢复 `rb_cursor_scan_coord()` 纯函数 | 否 |
| `src/fbkext/RBAMDFramebufferCursor.cpp` | `setCursorState()` 在 scaled 模式下将 raw x/y 换算为 scanout 坐标后再 `rb_cursor_place`；同时保留 raw 诊断字段、`RBFBCurRaw` 发布 | 否（只是光标定位寄存器数值的来源） |
| `tools/hosttest/cursor_test.c` | 恢复 hx 的坐标换算测试 | 否 |
| `docs/JOURNAL.md` | 3bnd-ia 记录 | 否 |

## 3. 实现说明

- 根据 raw 诊断：IOGraphics 传入 3200×2000 backing 坐标（raw=1636,1018
  对应逻辑 822,481；raw=3188,1988 对应 1600,0），所以 hx 的坐标换算方向
  正确；恢复它，而保持 3bnd-hy 元数据修改处于回退状态。
- `setCursorState()` 先记录 `curLastX/Y`、scaled/active/scan 几何；
  然后 `scan_x = raw_x * geoW / scaled_w`、`scan_y = raw_y * geoH / scaled_h`
  （只有 scaledActive），再用 `scan_x/scan_y` 调 `rb_cursor_place`；
  `src_x`/`CURSOR_DST_OFFSET` 随 `rb_cursor_place` 使用换算后的值。
- 未修改 `getInformationForDisplayMode` 的 nominal/flags；`RBFBCurRaw` 诊断保留。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed` |
| fbkext 构建 | `make fbkext` | 成功 UUID `14953A61-5B69-3CA5-9291-F2B8EC2F37E2` |
| 提交 | `3dfe771` + `ce98617` | 恢复 hx 并更新 JOURNAL |

## 5. 实机/用户验证

- 尚未安装/重启；未验证 1600×1000 下光标移动范围。
- 预期：raw=3188,1988 → scan=(3188×2560/3200, 1988×1600/2000)=(2550,1590)，
  可被 `rb_cursor_place` 接受；`RBFBCurState live=1`、光标可到右下角。
- 待验证：点击位置是否与光标一致；窗口最大化/Dock 是否仍是独立的元数据
  问题（3bnd-hy 已回退）。

## 6. 风险与遗留

- 光标图片尺寸/class（scaled 模式下 cls=128）未调整；
- 坐标换算恢复后若还有点击错位，应进一步对照 raw/scan/NSEvent 坐标与
  WindowServer 逻辑范围，不得回退到无换算状态；
- 元数据问题（窗口/桌面范围）为独立未闭合项。

## 7. 子代理结论

- 是否达成目标：恢复 hx 坐标换算，hosttest/fbkext 通过；待用户实机验证。
- 执行代行签名/日期：总指挥 2026-12-27
