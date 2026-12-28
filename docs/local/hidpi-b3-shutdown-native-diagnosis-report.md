# 子代理执行报告 — 关机阶段回退 1280x800 诊断（3bnd-iq）

## 1. 任务与阶段

- 阶段：3bnd-iq（阶段 3：关机/退出/显示睡眠阶段切回 1280x800 原生模式的诊断）
- 基线提交：`dad8ed6`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/README.md`（只读，未修改）、
  `docs/local/hidpi-b3-switch-glitch-diagnosis-report.md`
- 目标：静态梳理关机/退出/显示睡眠路径中，是 WindowServer/CoreDisplay
  主动请求 native mode，还是驱动自身路径自动 `b3RestoreNative()`；评估现有
  诊断能否捕获该事件，并给出用户在关机前/关机窗口留证与判读步骤。

## 2. 改动范围

本次**未改动任何源码或测试**。

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/JOURNAL.md` | 追加 `## 3bnd-iq (2026-12-28)` 记录 | 否 |
| `docs/local/hidpi-b3-shutdown-native-diagnosis-report.md` | 本报告（不提交） | 否 |

- 未改动 `src/fbkext`、`src/common`、`tools/hosttest`。
- 未新增诊断键、未新增硬件写、未改动 1440/1600 路径或 1440 合同。
- 未修改 `docs/local/README.md`。
- 未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 静态分析（全部为源码事实，非实机实测）

### 3.1 驱动中所有写 HUBP pitch 的位置

源码全树中写 `RB_DSCL_REG_HUBP_PITCH_OFF` 的位置只有两处：

1. `b3ApplySlot()` — `src/fbkext/RBAMDFramebufferB3.cpp:423`（应用缩放档）。
2. `b3RestoreNative()` — `src/fbkext/RBAMDFramebufferB3.cpp:552`（恢复原生
   快照 pitch）。

`hubpSetup()` 只是读取并缓存 `RB_HUBP_REG_PITCH`
（`src/fbkext/RBAMDFramebufferHUBP.cpp:524`），`hubpProgram()` 在 `'amtr'`
路径只重写 flip surface 地址（`src/fbkext/RBAMDFramebuffer.cpp:2843-2855`），
不改 pitch/分辨率。因此，**能改变当前分辨率的 HUBP pitch 写入只可能来自
`b3ApplySlot` 或 `b3RestoreNative`**。

### 3.2 所有 `b3RestoreNative()` 调用点

`b3RestoreNative()` 定义在 `src/fbkext/RBAMDFramebufferB3.cpp:518-606`：
锁 `b3Acquire`（`:544-550`）→ 写回快照里的 HUBP pitch/ADDR_CONFIG/viewport
与 DPP DSCL 字段（`:552-576`）→ 解锁/等帧/读回校验（`:578-589`）→ 成功清
`scaledActive` 并 `scaledRestores++`（`:591-598`）；失败同样清
`scaledActive` 并 `scaledRollbackFails++`（`:600-605`）。

全部调用点：

| 调用点 | 位置 | 触发条件 |
|---|---|---|
| `setDisplayMode()` 缩放档→另一缩放档 | `src/fbkext/RBAMDFramebuffer.cpp:2224` | WindowServer/CoreDisplay 调用 `setDisplayMode()` |
| `setDisplayMode()` 当前缩放档→原生档 | `src/fbkext/RBAMDFramebuffer.cpp:2240` | WindowServer/CoreDisplay 显式请求原生模式 |
| `b3ApplySlot()` 写入/解锁/读回失败回滚 | `src/fbkext/RBAMDFramebufferB3.cpp:462,472,491` | 仅一次失败的缩放 apply |
| `stop()` 驱动卸载/终止 | `src/fbkext/RBAMDFramebuffer.cpp:1850-1852` | IOService `stop()` 且 `scaledActive` |

**没有其他自动恢复原生的驱动路径。**

### 3.3 关机路径：WindowServer/CoreDisplay 请求 vs 驱动自发回退

