# 子代理执行报告 — 关机回退 1280x800 二次采集运行时分析（3bnd-jc）

> 只读分析。本报告区分「用户实机观测」「文件实测读数」「分析判读」；
> 未改源码/测试/硬件，未安装 kext，未改 boot-args，未重启。

## 1. 任务与阶段

- 阶段：3bnd-jc（阶段 3：关机阶段回退 1280x800 二次采集数据运行时分析）
- 基线提交：`bc8d104`（`docs(local): defer default runtime validation report and acceptance`）
- 分支：`wujie14-680m`（未改 `main`、未 push）
- 对应方案文档：
  - `docs/local/hidpi-b3-shutdown-native-diagnosis-report.md`（3bnd-iq，5.3 判读表）
  - `docs/local/hidpi-b3-shutdown-native-runtime-report.md`（3bnd-it，5.3 判读与 6.2 采集步骤）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-shutdown-native-runtime2-report.md` | 本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 `## 3bnd-jc (2026-12-29): ...`（提交） | 否 |

未改 `docs/local/README.md`、源码、测试、boot-args。

## 3. 实现说明

- 做了什么：独立重读 `/var/tmp/rb-shutdown-poll2.log` 与
  `/var/tmp/rb-shutdown-log2-slice.txt`（只读），复核轮询时间序列、重启间隙、
  统一日志中的 WindowServer/CoreDisplay 模式请求时间线；对照源码确认模式 ID
  映射与 `setDisplayMode`/`stop()` 两条路径；按 3bnd-it 5.3 判读表逐行判定。
- 新增/修改的 API、诊断键、默认 token：无。
- 明确未做什么：未运行 `make`/构建（无代码改动）；未 sudo、未加载/卸载
  kext、未改 boot-args、未重启；未修改任何用户未提交文件
  （`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/` 保持原样）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/工作区 | `git status --short`、`git branch --show-current` | 分支 `wujie14-680m`；仅有用户既有文件 `M tools/modeset.m`、`?? .vscode/`、`?? tools/re/__pycache__/`，未触碰 |
| 构建 | 无（纯文档/只读分析） | 不适用 |
| 源码静态核对 | 只读 grep/sed 源码 | `kModeIDBase=100`（`RBAMDFramebuffer.hpp:221`）、`kModeIDFast=100`（`:222`）、`RB_B3_MODE_ID_BASE=200`（`rb_b3.h:26`）；`modeIndexOf`（`RBAMDFramebufferModes.cpp:284-288`）、`scaledIndexOf`（`RBAMDFramebufferB3.cpp:613-620`）、`setDisplayMode`（`RBAMDFramebuffer.cpp:2207-2310`）、`stop()`（`:1844-1885`）、deferred restore 准备（`:2264-2269`）与提交（`RBAMDFramebufferB3.cpp:364-556`） |

## 5. 实机/用户验证

### 5.1 用户实机观测（用户提供；本报告未独立验证其视觉部分）

- 运行构建 UUID：`8942657C-6EAB-3B5D-A7FA-9BAB940EF613`
  （`-rbgpufb3defer` 已默认开启）；boot-args 未改。
- 用户按 3bnd-it 6.2 安装系统级 LaunchDaemon 轮询
  `/usr/local/bin/rb-shutdown-poll.sh`，输出 `/var/tmp/rb-shutdown-poll2.log`，
  随后正常关机并重启；用户最后消息为「已安装系统级 LaunchDaemon 轮询 /
  已重启」。
- 此前“关机回退 1280x800”的视觉观测来自前一次采集（3bnd-it 阶段）；
  本次用户消息未重复描述新的关机视觉读数。本报告不把该视觉观测当作本次
  新测得的证据。
- 关机前基线（15:51:58，总指挥记录）：`ScaledActive=Yes`、`ActiveIdx=0`、
  `SwitchSeq=3`、`SwitchAsked=200`、`ScaledRestores=0`、`ModeReqCalls=3`、
  `3DeferArmed=Yes`；boottime 15:49:30。

