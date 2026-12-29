# 总指挥验收报告 — 分辨率切换“先暗再亮”过渡方案分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-mode-fade-analysis-report.md` 及提交 `908e923`
基线：`wujie14-680m` @ `36ee9ff`
范围：只读分析与方案评审；无源码/测试/硬件改动。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 现状引用 | 总指挥复核只读读数：`RBFBGammaCalls=0`、`IOFBGammaCount=256/Width=8/HeaderSize=12`、`AppleBacklightDisplay` 带 `fade-time1/2/3` 与 `brightness=24576`，与报告一致 | 通过 |
| 假设与证据边界 | 明确区分“已证实/推测/待验证”；指出 `RBFBGammaCalls=0` 是单点快照，需同 boot 内 idle 对照 + 切换 delta 才能判断，未臆断 | 通过 |
| 方案覆盖 | 逐项评估 A gamma LUT、B HUBP0 blank、C 背光 fan-out、D 其他；明确写集约束（A/C/B 均不在现有允许写集内，需批准）、睡眠路径不采用 | 通过 |
| 推荐路线 | 先做只读实验（RBFBGammaCalls 与 RBFBBl* 增量）判定 H1/H2，再决定是否申请扩展写集；包含可执行用户命令、判读表、空闲对照 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`908e923`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，区分已证实/推断/待验证，含风险与回滚考虑 | 通过 |

## 2. 验收结论

**通过（3bnd-je 方案分析）。** 结论合理：当前驱动没有实现变暗过渡
（deferred B3 只消除花屏）；真 Mac 的“变暗再亮”来源需先用同一 boot 的只读
实验区分：若 `RBFBGammaCalls` 随切换增加则走 gamma（H1），若背光计数增加则
走背光（H2），若都无则考虑 HUBP0 blank opt-in（需扩展写集批准）；不依赖
睡眠。建议用户按报告 6.2 执行只读实验前不改任何代码或硬件写。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