- **请求路径**：`RBAMDFramebuffer::setDisplayMode()` 在
  `src/fbkext/RBAMDFramebuffer.cpp:2196`：
  - `modeReqCalls++`（`:2199`），`b3SwitchBegin(displayMode)`（`:2201`）；
  - `modeLastAsked = displayMode`（`:2210`）；
  - 当前为缩放档且请求的是原生模式 → `b3RestoreNative()`（`:2240-2243`）；
  - 原生 ID 在同一路径也走 `modeApply()`（`:2264`）或直接返回。
  - 当前模式 ID：原生 `kModeIDFast = kModeIDBase = 100`
    （`src/fbkext/RBAMDFramebuffer.hpp:221-222`）；B3 缩放档为 `200`（1440）
    与 `201`（1600）（`src/common/rb_b3.h:26,593-595`）。当前模式表内不存在
    138；若窗口日志出现 138，它不是本构建的模式 ID，需要单独核对来源。
- **`stop()` 自动恢复**：`src/fbkext/RBAMDFramebuffer.cpp:1833-1873`，
  在 `curTeardown()`/`hubpTeardown()` 之前、关闭 VBL 回调后，若
  `scaledActive` 则调用 `b3RestoreNative()`（`:1850-1852`）。这是唯一的
  驱动侧“非用户请求自动回退”路径，但它依赖 IOService `stop()` 被调用；
  正常关机是否调用 `stop()` 本次未实测，不能当作已证实。
- **`modeTeardown()`**：`src/fbkext/RBAMDFramebufferModes.cpp:184-194`
  只在 `stop()` 中、且仅是刷新率模式（`-rbgpufbmodes`）回原生刷新率，
  不恢复 B3 分辨率。
- **显示睡眠 / 电源状态**：
  - `setAttribute(kIOPowerAttribute / kIOPowerStateAttribute)`
    （`src/fbkext/RBAMDFramebuffer.cpp:2704-2712`）→ `fbslEvent()`
    （`src/fbkext/RBAMDFramebufferBacklight.cpp:540-589`）；
  - `setAttributeForConnection(kConnectionPower)`
    （`src/fbkext/RBAMDFramebuffer.cpp:2455-2462`）→ 同一个 `fbslEvent()`；
  - `fbslEvent()` 只改背光 duty（DARKEN/LIGHTEN），**不调用
    `b3RestoreNative()`，不调 `setDisplayMode()`**；
  - 且 `-rbgpufbsleep` 默认不启用（`src/common/rb_defaults.h:156-159`，
    `src/fbkext/RBAMDFramebuffer.cpp:851` 的 `argOn`）。
- **`enableController()`**（`src/fbkext/RBAMDFramebuffer.cpp:2308-2313`）为空实现。
- **`getCurrentDisplayMode()`**（`:2183-2194`）仅查询，阅读缩放/原生 ID。

**静态结论（待实机验证）**：驱动在显示睡眠或电源状态回调中不会主动恢复原生；
唯一非 `setDisplayMode()` 的自动回退是 `stop()`（以及失败回滚，且失败回滚先
需要一次缩放 apply）。因此关机“只剩壁纸”阶段切回 1280x800 最可能的路径是
**WindowServer/CoreDisplay 在会话销毁/关机时主动调用
`setDisplayMode(100)`**，由 `RBAMDFramebuffer.cpp:2240` 触发
`b3RestoreNative()`；`stop()` 路径是次要候选，正常关机是否走到未实测。

### 3.4 与用户手动切 1280x800 的区分点（静态）

手动在系统设置切到 1280x800 与 WindowServer 关机时请求原生模式，**在驱动
入口处完全同形**：都进入 `setDisplayMode(100, 0)`，都会走
`RBAMDFramebuffer.cpp:2240` 的 `b3RestoreNative()`，都会产生同样的一组
`RBFBModeReqCalls/LastAsked=100/LastRet=0`、`RBFBSwitch*` 与
`RBFBScaledRestores` 自增。驱动侧没有“请求来源”字段，现有诊断无法从单次
`setDisplayMode` 的数值本身区分“用户点击”与“关机时 WindowServer 请求”，
只能靠：

