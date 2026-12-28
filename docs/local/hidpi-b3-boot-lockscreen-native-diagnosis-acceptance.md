# 总指挥验收报告 — 开机锁屏先 1280x800 后切 1440 诊断

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md` 及提交 `ec5cde3`
基线：`wujie14-680m` @ `be0413b`
范围：只读诊断与构建/静态验收；不含用户实机观测。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 阶段目标 | 梳理启动时序：每次启动从 native 100 开始、`getStartupDisplayMode()` 固定 100、1440 需运行时 `setDisplayMode(200)`；指出首次 apply 与首帧 flip 两个错配窗口 | 通过 |
| 改动范围 | 仅 `rb_b3.h`、`RBAMDFramebuffer.hpp`、`RBAMDFramebufferB3.cpp`、`RBAMDFramebufferVBL.cpp`、`tools/hosttest/b3_test.c`、`docs/JOURNAL.md`；只读快照，无新增硬件写 | 通过 |
| 1440/1600 合同 | 未改 `bytesPerRow=11776`、HUBP pitch=2879/3199、写序列、模式表 | 通过 |
| 新增诊断正确性 | 仅在 `b3SwitchEnd()` 保存首个 asked=200..203 的记录，后续缩放请求不覆盖；hosttest 覆盖 native 前置请求、首次缩放捕获、后续不覆盖 | 通过 |
| hosttest | 总指挥复跑：`hosttest: all passed` | 通过 |
| break-it | 总指挥复跑：移除 `f->valid` 保护后 `FAIL b3:674/675/678`、`hosttest: 3 FAILED`；恢复后全通过 | 通过 |
| fbkext 构建 | `make fbkext` 成功；UUID `FF1C397F-A255-3667-AF2B-9D17CEF8A45B` 与报告一致 | 通过 |
| 报告格式 | 符合模板，明确区分静态证据与未采集的用户实机观测，无臆造读数；含采集步骤、判读表与回滚 | 通过 |

## 2. 验收结论

**通过（3bnd-ir 只读诊断与采集准备）。** 未发现越界改动；`RBFBFirstScaled*`
仅保留本次 boot 首个 B3 缩放模式请求，可回答首次 `setDisplayMode(200)` 的
`ActiveBefore/FlipsDelta/FramesDelta`，不改变 1280/1440/1600 行为。批准用户
安装 UUID `FF1C397F-A255-3667-AF2B-9D17CEF8A45B` 并按报告 5.1–5.2 采集一次
启动/锁屏证据。在拿到读数前不宣称开机花屏机制已确定。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
