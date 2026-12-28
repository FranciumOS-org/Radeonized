# 总指挥验收报告 — 切换分辨率瞬态花屏诊断与只读切换记录

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-switch-glitch-diagnosis-report.md` 及提交 `f3ba1c4`
基线：`wujie14-680m` @ `d67b9b2`
范围：只读诊断与构建/静态验收；不含用户实机观测。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 阶段目标 | 梳理 `setDisplayMode` → `b3RestoreNative`/`b3ApplySlot` → 首帧 flip 调用链，明确无 blanking/fade/写前 vblank，指出两个候选窗口 | 通过 |
| 改动范围 | 仅 `rb_b3.h`、`RBAMDFramebuffer.{hpp,cpp}`、`RBAMDFramebufferB3.cpp`、`RBAMDFramebufferVBL.cpp`、`tools/hosttest/b3_test.c`、`docs/JOURNAL.md`；未新增任何硬件写 | 通过 |
| 1440/1600 合同 | `bytesPerRow=11776` 与 HUBP pitch=2879/3199 未改；1600 路径未改 | 通过 |
| hosttest | 总指挥复跑：`hosttest: all passed` | 通过 |
| break-it | 总指挥复跑：把 `rb_b3_switch_flip_delta` 返回值改为 0 后出现 `FAIL b3:626`、`hosttest: 1 FAILED`；恢复后全通过 | 通过 |
| fbkext 构建 | `make fbkext` 成功；UUID `37015963-3C27-372D-8B27-4EA3D75AF079` 与报告一致 | 通过 |
| 报告格式 | 符合子代理模板，明确区分静态证据与未采集的用户实机观测，未臆造读数 | 通过 |
| 用户步骤 | 报告第 5 节含 UUID 确认、安装、切换序列、`/usr/bin/log` 与 ioreg 采集、判读表和回滚 | 通过 |

## 2. 验收结论

**通过（3bnd-ip 只读诊断与采集准备）。** 未发现越界改动或新增硬件写；
新增 `RBFBSwitch*` 只读切换记录与 `RBFBSnapHubpPitch` 仅用于区分切换期间
flip/restore/apply 的顺序，不影响 1280/1440/1600 现有功能。批准用户按报告
第 5 节安装 UUID `37015963-3C27-372D-8B27-4EA3D75AF079` 并执行实机采集。
在获得用户读数前，不对花屏机制下定论，也不做硬件时序改动。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