### 5.2 文件实测读数（独立复核）

**A. `/var/tmp/rb-shutdown-poll2.log`（只读；分析期间仍在被 daemon 追加）**

- 读取时：610134 行，mtime `Dec 29 16:35:20 2026`；首行时间戳
  `2026-12-29 15:52:23`（`RBFBAmtrSnapped = Yes`），末行 `16:35:20`。
  （任务描述中的 201752 行 / 16:06:38 是较早的读数；文件仍增长，不影响
  15:53 时段的判定。）
- 全文件时间戳扫描：唯一一处 >5 s 的间隙是
  `15:53:36 → 15:54:12`（36 s），对应一次重启。第 18348 行是
  `15:53:36` 的 `RBFBCapHubpAddrCfg = 135170`（该秒共 278 行，与
  15:53:35 的完整 dump 行数相同，结束于正常末尾，不是半截写入）；
  第 18349 行是 `15:54:12` 的新 boot 读数（`RBFBScaledRollbacks = 0`，
  各计数器已复位）。
- 关机前窗口 `15:52:23–15:53:36` 内，下列键的取值恒定（逐键去重后各只有
  一个值）：
  - `RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=0`、`RBFBScaledRestores=0`、
    `RBFBScaledRollbacks=0`、`RBFBScaledWrites=1`、`RBFBScaledWriteOk=1`
  - `RBFBModeReqCalls=3`、`RBFBModeSwitches=1`、`RBFBModeLastAsked=200`
  - `RBFBSwitchSeq=3`、`RBFBSwitchAsked=200`
  - `RBFB3DeferArmed=Yes`、`RBFB3DeferRestores=0`
  - 即该窗口内**没有** `SwitchSeq/SwitchAsked/ScaledRestores/ScaledActive`
    的任何变化（与总指挥观察一致）。
- `15:54:12` 起为新 boot：`SwitchSeq=0`、`SwitchAsked=0`、
  `ModeReqCalls=0`、`ModeLastAsked=0`、`ModeSwitches=0`、
  `ScaledActive=No`、`ScaledRestores=0`、`ModeCur=100`；`15:54:13`
  重新发布 `ScaledId0=200`、`ScaledId1=201`；`15:54:20` 出现
  `ModeReqCalls=3`、`ScaledActive=Yes`（对应新 boot 在 15:54:19.757 的
  0xc8 请求）。
- 关机前这个 boot 的模式表（`15:52:23`）：
  `RBFBModeList = "1649@119864 1977@99978 2196@90007 2635@75012 3294@60005 3953@50001 4118@47998"`，
  `RBFBModeListN = 7`。
  （新 boot 模式表为 `1649@119788 1975@100015 2195@89991 2634@74993 3292@60003 3951@49995 4115@48003`，
  逐 boot 微移属既有已知现象；3bnd-it 引用的 `1649@119809 ...` 是更早 boot 的值。）

**B. `/var/tmp/rb-shutdown-log2-slice.txt`（只读）**

文件 28856 行，首行 `2026-12-29 15:53:20.000`，末行 `15:58:44.747`
（除关机时段外还包含新 boot 启动阶段行）。关机时段时间线（括号为文件行号）：

