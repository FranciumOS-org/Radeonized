# 子代理分析报告 — 1600×1000 光标范围仍为 1280×800 的修正诊断

> 说明：子代理因上游免费模型限流未能启动，本分析按同一任务清单由总指挥代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 采集数据

环境：1600×1000 scaled 模式（active/backing 3200×2000，scan 2560×1600），
`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=1`，当前加载构建
`14953A61-5B69-3CA5-9291-F2B8EC2F37E2`（含 raw cursor 诊断 + hx 换算）。

鼠标大致在屏幕中央：

```text
RBFBCurRaw        = raw=2052,1292 scaled=1 active=3200x2000 scan=2560x1600
RBFBCurPipe0      = pos=06690409  (= 1641,1033 scanout after hx)
NSEvent.mouseLocation = (1030.26, 344.47)
```

鼠标滑到“能到的右下角”：

```text
RBFBCurRaw        = raw=3188,1988 scaled=1 active=3200x2000 scan=2560x1600
RBFBCurPipe0      = pos=09f60636  (= 2550,1590 scanout after hx)
NSEvent.mouseLocation = (1599.98, 0.016)
```

## 2. 关键推理

1. `raw` 是 `NSEvent.mouseLocation` 的约 2 倍（中央与右下均如此），所以
   IOGraphics 传入的 x/y 是 **backing 像素坐标（0..3200 / 0..2000）**。
2. 3bnd-hx 把 raw 再乘 0.8（`geoW/scaled_w`）后写入 `CURSOR_POSITION`：
   - 中央 raw 2052,1292 → pos 1641,1033；
   - 右下 raw 3188,1988 → pos 2550,1590。
3. 用户看到的可用光标范围仍是 **1280×800 逻辑**（正好是 1600×1000 再乘 0.8），
   光标与点击位置错位；说明 `CURSOR_POSITION` 写入的坐标**还会被 DPP DSCL
   再按相同 0.8 比例缩放**。
4. 换算链因此变成 `logical × 2 (IOGraphics) × 0.8 (hx) × 0.8 (DPP)` =
   `1.28 × logical`；光标在逻辑 1600 时只会到达物理 2048（= 逻辑 1280），
   这让可见范围恰好停在 1280×800。此前“光标平面不随 DPP 缩放”的假设被
   这组实测排除。

## 3. 根因

**3bnd-hx 的坐标缩放与 DPP 缩放重复相乘。**

- HUBP cursor 的实际坐标空间是 **scaled backing 坐标（3200×2000）**，
  再被 DPP DSCL 缩放到 2560×1600 scanout；
- 因此 `CURSOR_POSITION` 应直接写入 IOGraphics 的 raw backing 坐标，
  不应再乘 `geoW/scaled_w`；
- 原始问题（revert hx 后光标消失）并不是坐标需要缩放，而是
  `rb_cursor_place(..., geoW=2560, geoH=1600, ...)` 用 **scanout 尺寸**
  裁剪 **backing 坐标**，导致 raw≥2560 / 2000 被拒绝。

## 4. 正确的修复方向（下一步实施）

1. `setCursorState()` 恢复使用 raw x/y（不回退到 hx 的 0.8 缩放）；
2. `rb_cursor_place()` 的 `screen_w/screen_h` 改为当前 scaled 模式的
   `activeW/activeH`（3200×2000），使 raw 3188,1988 被接受；
   native 模式仍使用 `geoW/geoH`（2560×1600）；
3. `src_x` 与 `CURSOR_DST_OFFSET` 使用 raw 坐标（与 cursor 平面坐标空间一致）；
   如需验证 `rb_cursor_dst_x` 的参考时钟换算，再做单独实测；
4. 期望：右下方 raw 3188,1988 被接受，光标经 DPP 缩放后落在屏幕右下；
   点击位置与视觉位置一致；
5. 仍需验证光标图片尺寸/class（scaled 模式下 `cls` 与 64/128 的选择）是否
   与 DPP 缩放匹配。

## 5. 结论

新的 raw 数据证明：3bnd-hx 缩放不应存在，DPP 已经会对光标平面做缩放。
正确修复是**保留 raw backing 坐标，同时把光标裁剪边界从 scanout 2560×1600
改为 scaled backing 3200×2000**。这也是之前 1280×800 限制与点击错位同时出现
的直接解释。
