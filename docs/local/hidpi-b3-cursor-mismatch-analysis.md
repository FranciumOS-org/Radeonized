# 子代理分析报告 — 1600×1000 下桌面/光标被限制在 1280×800 区域

> 说明：子代理因上游免费模型限流未能启动，本分析按同一任务清单由总指挥代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 现象

- B3 已选中 `1600×1000`（`3200×2000` backing），系统显示分辨率亦为 1600×1000；
- 但最大化应用窗口被限制在左上约 1280×800；鼠标光标只能移动到 1280×800 边界；
- 光标到该区域底边时落在 Dock 上，且光标与实际点击位置错位；
- 用户描述：左上角 **1280×800 的操作范围被映射到 1600×1000 的屏幕上**。

## 2. 运行时证据

只读读数：

```text
CGDisplayCopyDisplayMode: 1600x1000 pixel 3200x2000 120.0Hz
CGDisplayBounds:          (0,0,1600,1000)
NSScreen.main.frame:      (0,0,1600,1000), backingScaleFactor = 2.0
RBFBScaledActive=Yes, ScaledActiveIdx=1, ScaledWriteOk=1, ReadbackOk=1
RBFBHiDpiArmed=No, RBFBHiDpiLogicalW=1280, RBFBHiDpiLogicalH=800
RBFBHubpActiveW=2560
RBFBCurPipe0: pos=048e03d3  (= x 1166, y 979 packed 16:16)
RBFBAmtrSets=39288, RBFBHubpWrites=39292
```

当前 `getCurrentDisplayMode` 返回 scaled mode id；`getInformationForDisplayMode`
对 scaled slot 返回 `nominalWidth=slot->scaled_w=3200`、`nominalHeight=2000`，
flags = `Valid|Safe`（**不含** `kDisplayModeValidForHiResFlag`，因为
`-rbgpufbhidpi` 未开启）；`getPixelInformation` 返回 active 3200×2000。

## 3. 根因分析

### 3.1 直接原因：cursor 坐标又乘了 0.8

3bnd-hx 在 `RBAMDFramebufferCursor.cpp:147-157` 增加：

```c
if (scaledActive && scaledActiveSlot < RB_B3_MAX_MODES) {
    scan_x = rb_cursor_scan_coord(x, geoW, slot->scaled_w);
    scan_y = rb_cursor_scan_coord(y, geoH, slot->scaled_h);
}
```

即 `scan = x * 2560 / 3200 = 0.8*x`。但实际把操作范围限定为 0..1280×0..800
恰好等于 1600×1000 再乘 0.8，说明 IOGraphics 送入的 x/y 已经位于
**1600×1000 逻辑/窗口坐标系**（与 `NSScreen` 与 `CGDisplayBounds` 一致），
不是 3200×2000 backing 坐标。本修复的 0.8 缩放把光标移动范围压缩到 1280×800；
点击事件仍按 1600×1000 逻辑坐标分发，从而产生光标与点击位置错位。

### 3.2 更上层的 1280×800 限制：scaled mode 的 nominal/flags 仍是 backing

当前 scaled 模式的 `nominalWidth/Height` 被上报为 3200×2000，而真正的逻辑桌面
是 1600×1000；`kDisplayModeValidForHiResFlag` 未置位（因为
`-rbgpufbhidpi` 为 No）。CoreGraphics 通过像素/backing 推导显示了 1600×1000
（`NSScreen` 也显示 1600×1000），但窗口服务器的最大化/视口边界与 Dock 位置
仍沿用前一个 1280×800 逻辑模式，这与“最大化只能到 1280×800、Dock 在
800 底边”一致。也就是说，显示模式元数据与窗口系统使用的逻辑尺寸没有完全
对齐：模式应表达“逻辑 1600×1000 + backing 3200×2000（HiDPI 2x）”，
而不是把 backing 3200×2000 当作 nominal。

### 3.3 现有 hx 测试锁定了错误假设

`tools/hosttest/cursor_test.c` 新增的测试以
`rb_cursor_scan_coord(x, 2560, 3200)` 为正确；这些测试只是证明了函数本身，
没有验证 IOGraphics 实际送入的坐标空间。因此不能作为修复成立证据。

## 4. 关联代码位置

| 位置 | 说明 |
|---|---|
| `src/fbkext/RBAMDFramebufferCursor.cpp:147-157` | hx 的 0.8 坐标缩放；当前导致光标范围 1280×800 与点击错位 |
| `src/fbkext/RBAMDFramebuffer.cpp:1932` | scaled 模式 `nominalWidth = slot->scaled_w`（3200），非逻辑 1600 |
| `src/fbkext/RBAMDFramebuffer.cpp:1780-1790` | `getPixelInformation` 对 scaled slot 返回 backing 3200×2000（可保留） |
| `src/common/rb_b3.h:347` | `rb_b3_mode_flags` 仅在 `hidpiArmed` 时置 HiRes 位；当前 hidpiArmed=No |
| `src/fbkext/RBAMDFramebufferCursor.cpp:163` | `rb_cursor_place` 使用 geoW/geoH 裁剪；需要与逻辑/物理坐标系一致 |

## 5. 建议修复方向（本轮不实施）

1. 先回退/挂起 3bnd-hx 的 0.8 缩放：在 IOGraphics 传入坐标已为逻辑
   1600×1000 时，直接交给 `rb_cursor_place()`；或仅在确认传入的是 backing
   坐标时才缩放，并增加原始 x/y / 当前逻辑宽高的诊断键。
2. 修正 scaled mode 元数据：`getInformationForDisplayMode()` 对 scaled slot
   应报告逻辑尺寸 `nominalWidth=slot->scaled_w/2`（1600）、
   `nominalHeight=slot->scaled_h/2`（1000），并置
   `kDisplayModeValidForHiResFlag`（或至少与 OS 期望一致），同时
   `getPixelInformation()` 继续返回 backing 3200×2000。需要 hosttest 锁定
   这一“逻辑/像素”契约，避免窗口最大化边界、Dock 和光标坐标继续错位。
3. 光标位置：在 `getInformationForDisplayMode` 逻辑尺寸正确后，观察
   IOGraphics 传入 x/y 的实际范围（应 0..1600 / 0..1000）；再决定是否需要
   任何缩放。不要同时改光标图片大小。
4. 验证：1600×1000 下最大化窗口覆盖全屏、Dock 位于 1000 底边、光标可到
   右下角、点击命中位置与光标一致；native 1280×800/2560×1600 回归。

## 6. 结论

当前问题不是 DPP/HUBP 写入失败，而是 **scaled 模式的逻辑/像素元数据与
光标坐标空间不一致**：hx 的 0.8 缩放把已经为 1600×1000 逻辑的坐标压回
1280×800，且 scaled mode 的 nominal 仍报 backing 3200×2000、缺 HiRes 标志，
导致窗口系统的逻辑工作区仍表现得像 1280×800。应先修正元数据与坐标空间，
再做光标坐标缩放判断。

## 7. 未知

- IOGraphics 在 Tahoe 26.7.x 送给 `setCursorState` 的坐标空间精确来源
  （逻辑 vs backing）需通过诊断 x/y 与 NSEvent.mouseLocation / CG bounds
  对照确认；
- 去掉 `kDisplayModeNotPresetFlag` 后系统已能枚举 scaled 模式，但 HiRes 位
  缺省对窗口管理器语义的影响尚未闭合；
- 光标图片 64px 在 backing 3200 模式下的视觉尺寸是否需缩放仍未确定。