| 时间（2026-12-29） | 进程/来源 | 事件（实测原文摘要） |
|---|---|---|
| 15:53:37.336 | loginwindow[213:40c] | `SessionLogoutManager handleAppleEvent` / `startSessionLogoutd` / `SLOStartLogoutOfType, mainType: 2`（5979、6008） |
| 15:53:37.429 | kernel[0:7b] | `PMRD: power event 14`（6080） |
| 15:53:37.458 | WindowServer[207:3ce] | `loginwindow connection closed; closing server.`（6145）；此前有 display_change_handler event 90/92（µs 级，非模式切换） |
| 15:53:37.474 | WindowServer[207:3ce] `[com.apple.CoreDisplay:default]` | `IOFBSetDisplayModeAndDepth: Setting mode 0xc8 with depth 0x0 ... Mode has dimensions 2880x1800`（6264-6266）；event=1（6267），15:53:37.760 completed 286152329 ns（286.2 ms，6504）；event=2 prepared 149541 ns（6505-6506） |
| 15:53:37.582 | kernel[0:3815] launchd | `System shutdown initiated by: shutdown[2381]<-sessionlogoutd[2380]`（6425） |
| 15:53:37.905 | WindowServer[207:3ce] `[com.apple.CoreDisplay:default]` | `IOFBSetDisplayModeAndDepth: Setting mode 0x67 with depth 0x0 ... Mode has dimensions 2560x1600`（6582-6584）；event=1（6585），15:53:38.012 completed 107171428 ns（107.2 ms，6586）；event=2 169788 ns（6587-6588） |
| 15:53:38.065 | WindowServer[207:3ce] | `Setting main display 0x7942bc80 offline`，栈顶 `CoreDisplay::AddMainOfflineBreadcrumb` / `CGXShutdownDisplays`（6599-6601） |
| 15:54:10.148 / 15:54:10.203 | WindowServer[207:3cd] / loginwindow[212:409] | `Server is starting up`（8627）/ `Login Window Application Started`（8657）→ 新 boot |
| 15:54:15.053 | WindowServer[207:3cd] | `Setting mode 0x64 ... 2560x1600`（11464-11466） |
| 15:54:19.757 | WindowServer[207:3cd] | `Setting mode 0xc8 ... 2880x1800`（12835-12837） |

- 该 slice 中没有 `RBFB*` 驱动属性日志，也没有 `RBAMDFramebuffer` 的
  驱动 IOLog（驱动该路径仅 `setProperty`，不写统一日志）；仅有
  `15:54:12.487/15:54:12.634` 新 boot 的 `RBAMDBacklightParams`/
  `RBAMDFramebuffer` IOPCIFamily `childPublished` 行（9210、9830）。
- slice 的 `--start/--end` 名义窗口为 15:53:20–15:54:12，但文件中实际还
  包含 15:54:12 之后的启动阶段行（直至 15:58:44）——读取时按实际时间戳判定，
  未把窗口外行当作关机时段证据。

### 5.3 模式 ID 复核（源码 + 本 boot 的实测模式表）

- `kModeIDBase = 100`（`RBAMDFramebuffer.hpp:221`）；display mode id 为
  `100 + derived 模式下标`（`RBAMDFramebufferModes.cpp:284-288` 的
  `modeIndexOf` 与 `RBAMDFramebuffer.hpp:217-222` 注释）。
- 本 boot `RBFBModeListN=7`，列表见 5.2；`modeCount=7` 与源码一致。
- `0x67` = 十进制 **103** = `100 + 3` → derived 模式 **index 3**，即
  `2635@75012`（V_TOTAL=2635，约 75.012 Hz，**2560x1600** 分辨率）。
  该列表所有 derived 模式都共享面板原生 2560x1600 尺寸，只延长 V_TOTAL
  降低刷新率（`rb_drr.h` 的 `rb_drr_build_modes`；只有 index 0 的
  `native=1`，见 `rb_drr.h:241`）。因此 103 是**原生几何尺寸的 derived
  刷新率模式**，不是 B3 缩放模式 id 200/201，也不是 `kModeIDFast`（100，
  native index 0）。
- `0xc8` = 十进制 **200** = `RB_B3_MODE_ID_BASE`(200)+0（`rb_b3.h:26`）
  → B3 缩放 slot 0（本 boot `RBFBScaledId0=200`，日志尺寸 2880x1800，对应
  1440 逻辑档）。
- `0x64` = 十进制 **100** = native index 0（本 boot `1649@119864`，约
  119.86 Hz，2560x1600；新 boot 15:54:15 的启动模式）。

### 5.4 对照 3bnd-it 5.3 判读表