1. 用户操作上下文与时间戳（用户未点击时出现新 `SwitchSeq` + 100）；
2. `/usr/bin/log` 中 WindowServer/CoreDisplay/loginwindow 的会话销毁/显示
   配置日志；
3. 区分 `stop()` 路径：若没有新 `SwitchSeq`/`ModeReqCalls`，但
   `RBFBScaledRestores` 增加且 `RBFBScaledActive` 变 No，则更可能是
   `stop()`（或 apply 回滚，需看 `RBFBScaledRollbacks`）。

### 3.5 现有诊断能否捕获这次回退

| 键 | 发布位置 / 时机 | 关机阶段可捕获性 |
|---|---|---|
| `RBFBScaledActive` / `RBFBScaledActiveIdx` / `RBFBScaledRestores` / `RBFBScaledRollbacks` / `RBFBScaledWhy` | `b3Publish()` 在 `b3RestoreNative()` 内立即 `setProperty`（`RBAMDFramebufferB3.cpp:135-157,530,596,604`） | 注册表在 restore 完成时即更新；只要关机前还有短暂可读窗口即可读到 |
| `RBFBModeReqCalls` / `RBFBModeLastAsked` / `RBFBModeLastRet` / `RBFBModeCur` | 只在 `publishVBLState()` 周期块发布（`RBAMDFramebufferVBL.cpp:799-803`），约每 288 vblank（~2 s，`VBL.cpp:1313-1315`） | 若 WindowServer 退出后 VBL 停止/电源切断前未赶上发布周期，可能停留在旧值；不能据旧值断言“未请求” |
| `RBFBSwitchSeq/Asked/Ret/ActiveBefore/After/FlipsBefore/After/Delta/WritesBefore/After/RestoresBefore/After/FramesBefore/After/Delta` | 由 `b3SwitchBegin/End` 写内存（`B3.cpp:239-256`），只在 VBL 周期块发布（`VBL.cpp:804-819`） | 同上：立即记录在内存，但落注册表受 ~2 s 周期与关机时序限制 |
| `RBFBSnapHubpPitch` / `RBFBCap*` | apply 快照/周期块 | 可看 apply 前 pitch，但不直接标记关机来源 |

结论：现有诊断**能在内存中记录**关机阶段的 `setDisplayMode(100)` 与
`b3RestoreNative()`，也能通过立即发布的 `RBFBScaled*` 在关机前窗口被读到；
但**没有跨关机持久化**：关机后无法读 ioreg，且 `RBFBSwitch*`/`RBFBMode*` 依赖
周期 VBL 发布。无需新增代码即可做静态定位，但用户必须用关机前轮询落盘 +
`/usr/bin/log` 留证，否则证据会丢失。

曾评估“在关机路径新增只读快照”：由于 `stop()` 之后注册表节点已随对象销毁、
无 IOLog（禁止）、NVRAM/落盘属于新的持久化写路径且超出最小必要范围，**本次
不新增新诊断，不加硬件写，不改变时序**。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过（`hosttest: all passed`） |
| break-it | 未改代码，无需新增 break-it | 不适用（沿用 3bnd-ip 的 `RBFBSwitch*` 测试） |
| fbkext 构建 | `make fbkext` + `dwarfdump --uuid` | 构建成功；UUID `37015963-3C27-372D-8B27-4EA3D75AF079`（x86_64，与基线 `f3ba1c4` 相同，因无代码改动） |
| 静态合同核对 | 源码 grep | HUBP pitch 写入仅 `B3.cpp:423` 与 `:552`；1440 `bytesPerRow` 与 pitch 合同未改动 |

## 5. 实机/用户验证

- **未采集**：截至本报告，用户没有提供任何关机阶段 ioreg 轮询、`/usr/bin/log`
  或视觉复现读数；以下仅为待用户执行的采集步骤，不预填任何读数。
