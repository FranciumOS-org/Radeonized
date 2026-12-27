# 子代理检查报告 — 1440×900 切换期间 WindowServer/IOAccelerator 日志分析

## 1. 任务与阶段

- 阶段：B3 1440×900 模式切换失败后的 WindowServer/CoreDisplay 日志核查
- 基线：`wujie14-680m` @ `cc6fb47`
- 对应现场：`docs/local/hidpi-b3-flip-zero-result-report.md`

## 2. 只读日志检查范围

使用 `/usr/bin/log show`（zsh 的 `log` 内建需用绝对路径）检查最近启动
及 22:22:40–22:37:00 时间窗内的 WindowServer / kernel / GPUWrangler 日志，
过滤 `AMDFramebuffer`、`setDisplayMode`、`CoreDisplay`、`offline`、
`CGX`、`flip`、`mode`、`fail/error/timeout`。

## 3. 找到的关键日志

22:22:33（WindowServer 启动阶段）多次出现：

```text
WindowServer[207:3ce] [com.apple.CoreDisplay:default] [ERROR] - Setting main display 0x00000000 offline
WindowServer[207:3ce] [com.apple.CoreDisplay:default] [ERROR] - Setting offline display 0x00000000 main in CGXConstructVirtualFramebuffer
```

调用栈是 `CGXConstructVirtualFramebuffer -> setup_virtual_framebuffers ->
CGXDisplayDriverInitialize -> CoreDisplayManager::initialize -> WSInitialize`，
即 WindowServer **启动初始化阶段**的 virtual framebuffer 路径，不是用户
点击 1440 后的模式切换栈。

其余 22:22:40–22:37:00 之间：

- 没有 `AMDFramebuffer` 的 setDisplayMode 失败/拒绝日志；
- 没有 `IOFBSetMode` / `CoreDisplay` 模式切换错误；
- 只有 CoreDisplay 亮度线性化表 WARN、`_CGXPackagesSetWindowConstraints:
  Invalid window`（UI 包约束，和分辨率切换无直接关系）、IOVersatile 失败等
  既有噪声；
- 未捕获到 1440 切换时的明确错误返回或拒绝原因。

## 4. 解读

1. 22:22:33 的 “main display offline” 是 WindowServer 启动初始化阶段的
   virtual framebuffer 路径，不能直接归因于 1440 切换；需要与切换时间戳
   对齐后才可作为证据。
2. 统一日志中没有记录 1440 切换失败的具体错误；这与驱动侧的事实一致：
   `b3ApplySlot` 返回成功、Cap 的 2880 计划一致，但之后 flip 计数为 0。
3. 目前无法从系统日志判断是 CoreDisplay 拒绝模式、WindowServer 未提交
   flip，还是 accelerator 端停止响应；只能确认没有“成功切换”相关的
   flip 记录。

## 5. 下一步建议

- 在 1440 选择时记录精确时间戳，并重新抓取 `WindowServer` 与
  `AMDFramebuffer` 的日志（可用 `log stream` 实时采集），定位是否出现
  模式拒绝/错误；
- 在驱动 `setDisplayMode`/flip 路径增加可发布的请求计数（只读计数，
  不改写寄存器）：例如 setDisplayMode 请求的 mode id/返回值、
  `amtr` 进入次数与最后 mode；确认切换到 1440 后是否仍有请或是否
  被 WindowServer 直接放弃；
- 1440 保持默认禁用；1600×1000 不受影响。当前日志证据不足以给出根因。
