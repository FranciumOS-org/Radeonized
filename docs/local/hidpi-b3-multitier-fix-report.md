# 子代理执行报告 — HiDPI B3 多档预装可见性归因与 getter 合同锁定

## 1. 任务与阶段

- 阶段：B3 多档预装可见性归因（3bnd-hv）
- 基线提交：`wujie14-680m` @ `d465c4c`（在 `ab387d0` 可见性修复之上，`ab387d0` 建于 `753dcd4` 多档预装）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-tiers-report.md`、`docs/local/hidpi-b3-tiers-runtime-report.md`、`docs/local/hidpi-b3-visible-fix-report.md`、`docs/local/hidpi-b3-visible-fix-runtime-report.md`
- 性质：代码阅读 + hosttest 静态验证，**不加载 kext、不 sudo、不改 boot-args、不写寄存器、不选模式、不安装**

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `tools/hosttest/b3_test.c` | 新增多档 getter 合同断言（计数/ID/标志/nominal/bytesPerRow，1 档 vs 2 档等价） | 否（纯 hosttest） |
| `docs/JOURNAL.md` | 追加 `3bnd-hv` 条目 | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | 无改动（与单档构建 `7b30174` 字节一致） | 否 |
| `src/common/rb_b3.h` | 无改动（break-it 临时改动已恢复） | 否 |

## 3. 实现说明

- 做了什么：
  - 对比 `getDisplayModeCount`/`getDisplayModes`/`getInformationForDisplayMode`/`getPixelInformation`/`getTimingInfoForDisplayMode` 在单档（scaledCount=1）与多档（scaledCount=2）下的行为：`src/fbkext/RBAMDFramebuffer.cpp` 与 `7b30174` **无 diff**，每槽表现完全一致。
  - 核对 mode IDs（200/201）、flags（Valid|Safe[+ValidForHiRes]，已去 NotPreset）、nominal（= 背板尺寸，CG 对半得到 1440x900 / 1600x1000）、刷新率（= 原生约 120 Hz）、timing active/scaled（HACTIVE/VVACTIVE 原生，HSCAILED/VSCAILED 背板）、bytesPerRow（= 背板*4，11520/12800）、count（base+scaledCount = 9）。
  - 在 `tools/hosttest/b3_test.c` 中锁定多档 getter 合同：两槽分别通过 `rb_b3_preinstall_all`，断言 id 200/201、标志 0x00800003/0x3、nominal=背板、bytesPerRow=背板*4、1 档 vs 2 档下槽 0 等价。
  - break-it：临时将 `rb_b3_mode_flags` 复原为含 `0x200`（NotPreset），`make hosttest` 产生 16 行 `FAIL b3:303..360`（含新增合同行 357-360），恢复后全通过。
  - `make fbkext` 构建成功；UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1`（x86_64），与可见性修复构建 `ab387d0` 一致，因未改动 kext 源码。
- 新增/修改的 API、诊断键、默认 token：无。未新增 opt-in token（根因在 CoreGraphics 枚举端，kext 侧已正确暴露，现有 ioreg 键 `RBFBScaledCount`/`RBFBScaledId0..1`/`RBFBModeCount` 已完整发布）。
- 明确未做：未改 `getDisplayModes`/`getInformationForDisplayMode`/`getPixelInformation` 的返回值；未改 nominal/refresh/PI；未改默认行为；未写任何寄存器；未安装/加载 kext；未 sudo；未改 boot-args；未提交 modeset.m（工作区预有的未关联改动）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed`（含新增 b3 多档合同断言） |
| break-it | `rb_b3_mode_flags` 复原含 `0x200` | 真实 FAIL：`FAIL b3:303`、`b3:304`、`b3:309`（x5）、`b3:311`（x5）、`b3:357`、`b3:358`、`b3:359`、`b3:360`，共 16 条，恢复后全通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1`（x86_64，与 `ab387d0` 一致，未移动） |
| 树状态 | `git status` | 仅 `tools/hosttest/b3_test.c` 已改动；`src/common/rb_b3.h` 已恢复与 HEAD 一致 |

## 5. 实机/用户验证

- 用户提供读数：无（本次未安装/加载 kext，未重启，未做 CG 枚举验证）。
- 对照/回归指标：`make hosttest` 全过；break-it 产生真实 FAIL 并恢复；`make fbkext` 二进制 UUID 因无源码改动而不移动；与单档构建 `7b30174` 的 getter 代码逐字节一致。
- 未验证项：实机 `ioreg`/`system_profiler`/`CGDisplayCopyAllDisplayModes`（带 `kCGDisplayShowDuplicateLowResolutionModes` 的未过滤枚举）确认 1440x900/1600x1000 出现在 CG 列表；实机模式选择与硬件写路径。

## 6. 风险与遗留

- 未闭合问题：多档预装内部已接受两档（`ScaledCount=2`、ID 200/201），但 CoreGraphics 默认（过滤）枚举只列出 7 档原生；可见性门限在 CoreGraphics 的 `kCGDisplayShowDuplicateLowResolutionModes` 过滤，而非 kext 模式枚举或 NotPreset 标志。单档构建曾出现 1440x900 必须来自未过滤枚举或不同的 CG 环境，kext 侧无法独力改变。
- 回滚路径：`git revert` 本次 hosttest 改动即可恢复；B3 预装本身不写寄存器，移除任一 opt-in token 重启即不预装；无 kext 源码改动故无 kext 回滚。
- 需要总指挥决定的事项：是否在实机上做未过滤 CG 枚举验收；是否进入模式选择与硬件写验证；在明确前不宣称支持 1440x900/1600x1000/1920x1200 等额外 HiDPI 档位。

## 7. 子代理结论

- 是否达成阶段目标：达成（归因完毕：非 kext 回退，而是 CoreGraphics 默认过滤；多档 getter 合同已通过 hosttest 锁定并经 break-it 验证；fbkext 构建成功；UUID 记录）。
- 是否可进入下一阶段：不可自行进入；建议先由总指挥在实机做只读未过滤枚举验证（`kCGDisplayShowDuplicateLowResolutionModes`），再决定是否进入模式选择。
- 子代理签名/日期：Kilo / 2026-12-26