| 判读表行 | 本次是否命中 | 依据 |
|---|---|---|
| `SwitchSeq` +1、`Asked=100`、`ScaledRestores` 增加（合成器 `setDisplayMode` 请求） | **部分命中（值不同）** | 统一日志直接显示 WindowServer/CoreDisplay 在关机时段发起 `IOFBSetDisplayModeAndDepth` → `0x67`（103，非缩放、2560x1600）请求；但请求值是 103 而非 100，且轮询在 15:53:36 后中断到重启，`SwitchSeq/Asked/ScaledRestores` 的实际驱动读数**未被捕获**（无 `RBFBSwitch*` 证据）。按源码，`setDisplayMode(103)` 在 `b3DeferArmed` 下走 deferred restore（见 5.5），计数器预期变化只能推断、不能当作实测。 |
| `SwitchSeq` 不增但 `ScaledRestores` 增加（`stop()` 路径） | **未观察到（也无正证据）** | 轮询缺口内无计数器；统一日志的两次模式请求由 WindowServer 进程发出，不是 `stop()` 会产生的日志。`stop()` 是否在更晚的 kext teardown 中被调用，无数据可判。 |
| `ScaledActive=Yes` 但视觉变 1280x800 | 不适用（本次无新的视觉读数） | 缺口前最后快照（15:53:36）仍 `ScaledActive=Yes`；缺口后已是新 boot。 |
| 轮询截断/未覆盖 | **是（轮询未覆盖关机切换）** | 轮询停在 15:53:36（完整 dump），15:54:12 才是新 boot；关机模式请求（15:53:37.474/.905）落在缺口内。但统一日志完整覆盖该窗口。 |

### 5.5 分析判读（源码 + 日志依据与边界）

1. **已确证（文件实测 + 源码对照）**：本次关机是用户发起的正常关机
   （15:53:37.336 loginwindow AppleEvent logout → 15:53:37.582
   `shutdown[2381]<-sessionlogoutd[2380]`）。在此期间，
   **WindowServer/CoreDisplay 显式发起了两次显示器模式设置**：
   先 `0xc8`（200，当前 1440 缩放档，2880x1800）重新设置，约 0.43 s 后
   `0x67`（103，原生 2560x1600 的 derived 75 Hz 档），随后 15:53:38.065
   才进入 `CGXShutdownDisplays` 的“main display offline”。
   这两条 `IOFBSetDisplayModeAndDepth` 日志由 `WindowServer[207:3ce]`
   的 `com.apple.CoreDisplay` 发出，属于合成器/用户态请求路径，
   **不是驱动 `stop()` 内部自发恢复**（`stop()` 不会产生这些日志）。
2. **驱动入口与预期路径（按当前 `bc8d104` 源码，非实测）**：
   - `0xc8`（200）：`scaledIndexOf(200)=0`，`scaledActive && activeSlot==0`
     → `modeReqCalls++`、`b3SwitchBegin(200)`/`b3SwitchEnd`，`modeApplies++`，
     **不改硬件、不新增缩放写/恢复**（`RBAMDFramebuffer.cpp:2207-2226`）。
   - `0x67`（103）：`scaledIndexOf(103)=-1`（`<200`）；随后
     `b3DeferArmed && scaledActive` 分支调用
     `rb_b3_defer_begin_restore(&b3Defer)`，`modeSwitches++`，返回成功
     （`RBAMDFramebuffer.cpp:2263-2270`）。即**只置 pending restore**，
     真正的 HUBP/DPP 快照恢复延迟到下一次 `amtr` flip 的
     `b3DeferCommitWithFlip`（`RBAMDFramebufferB3.cpp:364+`）才提交；
     提交成功时 `scaledActive=false`、`scaledRestores++`
     （`RBAMDFramebufferB3.cpp:544-546`）。
   - 若这些请求被驱动看到，预期（**推断，未实测**）`ModeReqCalls` 3→5、
     `SwitchSeq` 3→5、`ModeLastAsked=103`、`ModeSwitches` 1→2、
     `3DeferPrepares` +1；而 `ScaledRestores` 是否从 0 变 1 取决于关机
     断电前是否有一次成功的 `amtr` flip 提交 — **本次没有捕获到**。
