# 子代理执行报告 — 3bnd-iz：deferred B3 诊断发布修复实机复测运行时分析

## 1. 任务与阶段

- 阶段：3bnd-iz（阶段 3 B3：分析 3bnd-iy 诊断发布修复
  `B7661C3D-C877-3105-9676-6CC13F964903` 在 `-rbgpufb3defer` 下的用户实机复测结果）
- 基线提交：`51f8c1a`
- 分支：`wujie14-680m`
- 对应方案/依据文档：
  `docs/local/hidpi-b3-defer-publish-fix-report.md`（3bnd-iy 修复）；
  `docs/local/hidpi-b3-defer-publish-fix-acceptance.md`（3bnd-iy 验收及判读修正）；
  对照：`docs/local/hidpi-b3-switch-defer-snapshots-report.md`（3bnd-ix，修复前
  `RBFBScaled*` 延迟一次发布）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-defer-publish-runtime-report.md` | 新增本运行时分析报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 `## 3bnd-iz (2026-12-29): ...` 条目 | 否 |

- 本次仅做只读分析与文档，**未改动**任何源码、测试、构建产物或硬件状态；
  未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main；
  未改动 `docs/local/README.md`。
- 未提交用户未提交文件：`tools/modeset.m`、`.vscode/`、
  `tools/re/__pycache__/`。
- 本报告不提交（`docs/local/` 报告按约定留在本地）。

## 3. 实现说明（数据核对与分析）

### 3.1 文件清单与时间顺序（只读 `ls -lT /tmp/rb-defer-pub-after-*.txt`）

4 个文件全部存在，mtime 递增且与文件名序号一致，无倒序/交叉：

| 序 | 文件 | mtime（本地） | 对应用户切换 |
|---|---|---|---|
| 1 | `/tmp/rb-defer-pub-after-1.txt` | 14:24:40 | 1440 → 1600 后 |
| 2 | `/tmp/rb-defer-pub-after-2.txt` | 14:25:34 | 1600 → 1440 后 |
| 3 | `/tmp/rb-defer-pub-after-3.txt` | 14:26:23 | 1440 → 1280 后 |
| 4 | `/tmp/rb-defer-pub-after-4.txt` | 14:27:18 | 1280 → 1440 后 |

相邻文件 mtime 间隔约 54 s / 49 s / 55 s（mtime 非内核时间戳，仅作量级
参考）。文件均为 ioreg 文本捕获，每个 `RBFB*` 键在单个 framebuffer 节点内
各出现 1 次，读数无重复/冲突。

### 3.2 逐次关键读数（文件内实测键值）

`RBFBScaled*`、`RBFBCapPlanHubpPitch`、`RBFBAmtrFlipPitch*`、
`RBFB3Defer*`：

| 文件 | Scaled Active / ActiveIdx | Writes / WriteOk / ReadbackOk / Restores | ScaledWhy | CapPlanHubpPitch | FlipPitch / Exp / Bad | FlipPitchSets | Defer P / C / R / A | Pending / Why | Slot / Armed |
|---|---|---|---|---|---|---|---|---|---|
| after-1（1600） | Yes / 1 | 2 / 2 / 2 / 0 | 0 | 3199 | 3200 / 3200 / 0 | 113 | 2 / 2 / 0 / 0 | 0 / 0 | 0 / Yes |
| after-2（1440） | Yes / 0 | 3 / 3 / 3 / 0 | 0 | 2879 | 2880 / 2880 / 0 | 43 | 3 / 3 / 0 / 0 | 0 / 0 | 0 / Yes |
| after-3（1280） | No / 0 | 3 / 3 / 3 / 1 | 0 | 2879 | 2560 / 2560 / **1** | 181 | 4 / 3 / 1 / 0 | 0 / 0 | 0 / Yes |
| after-4（1440） | Yes / 0 | 4 / 4 / 4 / 1 | 0 | 2879 | 2880 / 2880 / 0 | 47 | 5 / 4 / 1 / 0 | 0 / 0 | 0 / Yes |

模式/分辨率相关键：

| 文件 | ModeLastAsked | SwitchAsked | ModeSwitches | ModeReqCalls | ModeCur | GeoW / GeoH | HiDpiLogicalW / H | TimingW / V | CurrentPixelClock |
|---|---|---|---|---|---|---|---|---|---|
| after-1 | 201 | 201 | 2 | 4 | 100 | 2560 / 1600 | 1280 / 800 | 2560 / 1600 | 537605291 |
| after-2 | 200 | 200 | 3 | 5 | 100 | 2560 / 1600 | 1280 / 800 | 2560 / 1600 | 537605291 |
| after-3 | 100 | 100 | 4 | 6 | 100 | 2560 / 1600 | 1280 / 800 | 2560 / 1600 | 537605291 |
| after-4 | 200 | 200 | 5 | 7 | 100 | 2560 / 1600 | 1280 / 800 | 2560 / 1600 | 537605291 |

