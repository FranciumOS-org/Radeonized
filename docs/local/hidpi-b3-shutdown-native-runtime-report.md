# 子代理执行报告 — 关机阶段回退 1280x800 运行时分析（3bnd-it）

## 1. 任务与阶段

- 阶段：3bnd-it（阶段 3：分析用户实机采集的关机阶段回退 1280x800 数据）
- 基线提交：`54cb40d`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/hidpi-b3-shutdown-native-diagnosis-report.md`（只读，未修改）、
  `docs/local/README.md`（只读，未修改）
- 已安装构建 UUID：`FF1C397F-A255-3667-AF2B-9D17CEF8A45B`
- 目标：对用户提供的 `rb-shutdown-poll.log`、`rb-shutdown-log.txt`、
  `rb-boot-log.txt` 做只读时间线提取，按诊断报告 5.3 判读表判读，并给出
  结论边界与最小下一步；不改源码/测试/硬件。

## 2. 改动范围

本次**未改动任何源码、测试、驱动或硬件状态**。

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/JOURNAL.md` | 追加 `## 3bnd-it (2026-12-28)` 记录（提交） | 否 |
| `docs/local/hidpi-b3-shutdown-native-runtime-report.md` | 本报告（本地留存，不提交） | 否 |

- 未执行 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main。
- 未改动 `docs/local/README.md`；未提交 `tools/modeset.m`、`.vscode/`、
  `tools/re/__pycache__/`。

## 3. 用户实机采集文件（只读事实）

| 文件 | 文件 mtime | 内容时间范围 | 事实摘要 |
|---|---|---|---|
| `/var/tmp/rb-shutdown-poll.log` | 2026-12-28 21:57:57 | 21:57:13 – 21:57:56 | 关机前 1440 桌面上的 ioreg 轮询；85 个完整快照（131 键/快照，约每秒 2 个），末尾为 `zsh(2830) malloc: ... pointer being freed was not allocated` |
| `/var/tmp/rb-shutdown-log.txt` | 2026-12-28 21:57:16 | 21:42:19.000 – 21:57:13.406 | `log show` 汇编；末行是 WindowServer 发往 Terminal(pid 644) 的键盘事件（21:57:13.367/406） |
| `/var/tmp/rb-boot-log.txt` | 2026-12-28 21:43:16 | 21:42:19 – 21:43:14 | 同一 boot（21:42:19）的启动早期日志，仅可对照早期事件 |

**关键时间事实：**

- 当前 boot：`sysctl kern.boottime` = 2026-12-28 21:58:44；`last reboot` 记录
  上次 `shutdown time 21:57`、`reboot time 21:58`。
- `rb-shutdown-poll.log` 最后完整快照在 **21:57:56**，文件 mtime 21:57:57，
  与关机开始时刻重合；轮询进程在被部分终止前尚未看到任何切换。也就是说
  **轮询只覆盖到关机开始前，没有覆盖“只剩壁纸”的视觉阶段**；最后的 zsh
  malloc 错误发生在轮询结束后，不能据此判断是 Terminal terminate 还是系统
  关机收尾导致的终止。
- `rb-shutdown-log.txt` 的 mtime（21:57:16）与最大时间戳（21:57:13.406）都在
  本次重启（21:58:44）之前，**它是关机前/启动期间的采集，不是重启后
  的 `log show` 结果**；它不包含 21:57:13.406 之后的关机阶段。任务说明中的
  “重启后采集”与文件事实不符，本报告以文件事实为准。

### 3.1 轮询基线（21:57:13，属于上一次切换 1280→1440 的遗留记录）

