# 总指挥验收报告 — B3 raw cursor 坐标诊断

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-raw-cursor-diagnostic-report.md`
基线：`wujie14-680m` @ `fe7e6b6`
范围：诊断代码实现/静态验收；不含实机读数与光标行为修复。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 诊断范围 | 仅新增 `RBFBCurRaw` 发布和记录字段；`setCursorState` 仍使用原始 x/y 调用 `rb_cursor_place`，未改定位/裁剪/写寄存器 | 通过 |
| 数据完整性 | `RBFBCurRaw` 同时给出 raw x/y、scaled 标志、active backing 尺寸、scan 尺寸，足以判断坐标空间 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `A0CEC2AE-CC29-3FA1-A5BF-169B58108062` | 通过 |
| 边界 | 报告明确未安装、未实机验证，诊断不会自动修复光标问题 | 通过 |

## 2. 验收结论

**通过（诊断代码实现/静态验收）。** 该构建可用于实机采集 raw cursor
坐标并与 `NSEvent.mouseLocation` 对照。建议用户安装新 UUID 并选择
1600×1000 后，分别移动指针到中心与右下角并回报 `RBFBCurRaw` 与
`NSEvent.mouseLocation`，再根据坐标空间决定是否恢复或修改光标换算逻辑。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
