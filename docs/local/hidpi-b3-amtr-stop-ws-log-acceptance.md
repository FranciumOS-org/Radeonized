# 总指挥验收报告 — 1440 模式下 amtr 停止的日志核查

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-amtr-stop-ws-log-report.md`
基线：`wujie14-680m` @ `7c2577c`
范围：只读日志核查；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 日志窗口 | 明确按最后 1440 测试时间 12:10–12:17 检查 WindowServer/GPUWrangler/displaypolicyd | 通过 |
| 关键排除 | 无 1440 切换时的 offline/mode refused/setDisplayMode failed 日志；22:22:33 的 offline 是启动虚拟帧缓冲初始化，不归因到切换 | 通过 |
| 与驱动数据一致 | `ModeLastAsked=200`、`LastRet=0`、`CapPlanPitch=2879` 成功，但 amtr=0；日志未显示错误 | 通过 |
| 安全 | 1440 禁用，用户已回安全配置；未改硬件写路径 | 通过 |
| 下一步 | 建议保留精确时间戳、采集 AMDFramebuffer/WindowServer 模式状态，或检查 accelerator 回调 | 通过 |

## 2. 验收结论

**通过（日志核查报告验收）。** 现有日志无法解释 1440 切换成功却无 amtr；
问题仍位于 WindowServer/IOAccelerator 层。1440 保持禁用，需进一步通过更精确的
运行时状态采集定位。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