| 键 | 值 |
|---|---|
| `RBFBSwitchSeq` | 7 |
| `RBFBSwitchAsked` / `RBFBSwitchRet` | 200 / 0 |
| `RBFBSwitchActiveBefore` / `After` | 18446744073709551615 / 0 |
| `RBFBSwitchRestoresBefore` / `After` | 3 / 3 |
| `RBFBSwitchWritesBefore` / `After` | 3 / 4 |
| `RBFBSwitchFramesDelta` / `RBFBSwitchFlipsDelta` | 2 / 0 |
| `RBFBScaledActive` / `RBFBScaledActiveIdx` | Yes / 0 |
| `RBFBScaledRestores` / `RBFBScaledWrites` / `RBFBScaledWriteOk` | 3 / 4 / 4 |
| `RBFBScaledRollbacks` / `RBFBScaledWhy` | 0 / 0 |
| `RBFBModeReqCalls` / `RBFBModeLastAsked` / `RBFBModeLastRet` | 7 / 200 / 0 |
| `RBFBModeCur` / `RBFBModeSwitches` | 100 / 4 |
| `RBFBAmtrFlipPitch` / `Exp` / `Bad` | 2880 / 2880 / 0 |
| `RBFBSnapHubpPitch` / `RBFBCapPlanHubpPitch` | 2559 / 2879 |
| `RBFBAmtrFlipSnapped` / `RBFBCapReadbackOk` | Yes / 1 |
| `RBFBAmtrSetsSinceApply` | 2640 |

这组值与 3bnd-is 已确认的 21:53:33.977 的 `mode 0xc8/2880x1800` 切换（Seq 7）
一致，是旧记录而不是新事件。`RBFBModeCur=100` 在轮询全程未变化且与
`RBFBScaledActive=Yes` 并存，不能当作“当前已在 1280x800”的证据。

### 3.2 轮询时间序列变化（21:57:13 → 21:57:56）

对全部 131 个键做首末完整快照对比，**仅有 amtr 翻转路径计数变化**：

| 键 | 21:57:13 | 21:57:56 |
|---|---|---|
| `RBFBAmtrGets` | 20582 | 23036 |
| `RBFBAmtrFlipPitchSets` | 2640 | 3432 |
| `RBFBAmtrSets` | 6661 | 7453 |
| `RBFBAmtrSetsSinceApply` | 2640 | 3432 |
| `RBFBAmtrHeld` | 7251 | 8121 |
| `RBFBAmtrBucket` | 909 | 740 |

- `RBFBSwitchSeq`、`RBFBSwitchAsked`、`RBFBScaledActive`、
  `RBFBScaledActiveIdx`、`RBFBScaledRestores`、`RBFBModeReqCalls`、
  `RBFBModeLastAsked`、`RBFBModeCur` 在整个覆盖窗口内**无变化**。
- `RBFBAmtrSetsSinceApply` 在 21:57:51 达到 3432 后，21:57:52–21:57:56 的
  快照保持不变；仅记录该静态平台，不能据此推断显示故障或关机行为。
- 轮询最后一条记录是 21:57:56 的完整快照（`RBFBScaledActive=Yes`、
  `RBFBScaledActiveIdx=0`、`RBFBScaledRestores=3`、`RBFBSwitchSeq=7`），
  之后是 zsh malloc 错误。

## 4. 关机日志核对（`rb-shutdown-log.txt` / `rb-boot-log.txt`）

### 4.1 覆盖窗口内所有模式切换（WindowServer/CoreDisplay）

| 时间 | 事件 |
|---|---|
| 21:42:33.300 | `IOFBSetDisplayModeAndDepth: Setting mode 0x64`（2560x1600，原生 100）boot 初始 |
| 21:42:33.356–33.407 | `Reconfiguration started/finished` |
| 21:42:33.771–34.299 | `Reconfiguration started` → 21:42:34.121 `Setting mode 0xc8`（2880x1800，200）→ `finished` |
| 21:45:44.445–45.213 | `Reconfiguration` + `Setting mode 0xc9`（3200x2000，201） |
| 21:49:42.854–43.616 | `Reconfiguration` + `Setting mode 0xc8`（2880x1800，200） |
| 21:51:49.534–50.159 | `Reconfiguration` + `Setting mode 0x64`（2560x1600，原生 100） |
| 21:53:33.661–34.258 | `Reconfiguration` + `Setting mode 0xc8`（2880x1800，200）→ `finished` |

