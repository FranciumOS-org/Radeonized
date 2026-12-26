# 子代理分析报告 — B3 1600×1000 模式下光标仅显示在 1280×800 区域

> 说明：子代理因上游免费模型限流未能启动，本分析按同一任务清单由总指挥代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 现象

当前 B3 已成功切换到 1600×1000 逻辑 / 3200×2000 backing 模式并显示正常。
硬件光标在左上约 1280×800 的逻辑区域内可见、可点击；超出该区域后光标消失，
但鼠标点击仍有效。

## 2. 运行时证据

当前 B3 状态（成功切换后）：

```text
RBFBScaledActive       = Yes
RBFBScaledActiveIdx    = 1
RBFBScaledWrites       = 1
RBFBScaledWriteOk      = 1
RBFBReadbackOk         = 1
RBFBScaledWhy          = 0
RBFBScaledRollbackFails= 0
RBFBHubpWrites         = 112844
RBFBModeCur            = 100
RBFBHubpPitch          = 2559
RBFBHubpActiveW        = 2560
RBFBCurState           = on=1 reserved=1 live=1 why=0 images=669 written=669 refused=0 states=13672 cls=64 ...
RBFBCurPipe0           = ctl=03000301 addr=01040000 hi=f4 size=00400040 pos=092203be ...
```

显示模式（CG/system_profiler）：

```text
current 1600x1000 pixel 3200x2000 120.0Hz
Resolution: 3200 x 2000
UI Looks like: 1600 x 1000 @ 120.00Hz
```

可见光标区域的边界 1280×800 恰好等于：

- 1280/1600 = 0.8，800/1000 = 0.8；
- 同时 1280×800 也是 native 2560×1600 的一半逻辑尺寸，
  即物理扫描区域 2560×1600 对 2× 坐标的映射边界。

## 3. 根因定位

关键代码在 `src/fbkext/RBAMDFramebufferCursor.cpp:160-170`：

```c
const struct rb_cursor_pos p =
    rb_cursor_place(x, y, curCls, curCls, geoW, geoH, visible ? 1 : 0);
```

`rb_cursor_place()`（`src/common/rb_cursor.h:85-99`）使用 `geoW/geoH`
（native 扫描宽度 2560×1600）作为屏幕裁剪边界。当前 scaled 模式下：

- `getPixelInformation()` 对 scaled slot 返回 `activeWidth = scaled_w = 3200`、
  `activeHeight = scaled_h = 2000`、`bytesPerRow = 3200*4`；
- IOGraphics 因此以 **backing 像素坐标**（0..3200 / 0..2000）传递光标位置；
- 硬件光标平面实际按 **扫描输出坐标**（2560×1600）定位，未随 DPP DSCL
  缩放（否则不会出现“1280×800 边界”这种精确对应）；
- `setCursorState()` 未将 backing 坐标按 `geoW / scaled_w`（本例 0.8）
  换算，直接把 backing x/y 写入 `CURSOR_POSITION`；同时 `rb_cursor_place`
  在 `x >= geoW` / `y >= geoH` 时直接拒绝（`enable=0`）。

因此：
- backing x 从 0→2560（逻辑 0→1280）时还能落在物理 2560 扫描宽度内；
- x>2560（逻辑 >1280）时 `rb_cursor_place` 拒绝并使光标消失；
- 同样，y>1600（逻辑 >800）时消失；
- 鼠标输入/合成器仍在工作，所以点击正常。

## 4. 受影响函数与代码位置

| 位置 | 问题 |
|---|---|
| `src/fbkext/RBAMDFramebufferCursor.cpp:160-170` | `rb_cursor_place` 用 `geoW/geoH` 而不是当前模式 backing 尺寸，且未做 backing→scanout 缩放 |
| `src/common/rb_cursor.h:85-99` | `rb_cursor_place` 的 `screen_w/screen_h` 调用者需传换算后的扫描坐标；`src_x` 也必须是扫描坐标 |
| `src/fbkext/RBAMDFramebuffer.cpp` `getPixelInformation()` | 对 scaled slot 返回 backing 尺寸是对的；本问题不在 getter，而在 cursor 消费者未处理两者差异 |
| `src/fbkext/RBAMDFramebufferB3.cpp` | scaled slot 激活后 `RBFBScaledActive`/`ActiveIdx` 已可读，但 cursor 路径没有读取当前 active scaled 尺寸 |

## 5. 最小修复方向（本轮不实施）

1. 在 `RBAMDFramebuffer` 记录当前 active scaled backing 尺寸（或在
   `setCursorState` 内通过当前 `scaledActive` / `scaledActiveSlot` 取得
   `scaled_w/scaled_h`）；无 scaled 模式时保持 `geoW/geoH`。
2. `setCursorState` 读取 IOGraphics 传入的 backing x/y 后，按比例转换：
   - `scan_x = x * geoW / active_w`（1600×1000 → 0.8*x）；
   - `scan_y = y * geoH / active_h`；
   - 再把 `scan_x/scan_y` 交给 `rb_cursor_place(..., geoW, geoH, ...)`，
     并让 `src_x`（用于 `CURSOR_DST_OFFSET`）同样使用 `scan_x`。
3. 光标图片尺寸目前为硬件 64×64；在 scaled 模式下若视觉尺寸需要精确，还需
   评估是否把 `curCls` 按 `geoW/active_w` 缩放，或在 HUBP cursor 处参与
   DSCL。位置修复应先独立验证，不要和尺寸/缩放器改动混在一起。
4. 用 hosttest 固定坐标换算边界与裁剪（1600×1000、2560×1600、负坐标、
   边缘），并保留原有 native 模式行为。

## 6. 验证步骤（修复后）

1. 选择 1600×1000，确认 `RBFBScaledActive=Yes`。
2. 将光标移动到逻辑区域的右下角（约 1599,999）和中间位置，确认光标
   物理位置对应并可见；确认 `RBFBCurPipe0` 的 x/y 不超过 2560×1600 的
   物理扫描范围。
3. 确认无 scaled 模式（native 1280×800、2560×1600）时行为不变。
4. 回归检查 `RBFBCurState refused=0`、`RBFBScaledWriteOk=1`、
   `RBFBReadbackOk=1`。

## 7. 未知

- 硬件 cursor 平面是否可被 DPP DSCL 缩放尚未实机确认；因此先按“不缩放，
  位置需要换算”的最小方案分析。
- 光标图片物理大小是否应与逻辑尺寸按比例缩小（64→约 51 px）尚未确认；
  如需要，是在 cursor 寄存器侧还是通过软件 cursor 处理需另行验证。
