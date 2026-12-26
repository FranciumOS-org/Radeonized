# 子代理执行报告 — HiDPI B3 下一步（启动预装与可见模式暴露）

## 1. 任务与阶段

- 阶段：B3（scaled HiDPI）可见性/可用性修复；不含硬件写路径实机验证
- 基线提交：`3303563`（B3 实现 `c1d5c5f`，安全修复 `0f16e92`）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-scaled-tiers-design.md`、
  `docs/local/hidpi-b3-runtime-report.md`、`docs/local/hidpi-b3-acceptance.md`
- 参考旧分支：`/Users/monoku/Desktop/Radeonized copy` 的 `b3Preinstall`、
  `b3SetDetailedTimings` 与 `b3-cg-filter-fix-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 预装门控 `rb_b3_preinstall_why()`、候选构建 `rb_b3_preinstall_candidate()` 及 2880×1800 首档常量 | 否（纯计算） |
| `src/fbkext/RBAMDFramebuffer.hpp` | `b3Preinstall()` 声明；`preinstallDone/Why`、`setTimingBaseCalled` 诊断成员 | 否 |
| `src/fbkext/RBAMDFramebufferB3.cpp` | 启动预装实现、诊断发布；移除对基类空存根 `IOFramebuffer::setDetailedTimings()` 的无效调用 | 否（预装不写寄存器） |
| `src/fbkext/RBAMDFramebuffer.cpp` | `start()` 在 `IOFramebuffer::start()` 枚举前调用 `b3Preinstall()` | 否 |
| `tools/hosttest/b3_test.c` | 预装门控/候选/1:1 拒绝 hosttest | 否 |
| `docs/JOURNAL.md` | 新里程碑 `3bnd-hs` | 否 |

## 3. 实现说明

- 根因判断（基于当前 SDK/旧分支源码与本次运行时读数）：
  1. 基类 `IOFramebuffer::setDetailedTimings` 在当前内核是空存根，
     返回 `kIOReturnUnsupported`，原调用惰性无效；`RBFBSetTimingBaseRet=0xE00002C7`
     不能作为 OS 是否接受模式的判据。
  2. 运行时 `RBFBSetTimingCalls=1` 属迟到调用：`IOFramebuffer::start()`
     的模式枚举已在此之前完成，迟到填入 slot 不会出现在 CoreGraphics 列表。
     因此需要在枚举前 `b3Preinstall()` 暴露一个已验证候选 ID（旧分支证据一致）。
- 新增 `b3Preinstall()`：仅在 `-rbgpufbscaledwrite`、`-rbgpufbscaledtiming`、
  B1 timing ready、`-rbgpufbscaler` 声明均已就绪时生效；用与 OS 路径相同的
  `rb_b3_slot_validate`/plan 链验证从 native V2 合成的 2880×1800 候选。
  成功时置 `scaledSlots[0]`、`scaledCount=1`（ID 200），不写任何寄存器，
  不改变 `modeArmed`/native 模式表。失败时保持既有行为并发布拒绝码。
- 移除 `setDetailedTimings()` 成功路径里对基类空存根的调用；新增
  `RBFBSetTimingBaseCalled=false`，`RBFBSetTimingBaseRet` 固定 0（仅表示未调用，
  不是返回值结果）。
- 诊断键：`RBFBPreinstallDone`、`RBFBPreinstallWhy`；
  既有 `RBFBScaledCount/Id0..3`、`RBFBSetTiming*`、`RBFBValidate*` 保留。
- getter 值保持/确认：`getInformationForDisplayMode` 的 scaled 模式
  nominal=backing=2880×1800、刷新率取自 V2；`getPixelInformation` active
  2880×1800、bytesPerRow=11520；`getTimingInfoForDisplayMode` active
  2560×1600、scaled 2880×1800、timing mode id=200。native 模式值未改。
- `validateDetailedTiming` 语义未放宽：只有 B3 write arm 开启且 scaled plan
  有效才返回成功；1:1 native 请求仍以 `RB_B3_VALIDATE_E_PLAN=14` 拒绝。
- 明确未做：未在启动时写寄存器；未触碰 OTG/PHY/DP link/背光/电压；
  未改默认 token/B1/B2 行为；未安装/加载 kext、未 sudo、未改 boot-args。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed`（含 b3 预装/候选/1:1 用例） |
| break-it | 将 `rb_b3_preinstall_why` 的 write-arm 拒绝返回值改为 OK | 真实 FAIL：`FAIL b3:201: rb_b3_preinstall_why(0, 1, 1, 1) == RB_B3_PREINSTALL_E_WRITE`；恢复后重新 `make hosttest` 全通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `0CA9A228-B0B8-3CF0-8FD5-E72C0404F4DF`（x86_64） |
| 静态约束 | 复核 B3.cpp 仅经既有 `b3ApplySlot`/`b3RestoreNative` 写 HUBP/DPP；预装路径无寄存器写 | 通过 |

## 5. 实机/用户验证

- 本次无实机安装/重启；**未验证任何硬件行为**。
- 预期下一启动条件（全部 opt-in）：
  `-rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler -rbgpufbscaledwrite`
  （HiDPI flag 由 `-rbgpufbhidpi` 控制，本次实现未强依赖该 token）。
- 预期读数：
  - `RBFBPreinstallDone=Yes`、`RBFBPreinstallWhy=0`；
  - `RBFBScaledCount=1`、`RBFBScaledId0=200`；
  - `RBFBSetTimingBaseCalled=No`；
  - `RBFBScaledWrites=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`（启动阶段不写）；
  - `getDisplayModeCount` 应包含 8（7 native + 1 scaled），CoreGraphics 应至少
    枚举到新增 scaled 模式（期望 2880×1800 backing / 1440×900 looks-like，
    以实际 CG 读数为准）；native 7 档不变。
- 若安装后仍无新行：读取 `RBFBPreinstallDone/Why`、`RBFBScaledId0`、
  `RBFBSetTimingCalls/Modes` 与 CG 列表，停止于只读，不得选择模式。
- 未验证项：scaled 模式被选择后的 HUBP/DPP 写入、读回、回滚，以及
  `RBFBScaledWrites`/`RBFBReadbackOk`/`RBFBScaledActive` 的真实变化。

## 6. 风险与遗留

- 未闭合问题：实机 CoreGraphics 是否接受预装 ID 200；select 之后硬件写路径
  （HUBP/DPP 写读回、失败回滚）仍完全未验证；旧分支对现代 CoreDisplay 的
  过滤条件仍有 UNKNOWN 成分。
- 回滚路径：移除 `-rbgpufbscaledwrite`（或任一 opt-in token）即不预装、
  不新增模式；预装本身不写寄存器，无硬件残留状态。
- 需要总指挥决定的事项：是否按上述 boot-args 安装新 UUID 并进行只读枚举
  验收；在枚举确认前不得进入模式选择/硬件写验证。

## 7. 子代理结论

- 是否达成阶段目标：**达成“让 scaled 模式在枚举期可见”的实现与静态验证**；
  尚未达成实机可见/硬件可用验证。
- 是否可进入下一阶段：待总指挥验收；实机先做只读枚举检查，确认
  `RBFBPreinstallDone=Yes` 且 CG 出现新行后，再由用户决定是否做模式选择。
- 执行签名/日期：Particle-1（子代理） 2026-12-26
