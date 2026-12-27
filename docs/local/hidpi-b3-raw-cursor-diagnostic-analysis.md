# 子代理分析报告 — raw cursor 坐标诊断结论

> 说明：子代理因上游免费模型限流未能启动，本分析由总指挥按同一清单代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 采集数据

环境：1600×1000 scaled 模式（backing 3200×2000，scan 2560×1600），
`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=1`，当前加载构建为
`A0CEC2AE-CC29-3FA1-A5BF-169B58108062`（含 raw cursor 诊断）。

### 屏幕中心

```text
RBFBCurRaw        = "raw=1636,1018 scaled=1 active=3200x2000 scan=2560x1600"
RBFBCurPipe0      = "ctl=03000300 ... size=00400040 pos=066403fa ..."
NSEvent.mouseLocation = x=822.04, y=481.23
```

- `raw x / mouse x = 1636 / 822 ≈ 1.99`
- `raw y` 与 AppKit 顶/底坐标换算后的 2× 值相符（AppKit y 自底向上，
  1000−481=519；519×2=1038，raw y=1018 为采样时刻差异）。

### 屏幕右下角

```text
RBFBCurRaw        = "raw=3188,1988 scaled=1 active=3200x2000 scan=2560x1600"
RBFBCurPipe0      = "ctl=02010300 ... size=00800080 pos=09e00634 ..."
NSEvent.mouseLocation = x=1599.98, y=0.016
```

- `raw x / mouse x = 3188 / 1600 ≈ 1.99`
- `raw y = 1988 ≈ (1000−0.016)×2 = 1999.97`（采样差异/整数舍入）
- 此时 `RBFBCurPipe0` 的 `pos` 仍为上次有效位置 x=0x09e0=2528、
  y=0x0634=1588，说明 `rb_cursor_place(..., geoW=2560, geoH=1600, ...)`
  拒绝了 raw=3188/1988（超出扫描边界），光标被 `curHwOff()` 关闭。

## 2. 结论：IOGraphics 传入的是 backing 坐标

- `raw` 与 `NSEvent.mouseLocation` 约为 **2.0×** 关系；
- 因此 `setCursorState()` 收到的 x/y 是当前 scaled slot 的 backing 像素
  （3200×2000），不是逻辑 1600×1000；
- 必须换算为 scanout 坐标：`scan_x = raw_x × geoW / scaled_w`
  （0.8 倍），然后交给 `rb_cursor_place()`；
- 当前已回退 3bnd-hx 的状态没有这个换算，所以；
  - `rb_cursor_place` 用 `geoW/geoH` 裁剪；
  - raw x≥2560（对应逻辑 x≥1280）或 raw y≥1600（对应逻辑 y≥800）时
    `enable=0`，光标消失；
  - `RBFBCurPipe0.pos` 停在最后有效位置、鼠标输入仍由输入系统处理。

## 3. 对 3bnd-hx 的重新评估

3bnd-hx 的公式与方向是正确的（`raw` 是 backing，需要 0.8 缩放），
但当时用户的观察混入了 **scaled mode 元数据问题**（后续 3bnd-hy 的
nominal/HiRes 改动造成 2×2 花屏与窗口输入错位），且 `-rbgpufbhidpi`
未开、窗口逻辑范围仍有独立的元数据问题。诊断数据证明不应继续使用
“去掉坐标缩放”的状态。

## 4. 建议修复方向

1. 恢复 3bnd-hx 的坐标换算（撤销其 revert），保留 3bnd-hy 的回退；
2. 仅对 scaledActive 模式按 `geoW/scaled_w`、`geoH/scaled_h` 换算 x/y；
3. 在 raw 坐标进入 `rb_cursor_place` 前，先按 backing→scanout 缩放，
   同时确保 `src_x` / `CURSOR_DST_OFFSET` 使用换算后的值；
4. 修复后先检查：right-bottom raw=3188,1988 → scan=2550,1590
   必须被 `rb_cursor_place` 接受（<2560/1600），`RBFBCurState live=1`；
5. 另册处理窗口最大化/桌面范围是否为独立问题（不要再次改 nominal，
   除非有新的实机证据）。

## 5. 未知

- 光标图片尺寸（backing 3200 模式下 `cls=128` 与扫描 2560 的视觉比例）仍需
  独立评估；
- 坐标换算后若出现光标物理位置与点击命中不一致，应进一步核对 WindowServer
  的逻辑坐标系与 DPP 缩放，不在本报告范围内。
