# 子代理检查报告 — 1440 模式下 amtr 停止后的 WindowServer 日志核查

## 1. 任务与阶段

- 阶段：B3 1440×900 “驱动切换成功但无 amtr 事务”后的日志复核
- 基线：`wujie14-680m` @ `7c2577c`
- 对应现场：`docs/local/hidpi-b3-no-amtr-result-report.md`
- 条件：最后一次 1440 测试发生在本地时间 12:10–12:17

## 2. 只读日志检查

使用 `/usr/bin/log show --start '2026-12-28 12:10:00'
--end '2026-12-28 12:17:00'` 读取 WindowServer/GPUWrangler/displaypolicyd，
过滤 `CoreDisplay`、`display`、`mode`、`offline`、`fail`、`error`、
`CGX`、`flip`、`AMDFramebuffer`、`setDisplay`。

结果：
- 只见 CoreDisplay 的 3-channel linearization 表 WARN；
- 有多条 `_CGXPackagesSetWindowConstraints: Invalid window`、pid ping
  超时、XPC/SkyLight 普通噪声；
- **没有** 在 12:14 附近出现 `main display offline`、`mode not supported`、
  `setDisplayMode failed`、`IOFBSetMode` 拒绝等与 1440 切换直接相关的错误；
- 之前找到的 `Setting main display 0x00000000 offline` 出现在 22:22:33，
  调用栈为 WindowServer 启动时的虚拟帧缓冲初始化，不是本次 1440 切换。

## 3. 结论

- 统一日志没有捕获 1440 切换后 WindowServer 的明确错误；这与驱动读数一致：
  `RBFBModeLastAsked=200`、`RBFBModeLastRet=0`、`CapPlanPitch=2879` 都是成功，
  只是之后没有 amtr 请求。
- 当前无法从日志判断是 WindowServer 主动停止提交帧、还是 IOAccelerator 在
  切换后不再回调；下一步需要在切换后保留更精确的时间点并采集 AMDFramebuffer
  相关日志/进程状态，或者查看 WindowServer 的显示模式状态。
- 1440 继续禁用；当前用户已回到 1600×1000 安全配置。