- 21:53:34.258 之后到日志结尾 **21:57:13.406**，没有任何新的
  `Reconfiguration`、`IOFBSetDisplayModeAndDepth` 或
  `IOAccelDisplayPipe::display_change_handler` 行。
- 最后 3 行是 WindowServer 将键盘事件投递给 Terminal(pid 644)（21:57:13.367、
  21:57:13.406）；日志中没有 WindowServer 退出、loginwindow 注销或关机相关
  记录。
- 该日志不存在 `setDisplayMode(100)` / mode `0x64` / 1280x800 的关机请求。
  **但它只覆盖到 21:57:13.406，而关机发生在 21:57 末至 21:58:44 之间，
  所以“没有出现”只能说明未被采集覆盖，不能说明没有发生。**
- `rb-boot-log.txt` 覆盖 21:42:19–21:43:14（同一 boot 的早期日志），只包含
  上面 21:42:33/34 的早期模式行，不含关机信息，仅用于对照 boot 初始状态。

## 5. 判读（按诊断报告 5.3 判读表）

| 判读表行 | 本次是否命中 | 说明 |
|---|---|---|
| `SwitchSeq` +1、`Asked=100`、`ScaledRestores` 增加 | 否（未覆盖） | 覆盖窗口内 `SwitchSeq` 保持 7，`ModeLastAsked` 保持 200，无 `setDisplayMode` 日志 |
| `SwitchSeq` 不增但 `ScaledRestores` 增加（`stop()` 路径） | 否（未覆盖） | 覆盖窗口内 `ScaledRestores` 保持 3，`ScaledActive=Yes` |
| `ScaledActive=Yes` 但视觉变 1280x800 | 不适用 | 轮询最后快照（21:57:56）仍是缩放态；之后无数据 |
| 轮询文件截断 / 未覆盖 | **是** | 轮询在 21:57:56/57 终止；关机日志在 21:57:13.406 截止且 mtime 21:57:16，均未覆盖关机阶段 |

**分析判读：证据不足，不能判定关机回退的驱动路径。** 依据任务约束，缺失
数据不等于“没有回退”：本次既没有捕获到 `setDisplayMode(100)` 的
`SwitchSeq`/`Asked=100`，也没有捕获到 `stop()` 路径的 `ScaledRestores` 增长；
两者都落在未被覆盖的关机时间窗口内。当前不能排除任一路径，也不能确认
用户“关机阶段回退 1280x800”的视觉观测与某个驱动计数器存在对应关系。
覆盖窗口内能确认的只有：**直到 21:57:56 为止显示仍处于 1440 缩放态**
（`RBFBScaledActive=Yes`、`ActiveIdx=0`、`RBFBAmtrFlipPitch=2880/2880`、
`Bad=0`、`SwitchSeq=7`、`ScaledRestores=3`）。

## 6. 结论边界与最小下一步

### 6.1 已证实 / 未证实

- 已证实（有文件时间与读数支持）：
  1. 21:57:13–21:57:56 期间 1440 稳态未被破坏，无新切换/无恢复/无回滚；
  2. 轮询在关机开始前后终止，关机日志在关机前采集，二者都未覆盖关机视觉阶段；
  3. 21:42–21:53 的 6 次模式切换日志与驱动轮询遗留记录（Seq 7）可对照。
- 未证实（证据不足）：
  1. 关机阶段是否发生 `setDisplayMode(100)`（WindowServer/CoreDisplay 请求）；
  2. 是否走到 IOService `stop()` 的 `b3RestoreNative()`；
  3. 关机视觉回退 1280x800 是否由本驱动产生。用户视觉观测保留为未验证读数，
     不据本采集推断机制。

### 6.2 最小补充采集（仅用户执行；只读，不改 kext/boot-args）

