# 子代理执行报告 — 1440×900 诊断采集与失败切换恢复兜底

## 1. 任务与阶段

- 阶段：B3-ig（1440×900 根因复核 + 诊断采集 + 恢复兜底）
- 基线提交：`29f8f7c`（分支 `wujie14-680m`）
- 对应分析/方案文档：
  - `docs/local/hidpi-b3-1440-failure-analysis.md`
  - `docs/local/hidpi-b3-1440-failure-capture-analysis.md`
  - `docs/local/hidpi-b3-1440-fix-report.md`
  - 旧分支 `/Users/monoku/Desktop/Radeonized copy/docs/local/`
    的 `b3-objcc-semantics-report.md`、`b3-dscl-latch-report.md`、
    `b3-hubp-tiling-report.md`、`b3-flip-pitch-report.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_dscl.h` | 默认仅允许精确 5:4；`allow_unverified` 仅额外允许精确 9:8；plan 记录该标志；plan_check 同步校验 | 否（纯计算） |
| `src/common/rb_b3.h` | 1440 诊断 tier（默认不启用）、`rb_b3_tier_count/at`、`allow_unverified` 验证包装、`rb_b3_capture`（HUBP 配置 + DSCL 计划/实际字）、恢复重试状态机 | 否 |
| `src/common/rb_dscl_regs.h` | 快照新增读取 HUBP `SURFACE_CONFIG`/`ADDR_CONFIG`/`TILING_CONFIG` | 否（只读快照） |
| `src/fbkext/RBAMDFramebuffer.cpp` | `-rbgpufb1440diag` 仅在 scaled write arm 同时成立时打开 | 否（默认 false） |
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增 `b3Diag1440`、`b3Cap`、`scaledRestoreRetries`、tier why 数组扩到 4 | 否 |
| `src/fbkext/RBAMDFramebufferB3.cpp` | 发布 `RBFBCap*` 诊断；`b3RestoreNative` 变为最多 2 次快照恢复并无论成败清除 `scaledActive`/`scaledActiveSlot`；1440 仅在 diag token 下进入预装与校验 | 是（仍仅既有 HUBP0/DPP0 写集与既有 OTG lock） |
| `tools/hosttest/b3_test.c` | 1440 诊断门控、9:8/5:4 计划、捕获结构、HUBP 偏移、恢复重试策略测试 | 否 |
| `docs/JOURNAL.md` | 追加 `3bnd-ig` 记录 | 否 |

明确未做：

- 未重新启用 1440 默认档，未改变默认 mode 表、默认 token 行为或 1600×1000 路径；
- 未新增 OTG 时钟/光栅、PHY、DP link、背光、电压写入；硬件写集仍为
  HUBP0 pitch/viewport 与 DPP0 DSCL（含既有 OTG master update lock）；
- 未安装/加载 kext，未 sudo，未改 boot-args，未重启；
- 未提交 `tools/modeset.m` 与 `tools/re/__pycache__/`（工作区既有）。

## 3. 根因分析结论（1440×900 为何仍花屏）

### 3.1 已排除

1. **写失败/读回失败**：现场 `RBFBScaledWriteOk=2`、`RBFBReadbackOk=2`、
   `RBFBScaledWhy=0`、`RBFBScaledRollbackFails=0`，说明 `b3ApplySlot`
   写路径与 `rb_b3_readback_ok` 逐字比较均通过；花屏发生时硬件字面
   已等于计划字。
2. **系数表缺 9:8 档**：vendored `_116` 4tap/3tap 表覆盖
   `1.0 <= ratio < 4/3`，2880/2560 = 1.125 与 3200/2560 = 1.25 同表；
   旧分支 hosttest 已钉死 2880×1800 的 ratio/init/taps/LB/pitch/viewport
   与当前公式输出一致（`0x90000`、`0x03100000/0x02900000`、`0x03b00000`、
   4/3 taps、LB_2、`0xb3f`、`0x07080b40`）。默认 5:4 门限是禁用后的
   策略，不是花屏原因。
3. **DSCL_UPDATE 缺写假说**：旧分支
   `b3-dscl-latch-report.md` 已将其降为 D 级；Linux v6.6 不读写该位，
   原子性依赖 OTG master update lock，而本实现已复用该锁并在解锁后
   等待 ≥2 帧再回读。
4. **`RBFBHubp*` 读数“与 1600 相同”不能作为活证**：`RBFBHubpConfig/
   Tiling/AddrCfg/Pitch/ActiveW` 是 `hubpSetup()` 在启动时读入的缓存
   成员，`b3ApplySlot`/翻转路径不会刷新它；因此先前采集到的
   Config=8、Tiling=128、AddrCfg=0、Pitch=2559、ActiveW=2560 是启动
   状态，不是 1440 写入后的实时寄存器值。旧报告据此得出“HUBP 配置
   完全相同”并不成立。

### 3.2 仍存候选（无具体修复，1440 保持禁用）

1. **HUBP 活面配置/布局**：`DCSURF_SURFACE_CONFIG`/`ADDR_CONFIG`/
   `TILING_CONFIG` 与 WindowServer 提交的 2880×1800 IOSurface 行距/
   tiling 是否匹配未决；旧 `b3-hubp-tiling-report.md` 只以 Linux
   线性面推出 `ADDR_CONFIG=0x21002` 与原生 live 0 有字面差，但因果
   未证。新增 `RBFBCap*` 将在下一次 opt-in 现场采集这些实时值。
