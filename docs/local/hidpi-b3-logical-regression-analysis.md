# 子代理分析报告 — 3bnd-hy 元数据修改导致的 2×2 花屏与输入错位

> 说明：子代理因上游免费模型限流未能启动，本分析按同一任务清单由总指挥代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args、未切换模式。

## 1. 现象

用户在 1600×1000 B3 模式下，应用 3bnd-hy 元数据修改并选中该档位后：

- 屏幕出现 2×2 四分屏重复画面（顶部 2 个、第二排 2 个）；
- 鼠标只能操作到第一行第一个和第二行第一个桌面区域（可跨两块滑动）；
- 点击位置与触发位置错位；
- 用户已切回 1280×800，恢复正常。

## 2. 与 3bnd-hy 修改的关系

3bnd-hy（提交 `f1f8b97`）把 scaled 模式的
`getInformationForDisplayMode()` / `validateDetailedTiming()` 改为：

```c
nominalWidth  = slot->scaled_w / 2;   // 1600
nominalHeight = slot->scaled_h / 2;   // 1000
flags = rb_b3_mode_flags(1, kDisplayModeValidForHiResFlag);
```

而此前已经正确显示 1600×1000 屏幕、仅存在光标范围问题的版本使用的是：

```c
nominalWidth  = slot->scaled_w;       // 3200
nominalHeight = slot->scaled_h;       // 2000
flags = rb_b3_mode_flags(hidpiArmed ? 1 : 0, ...); // 0x3（无 HiRes 位）
```

与此同时，`getPixelInformation()` 始终返回 backing：
`activeWidth=3200`, `activeHeight=2000`；V2 timing 中
`horizontalActive=2560`, `horizontalScaled=3200`。

## 3. 根因

2×2 重复画面是典型的 **逻辑表面尺寸与扫描/backing 表面尺寸不一致** 表现：
系统按 3bnd-hy 报告把表面当成 1600×1000 逻辑（HiDPI 1x 逻辑），而下游 DPP
仍以 2560×1600 扫描、3200×2000 的 backing 数据读取，导致同一表面在水平
和垂直方向各重复 2 次（1600×1000 铺成 2×2 覆盖 3200×2000）。

- `kDisplayModeValidForHiResFlag` 被无条件置位 + nominal 改成一半，使
  CoreDisplay/窗口服务器认为该模式是另一套（逻辑表面 1600×1000）模式；
- 但 `getPixelInformation()` 的 active 仍是 backing 3200×2000、timing 的
  scaled 也仍是 3200×2000，两个契约不再一致；
- 鼠标只能覆盖第一行/列两个看似相同的桌面，点击位置错位，正是表面映射与
  实际扫描比例不匹配的输入/输出后果（并非光标坐标 0.8 缩放的问题；该改动此前
  已回退）。

因此 **3bnd-hy 对 nominal/HiRes 位的改法本身是错误的**，违反了与既有 B3
timing/PI 契约的一致性；旧分析文档也记录了“nominal=backing、缺 HiRes 位
时屏幕能正常显示”的运行时证据。

## 4. 修复方向

1. 先回退 `f1f8b97`（3bnd-hy），恢复：
   - scaled 模式 `nominalWidth/Height = scaled_w/scaled_h`（backing）；
   - flags 使用 `rb_b3_mode_flags(hidpiArmed ? 1 : 0, kDisplayModeValidForHiResFlag)`。
   这样回到“1600×1000 屏幕显示正常、光标限制在 1280×800”的已知状态。
2. 光标/输入范围问题按原分析处理：先增加 raw x/y 与当前模式 logical/backing
   尺寸的诊断，确认 IOGraphics 送入 `setCursorState` 的坐标空间；不要在模式
   元数据上再猜测修改。
3. 确认原生 1280×800 与 2560×1600 仍正常后再继续实验。

## 5. 结论

**3bnd-hy 的 nominal 减半 + 无条件 HiRes 标志导致了 2×2 重复桌面与输入错位；
该修改应作为回归回退。** 此前的光标范围问题仍未解决，属于另一个待定位问题，
不能用改变模式 nominal 的方式规避。