- `RBFBScaledId0=200`（IOFB mode 200 = 2880x1800，1440x900 HiDPI）、
  `RBFBScaledId1=201`（IOFB mode 201 = 3200x2000，1600x1000 HiDPI）、
  mode 100 = 2560x1600（1280x800 HiDPI）。`ModeLastAsked` 序列
  201→200→100→200 与切换目标（1600→1440→1280→1440）一致。
- 4 个 ioreg 捕获中没有 WindowServer/CG 分辨率键，无法直接读取 CG 逻辑
  分辨率；本报告以 `ModeLastAsked`/`SwitchAsked` 结合 `RBFBScaledId*` 作为
  当前档位的模式证据，不把 `GeoW/H`、`HiDpiLogical*`、`TimingW/V`（全程
  恒定 2560x1600 / 1280x800）当作当前档位判据。

### 3.3 发布修复有效性核对（每项均为 4 个文件实测值对比）

| 切换目标 | 期望（发布值立即对应档位） | after 文件实测 | 判读 |
|---|---|---|---|
| 1600（after-1） | `ScaledActive=Yes` / `ActiveIdx=1` | Yes / 1 | 一致 |
| 1440（after-2） | `ScaledActive=Yes` / `ActiveIdx=0` | Yes / 0 | 一致 |
| 1280（after-3） | `ScaledActive=No` / `ActiveIdx=0` | No / 0 | 一致 |
| 1440（after-4） | `ScaledActive=Yes` / `ActiveIdx=0` | Yes / 0 | 一致 |

`RBFB3DeferPrepares/Commits/Restores` 与 `RBFBScaled*` 增量：

| 切换 | Defer 变化 | Scaled 变化 | 判读 |
|---|---|---|---|
| after-1（1440→1600 APPLY） | P 2→2（含 boot+本次），C 2，R 0 | Writes 2 / WriteOk 2 / Restores 0 / ActiveIdx 1 | APPLY 计入 Writes，发布已指向 slot 1 |
| after-2（1600→1440 APPLY） | P 2→3，C 2→3，R 0 | Writes 2→3 / WriteOk 2→3 / Restores 0 / ActiveIdx 0 | APPLY 计入 Writes，发布已回到 slot 0 |
| after-3（1440→1280 RESTORE） | P 3→4，C 3（不变），R 0→1 | Writes 3（不变）/ WriteOk 3 / Restores 0→1 / Active No | RESTORE 不增 Writes，仅 `ScaledRestores` 增；发布已反映非 scaled |
| after-4（1280→1440 APPLY） | P 4→5，C 3→4，R 1（不变） | Writes 3→4 / WriteOk 3→4 / Restores 1 / ActiveIdx 0 | APPLY 计入 Writes，发布已指向 slot 0 |

- `RBFBCapPlanHubpPitch` 序列 3199→2879→2879→2879：
  - after-1 = 3199，与最近一次 APPLY（1600）对应；
  - after-2 = 2879，与最近一次 APPLY（1440）对应；
  - after-3 = 2879，1280 为 RESTORE（`b3Cap` 仅由 APPLY 填充），保留上次
    APPLY 值属 3bnd-iy 验收报告已确认的预期，不是发布滞后；
  - after-4 = 2879，与最近一次 APPLY（1440）对应。
- `RBFBScaledWriteOk` 全程等于 `RBFBScaledWrites`（2/3/3/4），
  `RBFBReadbackOk` 全程等于 `WriteOk`（2/3/3/4）；`RBFBScaledWhy=0`。
- 与修复前 3bnd-ix 对照：3bnd-ix 中 after-1 仍显示 boot 的
  `Active=Yes/Idx=0/Writes=1`、after-4 显示 `Active=No/Idx=0/Writes=3/Restores=1`；
  本次 after-1 已是 `Yes/1/Writes=2`、after-4 已是 `Yes/0/Writes=4`，逐个切换
  都即时对应当前档位，**发布修复在本次 4 次切换中确认生效**。

### 3.4 1280 过渡 `FlipPitchBad=1`

- after-3（切到 1280 后）为 `FlipPitch=2560`、`Exp=2560`、`Bad=1`，
  `FlipPitchSets=181`；after-4（切回 1440 后）`Bad=0`，`FlipPitchSets=47`
  （APPLY 成功路径重新清零 pitch 计数）。
- 与 3bnd-ix 对照一致：3bnd-ix 的 1280 稳态同样为 `Bad=1`，且 Sets 615→679
  期间 Bad 未再增长，说明是 1440→1280 RESTORE 过渡瞬间的一次性失配计数，
  切换 4 的 APPLY 清零后归零。该计数属延迟路径既有现象，**不是本次仅补
  `b3Publish()` 的发布修复造成的回归**（修复不触碰硬件写、pitch 统计或
  APPLY/RESTORE 逻辑）。
- 本次 4 个文件只有切换后的即时快照，没有 1280 稳态快照；因此“稳态不增长”
  依据 3bnd-ix，本次只确认 after-3 为 1、after-4 归零。

### 3.5 用户实机观测 vs 文件读数 vs 分析判读