2. **面行距/翻转语义**：WindowServer 的 `_AMD_PIPE_FLIP+0x14` 行距
   在旧分支曾被确认存在但未被消费；若 2880 面实际 stride 与 B3 写入
   的 `pitch-1=0xb3f` 或 HUBP 表面布局不同，写/读回仍可全过而内容
   错乱。
3. **DMUB/lock 路径差异**：旧分支静态对照中 DCN31/DMUB 条件下
   `pipe_control_lock` 的分支与本实现 OTG lock 的等价性仍为 C 级
   假设。
4. **混叠/渲染端**：若读回、HUBP 活配置与 plan 均一致仍花屏，则需
   转向 DPP 寄存器逐项与 IOSurface 布局比对，或 WindowServer 端
   对 1440 mode 的状态机行为；当前证据不足以给出具体修复。

### 3.3 恢复路径（切回 1600 冻结/无光标）

- `b3RestoreNative()` 原本只在成功时清除 `scaledActive`；遇到
  lock 获取失败、解锁失败或快照比对失败即返回，可能留下
  `scaledActive=true` 陈旧状态，后续切换先被同一恢复路径挡住。
- 现实现：同一快照恢复最多重复 2 次，第二次计入
  `RBFBScaledRestoreRetries`；无论最终成功或失败都清除
  `scaledActive`/`scaledActiveSlot`，失败时记
  `scaledRollbackFails` 并发布 `scaledWhy`，使 `setDisplayMode`
  可确定地回到 native/重试路径，不再卡在“看似仍 active”的状态。
- 若现场仍出现“恢复寄存器成功但整机画面冻结/无光标”，那属于
  WindowServer/合成器在失败模式后的状态未复位，超出 HUBP/DPP 写集
  的驱动范围；本兜底保证寄存器与驱动状态可逆且可重试，不承诺在
  不触碰 OTG/PHY/链路的约束下能重启合成器。

## 4. 诊断采集实现

- `rb_b3_capture` 在每次 `b3ApplySlot` 返回前填入：
  - 尝试索引、why、write_ok、readback_ok；
  - 实际回读的 HUBP `SURFACE_CONFIG`/`ADDR_CONFIG`/`TILING_CONFIG`、
    pitch、viewport start/dim；
  - 计划 `rb_dscl_words` 与实际 `rb_dscl_snapshot`（DSCL ratio/init/
    tap/control/recout/MPC/LB 等全部已采集字）。
- `b3Publish()` 发布 `RBFBCapValid/Idx/Why/WriteOk/ReadbackOk`、
  `RBFBCapHubpSurfCfg/AddrCfg/Tiling/Pitch/VpStart/VpDim`、
  `RBFBCapPlan*` 与 `RBFBCap*` 实际字；`b3RestoreNative` 不清除，
  因此切回 native/1600 后仍可读取最近一次 scaled 尝试。
- 1440 诊断入口：`-rbgpufb1440diag` 且
  `-rbgpufbscaledwrite` 同时存在才在预装/校验阶段临时允许
  2880×1800；无该 token 时默认 tier 表、模式列表与现有行为不变。

## 5. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest（终跑） | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过，exit 0，`665` 个 `^ok`，0 FAIL |
| break-it | 临时将 `rb_b3_restore_next()` 的 RETRY 分支改为 CLEAR，随后恢复 | 真实 FAIL：`FAIL b3:595: rb_b3_restore_next(0u, 0) == RB_B3_RESTORE_RETRY`，`hosttest: 1 FAILED`，exit 2；恢复后 shasum 与备份一致并复跑通过 |
| fbkext 构建 | `env -u DYLD_INSERT_LIBRARIES make fbkext` | 成功，exit 0，x86_64 |
| fbkext UUID | `dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer` | `52D64E5C-F186-3E2C-8440-21B11BF223E0` |

## 6. 实机/用户验证

- 本轮未安装/加载新 kext，未执行实机验证（遵守无 sudo/安装/加载约束）。
- 用户提供的既有现场：1440 花屏时 WriteOk/ReadbackOk=2/2、
  ScaledWhy=0；切回 1600 后冻结/无光标；`ScaledRestores=1`。
- 对照：1600×1000 默认路径无改动；1440 仍默认禁用。
- 待验证：新 `RBFBCap*` 在 opt-in 1440 现场的实时 HUBP surface config/
  tiling、pitch/viewport 与 DSCL words；`RBFBScaledRestoreRetries` 在
  失败恢复时的实际计数。

## 7. 风险与遗留

- 1440 根因仍未定位到可安全修复的单一寄存器；**不得重新启用默认 1440 档**。
- 1440 diag token 仅为一次性诊断入口，需配合 `-rbgpufbscaledwrite`，
  默认关闭；若不需要诊断，勿在启动参数中启用。
- 恢复兜底只保证驱动状态清除与快照重复恢复；WindowServer 冻结若
  由合成器状态导致，仍可能需要用户重启/重新登录恢复。
- 报告文件未提交（按要求）；源码/测试/JOURNAL 已提交（见下）。

## 8. 子代理结论

- 是否达成阶段目标：是——完成根因复核与排除记录、诊断采集与恢复兜底，
  1440 保持默认禁用。
- 是否可进入下一阶段：可，在获得 opt-in 1440 现场 `RBFBCap*` 读数后
  再评估根因与是否重新启用。
- 子代理签名/日期：Particle-1 2026-12-27
