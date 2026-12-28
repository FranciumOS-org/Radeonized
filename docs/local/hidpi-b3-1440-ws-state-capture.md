# 子代理诊断方案 — 1440×900 切换后 WindowServer/CoreDisplay 状态采集

> 说明：子代理因上游免费模型限流未能启动，本方案由总指挥代行完成。
> 只读方案：不改源码、不安装/加载 kext、不 sudo、不改 boot-args、不切换模式。

## 1. 背景

1440 模式切换已经确认：

- `RBFBModeLastAsked=200`、`RBFBModeLastRet=0`：`setDisplayMode` 返回成功；
- `RBFBScaledActiveIdx=0`、`RBFBCapPlanHubpPitch=2879`：2880×1800 plan 已是
  active；
- 等 10 秒后 `RBFBAmtrSetsSinceApply=0`：没有 amtr 事务。

统一日志中没有找到 1440 切换时 CoreDisplay/IOFBSetMode 的明确错误。需要进一步
判断是 CoreDisplay/WindowServer 把显示标记为 offline，还是 WindowServer 认为
显示在线但不再提交帧，或 accelerator 进程卡住。

## 2. 采集步骤（在 1440 花屏状态，等待 10 秒后执行）

```bash
# 1) 当前驱动器计数（与 1600 场景对照）
ioreg -rl -c RBAMDFramebuffer | grep -E \
'RBFBModeReqCalls|RBFBModeLastRet|RBFBModeLastAsked|RBFBScaledActive|RBFBScaledActiveIdx|RBFBCapIdx|RBFBCapPlanHubpPitch|RBFBAmtrSetsSinceApply|RBFBAmtrSets|RBFBAmtrApplyMarked'

# 2) WindowServer/CoreDisplay 状态
/tmp/cgstate.swift

# 3) 进程状态
ps -axo pid,stat,etime,comm | grep -E 'WindowServer|WindowServer|MTLCompilerService' | grep -v grep

# 4) 最近日志（用 /usr/bin/log，避开 zsh 内建）
/usr/bin/log show --last 2m --style compact --predicate \
'processImagePath CONTAINS "WindowServer" OR processImagePath CONTAINS "GPUWrangler" OR eventMessage CONTAINS "CoreDisplay"' \
| grep -iE 'offline|mode|error|fail|display|CGX' | tail -80
```

`/tmp/cgstate.swift`（可由用户自行创建，或临时用 `swift -e` 等价的命令）：

```swift
import AppKit
import CoreGraphics

let d = CGMainDisplayID()
print("displayID=\(d)")
print("isOnline=\(CGDisplayIsOnline(d)) isAsleep=\(CGDisplayIsAsleep(d))")
if let m = CGDisplayCopyDisplayMode(d) {
    print("mode=\(m.width)x\(m.height) pixel=\(m.pixelWidth)x\(m.pixelHeight) \(m.refreshRate)Hz")
}
print("bounds=\(CGDisplayBounds(d))")
if let s = NSScreen.main {
    print("nsscreen=\(s.frame) backing=\(s.backingScaleFactor)")
}
```

直接使用命令行版本（无需落盘）：

```bash
swift -e 'import AppKit
import CoreGraphics
let d=CGMainDisplayID()
print("id=\(d) online=\(CGDisplayIsOnline(d)) asleep=\(CGDisplayIsAsleep(d)) bounds=\(CGDisplayBounds(d))")
if let m=CGDisplayCopyDisplayMode(d) { print("mode=\(m.width)x\(m.height) pixel=\(m.pixelWidth)x\(m.pixelHeight) \(m.refreshRate)Hz") }
if let s=NSScreen.main { print("nsscreen=\(s.frame) backing=\(s.backingScaleFactor)") }'
```

## 3. 判读表

| 结果 | 判定 | 下一步 |
|---|---|---|
| `isOnline=false` 或 `mode=0x0` | CoreDisplay/WindowServer 把显示标为 offline；与 `amtr=0` 一致 | 查 `getInformationForDisplayMode`/`validateDetailedTiming` 返回的 mode flags/nominal；回归已排除的 1440 元数据问题 |
| `isOnline=true`、mode=1440，但 `SetsSinceApply=0` | WindowServer 在线但未提交帧 | 查 prop/IOAccelerator 的 flip 提交流程；考虑在 `amtr`/`setDisplayMode` 增加只读时间戳计数器 |
| `isOnline=true` 但 mode 仍为 1600 | 切换被系统回退 | 查 WindowServer 为什么回退/请求 201 |
| `WindowServer` 进程 stat 异常 | 合成器卡住/阻塞 | 查崩溃/阻塞日志与 sample |
| `sets>0` | 有帧回流，需结合 pitch/flip 数据 | 回到 flip pitch 分析 |

## 4. 可选的下一代码探针（仅在前述 API 不足时）

- 在 `getInformationForDisplayMode(1440 id)` / `validateDetailedTiming` 里增加
  只读次数与最后返回，发布 `RBFBModeInfoAsks/Ret/Last`；
- 在 `setDisplayMode` 成功之后记录一个单调序号并在 `amtr` 入口记录序号，
  明确是否存在“请求成功但 accelerator 从未再进入 amtr”；
- 全部只读计数、默认禁用 token、不写硬件寄存器。

## 5. 安全

- 1440 默认禁用，仅在 `-rbgpufb1440diag` 存在时暴露；
- 测试完成后移除 `-rbgpufb1440diag` 并重启；
- 不进入模式后不要反复尝试；若卡死，重启恢复 1600/默认。