- **用户实机观测（用户陈述，非子代理采集）**：UUID
  `B7661C3D-C877-3105-9676-6CC13F964903` 构建已安装并在运行、boot-args 仍含
  `-rbgpufb3defer`、未删除该 token、未重启；四次切换（1440→1600、1600→1440、
  1440→1280、1280→1440）用户目视均无花屏。
- **文件读数（从 4 个 `/tmp/rb-defer-pub-after-*.txt` 实测键值）**：见 3.2–3.4。
- **分析判读**：
  1. 发布值 `RBFBScaledActive/ActiveIdx` 每次切换后立即对应当前档位；
     `Writes` 仅在 APPLY 递增，RESTORE 仅增 `Restores`；`CapPlanHubpPitch`
     与最近一次 APPLY 对应，1280 保留 2879 为预期。
  2. 计数 `Prepares 2→3→4→5`、`Commits 2→3→3→4`、`Restores 0→0→1→1`、
     `Aborts/Pending/Why` 全程 0，与四次切换的操作序列（3 APPLY + 1 RESTORE，
     外加 boot 后首次 APPLY 已计入 after-1 基线）一致。
  3. 1280 `FlipPitchBad=1` 为过渡计数，切换 4 后归零，与 3bnd-ix 一致。

### 3.6 仍未覆盖（不夸大）

- 睡眠/唤醒后的状态与 `Pending` 残留（4 个文件无唤醒事件）；
- 无 `amtr` flip 的极端场景（所有文件 `FlipPitchSets>0`）与 pending 停留/回退；
- 长时间运行（本次观测窗口约 3 分钟，且只有切换后即时快照、无稳态快照）；
- 逐帧/录屏视觉证据（只有用户主观“无花屏”，无截图/录屏，不能排除未被
  注意的短暂异常）；
- CG 逻辑分辨率的直接读数（本次 ioreg 捕获无 CG 键，档位由模式键推断）；
- 延迟提交解锁后即时读回（不做两帧等待）在更多工况下的稳定性。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/基线检查 | `git branch --show-current`、`git log --oneline -5`、`git status --short` | `wujie14-680m`，HEAD `51f8c1a`；仅 `tools/modeset.m` 已修改、`.vscode/` 与 `tools/re/__pycache__/` 未跟踪（未提交） |
| 文件存在性与顺序检查 | `ls -lT /tmp/rb-defer-pub-after-*.txt` | 4 个文件全部存在，mtime 14:24:40→14:27:18 递增 |
| 键值提取 | `grep -a -o -E '"RBFB..." = [^ ]+'` 逐文件提取并排序核对 | 见 3.2–3.4 |
| 修复代码核对 | `git show e5fd5e6 -- src/fbkext/RBAMDFramebufferB3.cpp` | 确认仅在 `b3DeferCommitWithFlip()` 退出路径增加 `b3Publish()`，未改硬件写/计数逻辑 |
| hosttest / fbkext | 未运行 | 本次无源码/测试改动，不适用 |

## 5. 实机/用户验证

- 用户提供读数/陈述：见 3.1（4 个文件 mtime）、3.5（UUID、`-rbgpufb3defer`
  保留、未重启、4 次切换目视无花屏）。
- 文件实测读数：见 3.2–3.4。
- 对照/回归指标：`RBFB3DeferAborts=0`、`Pending=0`、`Why=0` 全程；
  1600 `3200/3200 Bad=0`、1440 `2880/2880 Bad=0`、1280 `2560/2560 Bad=1`、
  最终 1440 `2880/2880 Bad=0`；`ScaledWriteOk`/`RBFBReadbackOk` 与
  `ScaledWrites` 一致；`ScaledWhy=0`。
- 未验证项：见 3.6。

## 6. 风险与遗留

- 未闭合问题：
  1. 1280 restore 过渡仍出现 1 次 `FlipPitchBad` 计数；稳态不增长且用户目视
     无花屏，但逐帧视觉与根因帧未采集。
  2. 睡眠/唤醒、无 flip、长时间稳定性仍未验证；当前仍只应保持 opt-in。
  3. 延迟提交读回为解锁后即时读回，弱于原路径两帧等待。
  4. 本次捕获无 CG 分辨率直接键，当前档位依赖模式键判读。
- 回滚路径：用户移除 `-rbgpufb3defer` 并重启回到既有行为；不要
  `kmutil unload` framebuffer（会 panic，规则 2sq）。
- 需要总指挥决定的事项：是否要求用户补充睡眠唤醒/无 flip/长时/稳态/录屏
  读数；在拿到这些证据前是否保持 opt-in（不建议直接默认化）。

## 7. 子代理结论

- 是否达成阶段目标：是。完成 4 个实机复测文件的逐项读数提取与核对，确认
  3bnd-iy 发布修复在 4 次切换中即时反映 `RBFBScaled*`/`CapPlanHubpPitch`，
  计数与操作序列一致，1280 `FlipPitchBad=1` 为既有过渡计数而非回归。
- 是否可进入下一阶段：发布修复的本次 4 次切换验证有效；但睡眠唤醒/无 flip/
  长时/稳态/逐帧录屏仍缺证据，延迟路径应继续保持 opt-in，待补充证据后再
  讨论默认化。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