- 对照/回归指标：1440 稳态下仍需保持
  `RBFBAmtrFlipPitch=2880`、`RBFBAmtrFlipPitchExp=2880`、
  `RBFBAmtrFlipPitchBad=0`、`RBFBCapPlanHubpPitch=2879`、
  `RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=0`、
  `RBFBScaledWriteOk>=1`、`RBFBReadbackOk>=1`。

### 5.1 安装与基准确认（仅用户执行）

1. 确认构建产物 UUID（本阶段无代码改动，仍为基线诊断构建）：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
   当前仓库源码构建结果应为
   `37015963-3C27-372D-8B27-4EA3D75AF079`。若运行中仍是旧 UUID
   `512E6678-CEB5-3DD4-AB6A-72BA7381530B`，由用户执行安装并重启：
   ```sh
   sudo tools/fbinstall.sh
   ```
2. 重启后确认这是新 boot（`rbgpu-boot` 增加）且 AuxKC 内 UUID 一致：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   nvram -p | grep -E 'rbgpu-boot|rbgpu-fb'
   ```
3. 确认仍在 1440x900 稳态并记录基线：
   ```sh
   ioreg -l -w0 -c RBAMDFramebuffer > /var/tmp/rb-1440-baseline.txt
   grep -E 'RBFB(Mode|Scaled|Switch|Amtr|Snap|Cap)' /var/tmp/rb-1440-baseline.txt
   ```
   记录基线中的 `RBFBModeReqCalls`、`RBFBSwitchSeq`、
   `RBFBScaledRestores`、`RBFBScaledActiveIdx`。

### 5.2 关机窗口留证（仅用户执行）

由于关机后无法读 ioreg，建议在仍处于 1440 桌面且准备关机时启动轮询，
把关键键每 0.2 s 写到文件并逐行 flush；正常关机时文件系统会落盘，重启后可读：

```sh
(
  while :; do
    ts=$(date '+%F %T')
    ioreg -l -w0 -c RBAMDFramebuffer \
      | grep -E 'RBFB(Mode|Scaled|Switch|Amtr|Snap|Cap)' \
      | awk -v ts="$ts" '{printf "%s %s\n", ts, $0; fflush()}'
    sleep 0.2
  done
) > /var/tmp/rb-shutdown-poll.log 2>&1 &
```

然后在系统菜单执行正常关机，观察“桌面窗口消失、只剩壁纸”阶段是否切回
1280x800，等机器完全关机/重启后读取：

```sh
grep -E 'RBFB(Mode|Scaled|Switch)' /var/tmp/rb-shutdown-poll.log | tail -80
```

同时保留重启前统一日志（`/usr/bin/log` 不是 zsh 的 `log` 内建）：

```sh
/usr/bin/log show --last 15m --style compact \
  --predicate 'process == "WindowServer" OR process == "CoreDisplay" OR process == "loginwindow" OR process == "kernel"' \
  > /var/tmp/rb-shutdown-log.txt
grep -Ei 'display|mode|resolution|setDisplayMode|shutdown|logout|teardown|screen' \
  /var/tmp/rb-shutdown-log.txt | tail -120
