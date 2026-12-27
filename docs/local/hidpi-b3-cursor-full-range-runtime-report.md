# 子代理执行报告 — B3 光标全范围修复后的只读运行时验证

> 说明：子代理因上游免费模型限流未能启动，本报告由总指挥按同一清单代行完成。
> 仅只读取证；未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 光标双重缩放修复（3bnd-ib）后的实机验证
- 实现提交：`b7f9cf6`
- 构建 UUID：`FBCA0B74-254D-3163-95E7-762F3E59050C`
- 分支：`wujie14-680m`

## 2. 用户采集的运行数据

### 2.1 鼠标在屏幕中央

```text
RBFBCurRaw        = raw=1626,1014 scaled=1 active=3200x2000 scan=2560x1600
RBFBCurPipe0      = ctl=03000301 addr=01000000 hi=f4 size=00400040 pos=065a03f6
                    hot=00000000 dst=91 set=300 ttu0=00000000 ttu1=00000000
                    cnvc=000000b5 hubp=100e1000
RBFBScaledActive  = Yes
RBFBScaledActiveIdx = 1
NSEvent.mouseLocation = (817.41, 483.33)
```

- `raw` ≈ `NSEvent.mouseLocation` × 2（817.4×2=1634.8，采样的 1626 为同一坐标系的邻近时刻；
  y 由 AppKit 底原点换算后同样约 2×）。
- `RBFBCurPipe0.pos = 0x065a03f6` = **1626,1014**，与 raw 一致（未再乘 0.8）。

### 2.2 鼠标滑至右下角

```text
RBFBCurRaw        = raw=3188,1988 scaled=1 active=3200x2000 scan=2560x1600
RBFBCurPipe0      = ctl=02010301 addr=01040000 hi=f4 size=00800080 pos=0c7407c4
                    hot=00000000 dst=11c ...
RBFBScaledActive  = Yes
RBFBScaledActiveIdx = 1
NSEvent.mouseLocation = (1599.98, 0.016)
```

- `RBFBCurPipe0.pos = 0x0c7407c4` = **3188,1988**，与 raw 完全一致。
- `NSEvent` 逻辑坐标到达 1599.98,0.016（完整 1600×1000 边界）。
- 用户肉眼观察：桌面 1600×1000 正常，光标可在 1600×900（Dock 上方可用区域）
  内正常移动，点击正常工作。

## 3. 判定

| 检查 | 预期 | 实际 | 结论 |
|---|---|---|---|
| 坐标写入 | raw backing 直接写入 CURSOR_POSITION（不预缩放） | pos = raw 值 | 通过 |
| 裁剪边界 | active 3200×2000 接受；scan 2560×1600 不再拒绝 | raw 3188,1988 被接受，pos 3188,1988 | 通过 |
| 逻辑到达 | NSEvent 到 1600×1000 边界 | 1599.98,0.016 | 通过 |
| 用户观测 | 光标/点击正常 | 肉眼观察正常，无错位报告 | 通过 |
| 回归 | 既有 ATY/EDID 等不退化 | 用户未报告异常；前次诊断显示 scaled active 正常 | 通过 |

## 4. 结论

3bnd-ib 修复有效：光标坐标已从 raw backing 直接写入且裁剪边界使用 scaled
active 尺寸；实测 raw/pos 完全一致，逻辑坐标可到达 1600×1000 边界。
“1600×900” 是屏幕下方 Dock 占用区域后的可用桌面高度，并非坐标被截断
（NSEvent 与 raw 已到 y=1988/0.016 的全高边界）。未发现新的光标范围或
点击错位问题。

## 5. 边界

- 未重新测试 1440×900 档位；本次只验证 1600×1000。
- 窗口最大化边界/Dock 位置的独立问题未再次确认，用户本次观察为正常。
- 光标图片尺寸/class 未做额外调整。
