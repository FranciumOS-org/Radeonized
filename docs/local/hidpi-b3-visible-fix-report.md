# 子代理执行报告 — HiDPI B3 预装 scaled 模式在 CoreGraphics 中可见性修复

## 1. 任务与阶段

- 阶段：B3（预装 scaled HiDPI 模式在 CoreGraphics 中可见性修复）
- 基线提交：`wujie14-680m` @ `e329cac`（HEAD，在 `753dcd4` 多档预装之上）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-tiers-report.md`、`docs/local/hidpi-b3-preinstall-runtime-report.md`、`docs/local/b3-cg-filter-fix-report.md`、`docs/local/b3-cg-filter-fix2-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | `rb_b3_mode_flags()` 不再置 `0x200` (`kDisplayModeNotPresetFlag`)，B3 scaled 模式 flags 由 `Valid|NotPreset|Safe[+ValidForHiRes]` 改为 `Valid|Safe[+ValidForHiRes]`，与 native 模式一致 | 否（纯标志位计算） |
| `tools/hosttest/b3_test.c` | 更新 `rb_b3_mode_flags` 精确字断言（`0x203`→`0x3`，`0x00800203`→`0x00800003`），新增 disarmed 恒等、scaledIndexOf 等价、getDisplayModeCount 等价用例 | 否（纯 hosttest） |

## 3. 实现说明

- 做了什么：把 `rb_b3_mode_flags()` 中的 `0x1u|0x2u|0x200u` 改为 `0x1u|0x2u`，去掉 `kDisplayModeNotPresetFlag`。B3 scaled 模式（id 200/201，2880x1800/3200x2000 backing）的 `getInformationForDisplayMode` flags 与 native 模式一致，不再被 CoreGraphics 的“duplicate low-resolution”过滤误判。
- 新增/修改的 API、诊断键、默认 token：无新增 API。`rb_b3_mode_flags` 是内联 pure 函数，只对 B3 预装路径生效（`-rbgpufbscaledwrite` 等四个 opt-in token 全开时才预装），默认关闭行为不变。
- 明确未做：未改 `getDisplayModeCount`/`getDisplayModes`/`getTimingInfoForDisplayMode`/`getPixelInformation` 的返回值；未改 nominal/refresh/PI；未写任何寄存器；未安装/加载 kext；未 sudo；未改 boot-args；未提交 modeset.m（工作区预有的未关联改动）。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed`（含新增 b3 断言） |
| break-it | 临时将 `rb_b3_mode_flags` 复原为含 `0x200` | 真实 FAIL：`FAIL b3:303`、`FAIL b3:304`、`FAIL b3:309`（x4），`hosttest` 非零退出；恢复后全通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1`（x86_64） |
| 提交 | `git commit` | `ab387d0`，`3bnd-hu: drop NotPreset from B3 scaled mode flags so CG offers them` |

## 5. 实机/用户验证

- 用户提供读取：无（本次未安装/加载 kext，未重启，未做 CG 只读枚举验证）。
- 对照/回归指标：`make hosttest` 全过；`make fbkext` 二进制 UUID 因源码改动而移动（`E19B7214-...`，与基线不同）；break-it 产生真实 FAIL 并恢复。
- 未验证项：实机 `ioreg`/`system_profiler`/`CGDisplayCopyAllDisplayModes` 只读枚举确认 scaled 模式（1440x900/1600x1000）出现在 CG 列表；实机模式选择与硬件写路径。

## 6. 风险与遗留

- 未闭合问题：CG 默认过滤“duplicate low-resolution”模式（`modeset.m` 注释已证实），`kCGDisplayShowDuplicateLowResolutionModes` 选项可取消过滤；本修复去掉 NotPreset 使 scaled 模式 flags 与 native 一致，但是否足以让 CG 默认列表中出现 scaled 模式，仍需实机只读枚举确认。
- 回滚路径：`git revert ab387d0` 即可恢复 NotPreset 行为；B3 预装本身不写寄存器，移除任一 opt-in token 重启即不预装。
- 需要总指挥决定的事项：是否安装新 UUID 做只读枚举验收（预期新增 1440x900 与 1600x1000 两档），并决定是否进入模式选择与硬件写验证。

## 7. 子代理结论

- 是否达成阶段目标：达成（最小化证据-based 代码修复、hosttest 新增覆盖、break-it 真实 FAIL/恢复、fbkext 构建成功、已提交 `ab387d0`）。
- 是否可进入下一阶段：待总指挥验收；建议先只读枚举验证 CG 是否列出 scaled 模式，再决定是否进入模式选择。
- 子代理签名/日期：Kilo / 2026-12-26
