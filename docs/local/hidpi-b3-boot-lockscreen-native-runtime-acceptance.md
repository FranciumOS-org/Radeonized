# 总指挥验收报告 — 开机锁屏 native 1280x800 → 1440x900 运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-boot-lockscreen-native-runtime-report.md` 及提交 `a6e2ec2`
基线：`wujie14-680m` @ `3382d7c`
构建 UUID：`FF1C397F-A255-3667-AF2B-9D17CEF8A45B`（用户已安装）

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 数据事实核对 | 总指挥复核 `rb-before.txt`：`FirstScaledValid=1`、`Seq=3`、`Asked=200`、`Ret=0`、`ActiveBefore=0xffffffff`、`FlipsBefore/After=113/113`、`FramesDelta=2`、`Writes 0→1`、`Restores 0→0`，与报告一致 | 通过 |
| 日志时间线核对 | 总指挥复核 `rb-boot-log.txt`：`Setting mode 0x0` 21:42:32.207、`0x64` 21:42:33.300、`0xc8` 21:42:34.121，两次独立 reconfiguration 33.356–33.407 / 33.771–34.299，与报告一致 | 通过 |
| 结论边界 | 正确指出 native 先上屏（113 次 flip）、首次 1440 apply 一次成功无回滚、`FlipsDelta=0`、`FramesDelta=2`；A/B/C 窗口无法区分，DMCUB 时间位置不符但缺视觉形态，未宣称定位 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`a6e2ec2`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，区分用户实机观测与分析判读，引用文件名与时间戳 | 通过 |

## 2. 验收结论

**通过（3bnd-iu 运行时数据分析）。** 首次缩放请求为本 boot 第 3 次
`setDisplayMode`；日志与计数支持 WindowServer 先设 native `0x64`（约 0.82s
后）再设 1440 `0xc8`，native 锁屏已翻页 113 次。首次 1440 apply 成功、无并发
flip、跨 2 帧；花屏候选为 apply 内部或 apply 返回至首帧 1440 flip 前，现有
数据无法进一步区分。本阶段不引入硬件/时序改动；下一步仅补充视觉形态描述，
或另立只读逐帧诊断阶段（需单独评审）。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