```

若 `log show` 因权限不足（用户自行决定是否使用 `sudo`）；重启后先确认
新 boot，不要把新 boot 的初始值当作上一 boot 的证据。

### 5.3 判读表（读数未采集，表中为解释规则）

| 观察到的情况（关机前轮询 / 重启后日志） | 判读 |
|---|---|
| `RBFBSwitchSeq` 比基线 +1，`RBFBSwitchAsked=100`，`RBFBSwitchRet=0`，`RBFBSwitchActiveBefore=0`，`RBFBSwitchActiveAfter=0xffffffff`，`RBFBSwitchRestoresAfter-Before>=1`，`RBFBScaledActive=No`，`RBFBScaledActiveIdx=0`，`RBFBScaledRestores` 增加 | WindowServer/CoreDisplay 主动调用 `setDisplayMode(100)`，驱动在 `RBAMDFramebuffer.cpp:2240` 执行 `b3RestoreNative()`；属于合成器请求，不是驱动自发回退 |
| `RBFBModeReqCalls` / `RBFBSwitchSeq` 未增，但 `RBFBScaledActive=No`、`RBFBScaledActiveIdx=0`、`RBFBScaledRestores` 增加 | 未经过 `setDisplayMode` 的恢复：优先怀疑 `stop()` 路径（`RBAMDFramebuffer.cpp:1851`）；若同时 `RBFBScaledRollbacks` 增加，再看是否是 apply 失败回滚 |
| `RBFBScaledActive` 仍为 Yes、`RBFBScaledActiveIdx=0`，但视觉变 1280x800 | 当前驱动的 B3 写路径没有执行；不能用本诊断解释，需检查是否是窗口/合成器层或快照丢失；证据不足，不推断机制 |
| `RBFBModeLastAsked` 最终为 200/201（仍为缩放档）而视觉变原生 | 关机请求未经过 `setDisplayMode`，或周期发布未赶上；需结合轮询文件与 WindowServer 日志，不可把旧值当结论 |
| 轮询文件截断/为空，或没有 `RBFBSwitch*` 行 | 未采集到；不得写成“没有请求”，需要重新按 5.2 采集（例如在关机前确认进程存活、文件可写） |
| 重启后 `/usr/bin/log` 中出现 WindowServer/CoreDisplay 的 display mode / 配置切换 / 会话销毁行，且时间与关机阶段吻合 | 支持“WindowServer/CoreDisplay 在退出时请求原生模式”的解释；仍需与驱动轮询里的 Asked=100 对齐 |
| 轮询/日志中 `RBFBAmtrSetsSinceApply` 或 `RBFBAmtrFlipPitch*` 与基线一致但屏幕尺寸变化 | 说明仅发生模式表/合成器侧变化或采样未覆盖；不构成机制结论 |

### 5.4 失败回滚

- 不要 `kmutil unload` framebuffer（会 panic，规则 2sq）。若重启后显示异常，
  由用户重新执行 `sudo tools/fbinstall.sh` 或使用 `live.bak` 恢复备份后重启；
  不要改 boot-args 由助手操作。
- 本次没有新源码/新硬件写，回滚风险仅限于诊断构建未安装/未重启；已知可用
  运行基线仍为旧 UUID `512E6678-CEB5-3DD4-AB6A-72BA7381530B`。

## 6. 风险与遗留

- 未闭合问题：
  1. 关机阶段是否确实出现 `setDisplayMode(100)` 需要用户按 5.2 采集；
  2. 正常关机是否会走到 IOService `stop()`（触发 `RBAMDFramebuffer.cpp:1851`）
     未实测；
  3. `RBFBSwitch*`/`RBFBMode*` 依赖 VBL 周期发布，关机窗口内可能未刷新；
  4. WindowServer 是否在退出时按用户偏好主动切回原生模式，需 `/usr/bin/log`
     与轮询对齐后才能确认。
- 需要总指挥决定的事项：
  1. 是否让用户按 5.2 在已安装的诊断构建上采集一次关机证据；
  2. 若证实为 WindowServer 主动请求原生，是否要在会话结束阶段保留 1440
     模式（属于行为变更，需另立阶段并经评审，不死在诊断阶段实现）。
- 回滚路径：见 5.4；本阶段未修改代码。

## 7. 子代理结论

- 是否达成阶段目标：是（诊断阶段）。完成关机/退出/显示睡眠路径静态梳理，
  确认驱动侧唯一自动原生恢复点为 `stop()`，电源/显示睡眠路径只操作背光；
  现有只读诊断可记录事件但无跨关机持久化，因此未新增代码，给出用户采集
  与判读方案。
- 是否可进入下一阶段：在用户完成 5.2 采集并区分
  `RBFBSwitchAsked=100`（合成器请求）与无 `Switch` 增长的 `stop()` 路径前，
  不宣称关机回退机制已确定。
- 子代理签名/日期：Particle-1（子代理），2026-12-28