1. **用系统级 LaunchDaemon 轮询，规避 Terminal 关闭/会话注销问题**（由用户
   自行决定是否使用 sudo；只写 `/var/tmp`，不触碰硬件）：
   - 脚本 `/usr/local/bin/rb-shutdown-poll.sh`：
     ```sh
     #!/bin/sh
     while :; do
       ts=$(date '+%F %T')
       /usr/sbin/ioreg -l -w0 -c RBAMDFramebuffer \
         | /usr/bin/grep -E 'RBFB(Mode|Scaled|Switch|Amtr|Snap|Cap)' \
         | /usr/bin/awk -v ts="$ts" '{printf "%s %s\n", ts, $0; fflush()}'
       sleep 0.2
     done
     ```
   - `/Library/LaunchDaemons/local.rb-shutdown-poll.plist`（关键字段
     `Label`、`ProgramArguments`、`RunAtLoad=true`、`KeepAlive=true`、
     `StandardOutPath=/var/tmp/rb-shutdown-poll2.log`、
     `StandardErrorPath=/var/tmp/rb-shutdown-poll2.err`），然后
     `sudo launchctl bootstrap system /Library/LaunchDaemons/local.rb-shutdown-poll.plist`。
   - 关机前确认 `/var/tmp/rb-shutdown-poll2.log` 有持续新增行；采集后
     `sudo launchctl bootout system/local.rb-shutdown-poll` 并删除临时脚本/
     plist 由用户决定。重新采集前先记下当前 `RBFBSwitchSeq`、
     `RBFBScaledRestores`、`RBFBModeReqCalls` 基线。
2. **重启后在确认新 boot 后采集关机窗口日志**（`/usr/bin/log` 不是 zsh 内建）：
   ```sh
   /usr/bin/log show --last 15m --style compact \
     --predicate 'process == "WindowServer" OR process == "CoreDisplay" OR process == "loginwindow" OR process == "kernel"' \
     > /var/tmp/rb-shutdown-log2.txt
   stat -f '%Sm' /var/tmp/rb-shutdown-log2.txt
   head -1 /var/tmp/rb-shutdown-log2.txt
   tail -1 /var/tmp/rb-shutdown-log2.txt
   ```
   验证 `stat` 的 mtime 晚于 `sysctl kern.boottime` 且 `head`/`tail` 时间戳跨过
   关机窗口；否则用 `--start 'YYYY-MM-DD HH:MM:SS' --end '...'` 精确指定旧
   boot 的关机时段重取（如日志已经滚动丢失，只能用 LaunchDaemon 旁路
   `log stream` 实时写盘）。
3. 若仍只做只读验证，可在新的轮询日志中优先看：是否出现 `RBFBSwitchSeq`
   递增且 `RBFBSwitchAsked=100`（5.3 第 1 行），或 `RBFBScaledRestores`
   递增而 `SwitchSeq`/`ModeReqCalls` 不动（第 2 行），并要求最后一帧之前
   有完整的时间戳覆盖。

## 7. 风险与遗留

- 未闭合问题：
  1. 本次采集覆盖不足，关机阶段回退机制仍未定位；
  2. 用户视觉“关机阶段回退 1280x800”尚未与任何驱动读数或日志对齐；
  3. 轮询末尾出现 zsh malloc 错误的原因未进一步分析（与驱动无关的进程
     终止现象）。
- 回滚路径：无（本次未改任何代码/硬件）。
- 需要总指挥决定的事项：是否要求用户按 6.2 用 LaunchDaemon 轮询并重新采集
  关机窗口日志；在二次采集前不进入任何行为更改或硬件变更阶段。

## 8. 子代理结论

- 是否达成阶段目标：是（运行时分析）。从用户文件提取了完整时间线并确认
  覆盖边界：数据只到关机开始前，关机日志为关机前采集，**证据不足**，
  不据缺失数据下“没有回退”或“已发生 setDisplayMode(100)”的结论。
- 是否可进入下一阶段：否；需先补充覆盖关机窗口的采集（6.2），才能按
  5.3 判读表确定路径。
- 子代理签名/日期：Particle-1（子代理），2026-12-28
