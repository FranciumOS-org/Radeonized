# 总指挥验收报告 — 切换后菜单栏亮度 100% 运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-switch-brightness-sync-runtime-report.md` 及提交 `f0165c3`
基线：`wujie14-680m` @ `30ebfe0`
采集文件：`/Users/monoku/Desktop/亮度调整.txt`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 驱动读数 | 总指挥复核：`RBFBBlLastLevel=19778`、`LastCount/Readback=19314` 全程不变；早/10s 快照 `brightness`/`linear-brightness`/`usable-linear-brightness` 均 19778；`ParmSetFails/Refuse/DeadReads` 为 0；与报告一致 | 通过 |
| HistRing 解码 | 基线为 key2 从 23204→19778 的用户 ramp；切换后新增 9 条 all asked=19778（1 usable 按设计拒绝）；无 65536/更高值，计数无丢失 | 通过 |
| 候选判定 | C1/C3/C5/C6 排除、C2 未证实、C4 最受支持；明确区分 C4a/C4b 且未定论；未把驱动外现象说成驱动 bug | 通过 |
| 下一步建议 | 给出只读实验（复现后不拖滑块、按一次亮度减并抓 HistRing 判断 C4a vs C4b），以及不伪造值/不写切换路径背光/不碰睡眠的边界 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`f0165c3`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交）；未提交用户桌面文件 | 通过 |
| 报告格式 | 符合模板，区分用户观测/文件读数/分析判读 | 通过 |

## 2. 验收结论

**通过（3bnd-jh 运行时分析）。** 驱动与 `AppleBacklightDisplay` 的亮度字典
均一致在 19778（约 30%），切换时收到的 9 条同步写入也全是 19778，未见过 100%
写入/拒绝；菜单栏 100% 与热键起点属于驱动外（CoreBrightness/控制中心缓存）
表现。当前不修改驱动，待用报告第 8 节只读实验区分 UI 缓存（C4a）与
CoreBrightness 内部状态被重置（C4b）；睡眠路径不涉及。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