3. **与 3bnd-it 表的差异点**：5.3 表第一行写的是 `Asked=100`（native
   index 0）；本次统一日志显示 WindowServer 请求的是 `0x67`（103，
   derived 75 Hz，原生 2560x1600 尺寸），不是 100。它仍属于
   “WindowServer/CoreDisplay 主动请求非缩放模式”的合成器路径，但具体
   命中的是 `setDisplayMode` 的非缩放分支下的 **deferred restore**，而不是
   经典 `b3RestoreNative()` 立即恢复。因此只能确认“关机模式切换由合成器
   发起”，不能把它写成“驱动主动 stop() 回退”，也不能把表中的
   `Asked=100` 一字不差地判为命中。
4. **未验证/未解释的细节**：
   - 为什么先重新设置当前缩放档 `0xc8` 再请求 `0x67`：日志只显示时序
     （发生在 `loginwindow connection closed; closing server.` 与
     `CoreDisplayManager::initialize` 附近），后续 `CGXShutdownDisplays`
     才 offline；内部触发原因（CoreDisplay 重配置/关机清理路径）未证实。
   - `0x67` 的 deferred restore 是否在断电前完成提交（从而实际执行 B3/
     缩放恢复）、以及“视觉 1280x800”是否就是该恢复的结果：轮询缺口 +
     无驱动 IOLog，**未验证**。
   - `stop()` 路径是否在更晚时刻另行运行：无覆盖数据，不能说“没有运行”；
     但它无法解释 15:53:37.474/.905 的 WindowServer 模式请求日志。

**结论（谨慎表述）**：本次数据**足以确认**关机阶段发生了由
**WindowServer/CoreDisplay 主动请求的非缩放模式切换**（`0xc8→0x67`，
`0x67`=103，2560x1600/75 Hz derived，非 B3 缩放 id）；这支持
“关机阶段回退 1280x800 属于合成器/用户态关机请求路径，而非驱动
`stop()` 自动恢复”的判读，但**还不足以完整证明**驱动 deferred restore
实际提交并直接造成用户看到的 1280x800，也不足以排除 `stop()` 在后续
更晚阶段被调用。缺失的轮询计数器不能被当作“没有发生”。

## 6. 风险与遗留

- 未闭合问题：
  1. 关机窗口（15:53:37–15:53:38）的驱动计数器（`RBFBSwitchSeq/Asked/
     Ret`、`RBFBScaledRestores`、`RBFB3Defer*`）未被轮询捕获，只能按源码
     推断预期路径；
  2. `0x67` 的 deferred restore 是否在断电前提交、以及它是否直接造成
     1280x800 视觉，未证实；
  3. 为何先发 `0xc8` 再发 `0x67` 的 CoreDisplay 关机触发细节未证实；
  4. 用户本次未提供新的关机视觉读数（沿用前次“关机回退 1280x800”观测）。
- 回滚路径：无（本次无源码/测试/硬件改动）。
- 需要总指挥决定的事项：是否接受本报告作为“合成器请求路径已由统一日志
  确认、驱动计数器仍缺失”的阶段性结论；是否需要更进一步的采集设计
  （例如关机前持久化计数或在下次开机只读核对）；在决定前不进入任何
  行为/硬件变更。

## 7. 子代理结论

- 是否达成阶段目标：是（只读运行时分析）。已独立复核轮询缺口与统一日志
  时间线，确认 WindowServer/CoreDisplay 在关机时段显式请求 `0xc8`
  （200，缩放档）与 `0x67`（103，derived 原生尺寸 2560x1600/75 Hz），
  并对照源码确认该请求在 `setDisplayMode` 中的预期 deferred restore 路径；
  同时明确记录“驱动计数器未覆盖、视觉归因未直接验证”的边界。
- 是否可进入下一阶段：仅可进入总指挥验收；任何进一步采集/行为变更需
  总指挥与用户另行决定。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
