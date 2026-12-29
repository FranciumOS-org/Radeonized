# 3bnd-jb：默认开启 deferred B3 write 实机复测运行时验证报告

## 1. 任务与阶段

- 阶段：3bnd-jb（默认开启 deferred B3 write 的实机复测数据分析）
- 基线提交：`f10d623`
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-b3-defer-default-report.md`（3bnd-ja）
  - 构建 UUID：`8942657C-6EAB-3B5D-A7FA-9BAB940EF613`
- 性质：只读分析与文档。未修改源码/测试/硬件，未安装 kext，未改 boot-args，未重启，未 push。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/JOURNAL.md` | 末尾追加 3bnd-jb 条目 | 否 |
| `docs/local/hidpi-b3-defer-default-runtime-report.md` | 新增本报告（不提交） | 否 |

## 3. 数据来源区分

- **用户实机观测（用户自述，非子代理读取）**：
  - 已安装 UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（3bnd-ja 构建）。
  - 已删除 boot-args 中的正 token `-rbgpufb3defer`（用户表述为
    `-rbgpunofb3defer`；该负 token 并非必须，仅表示正 token 已移除）。
  - 已重启。
  - `AuxKC` 的 `CFBundleIdentifier`/UUID 读数为上述新 UUID（系统加载了该构建）。
  - `nvram -p | grep -o -- '-rbgpufb3defer' || echo "token removed"` 输出
    `token removed`：即正 token **不在** boot-args。
  - 目视：4 次切换（1440→1600、1600→1440、1440→1280、1280→1440）均**无花屏**。
  - 重启后首读数：`RBFB3DeferArmed=Yes`、`Prepares=1`、`Commits=1`、`Restores=0`、
    `Aborts=0`、`Pending=0`、`Why=0`（boot 首次 1440 apply）。
- **文件读数（本子代理独立读取 `/tmp` 下列文件）**：
  - `/tmp/rb-defer-default-after-1.txt`（mtime 15:08，1600）
  - `/tmp/rb-defer-default-after-2.txt`（mtime 15:09，1440）
  - `/tmp/rb-defer-default-after-3.txt`（mtime 15:10，1280）
  - `/tmp/rb-defer-default-after-4.txt`（mtime 15:11，最终 1440）
  - 四文件均存在，每个含 16 个 `RBFBScaled*` 键与 12 个
    `RBFB3Defer*`/`RBFBAmtrFlipPitch*` 键，采样点均在切换后稳态。
- **分析判读**：下文第 4/5 节的"判读"行，为基于上述两类来源的推断，不是新增测量。

> 注：快照文件本身**不含** IORegistry 的 UUID 字段，故"加载的是 3bnd-ja 构建"
> 依据用户 `AuxKC` 自述与 boot-args 无正 token，不来自快照文本。

## 4. 文件读数明细（独立复核）

### 4.1 四快照核心键

| 键 | after-1 (1600) | after-2 (1440) | after-3 (1280) | after-4 (1440) |
|---|---:|---:|---:|---:|
| `RBFBScaledActive` | Yes | Yes | No | Yes |
| `RBFBScaledActiveIdx` | 1 | 0 | 0 | 0 |
| `RBFBScaledWrites` | 2 | 3 | 3 | 4 |
| `RBFBScaledWriteOk` | 2 | 3 | 3 | 4 |
| `RBFBScaledRestores` | 0 | 0 | 1 | 1 |
| `RBFBScaledWhy` | 0 | 0 | 0 | 0 |
| `RBFBCapPlanHubpPitch` | 3199 | 2879 | 2879 | 2879 |
| `RBFBAmtrFlipPitch` | 3200 | 2880 | 2560 | 2880 |
| `RBFBAmtrFlipPitchExp` | 3200 | 2880 | 2560 | 2880 |
| `RBFBAmtrFlipPitchBad` | 0 | 0 | 1 | 0 |
| `RBFB3DeferArmed` | Yes | Yes | Yes | Yes |
| `RBFB3DeferPrepares` | 2 | 3 | 4 | 5 |
| `RBFB3DeferCommits` | 2 | 3 | 3 | 4 |
| `RBFB3DeferRestores` | 0 | 0 | 1 | 1 |
| `RBFB3DeferAborts` | 0 | 0 | 0 | 0 |
| `RBFB3DeferPending` | 0 | 0 | 0 | 0 |
| `RBFB3DeferWhy` | 0 | 0 | 0 | 0 |

（`RBFB3DeferSlot` 四快照均为 0；`RBFBScaledWriteArmed=Yes` 四快照一致。）

### 4.2 旁证键（模式计数）

| 键 | after-1 | after-2 | after-3 | after-4 |
|---|---:|---:|---:|---:|
| `RBFBModeLastAsked` | 201 | 200 | 100 | 200 |
| `RBFBSwitchAsked` | 201 | 200 | 100 | 200 |
| `RBFBModeSwitches` | 2 | 3 | 4 | 5 |
| `RBFBModeReqCalls` | 4 | 5 | 6 | 7 |

判读：`ModeLastAsked` 201/200/100 分别对应 1600/1440/1280（200=1440、201=1600，
见 3bnd-iz）；`ModeSwitches` 与 `ModeReqCalls` 每步 +1，与 4 次切换及 boot 首次
apply 吻合。

## 5. 默认开启核对（分析判读）

1. **无正 token**：用户 `nvram` 输出 `token removed`，正 token `-rbgpufb3defer`
   不在 boot-args。
2. **仍 Armed**：四快照 `RBFB3DeferArmed=Yes` 且 `RBFBScaledWriteArmed=Yes`，
   说明在**无正 token** 下 deferred B3 写路径确实激活——这是 3bnd-ja 将
   `-rbgpufb3defer` 提升为默认开启后的直接证据。
3. **boot 首次 apply 命中**：用户重启后首读 `Prepares=1`/`Commits=1`，四快照
   的 `Prepares`（2→3→4→5）与 `Commits`（2→3→3→4）以该 boot apply 为起点累计，
   差值正好覆盖 3 次 APPLY + 1 次 RESTORE。

结论：默认开启路径在本次实机验证成立（无正 token、Armed=Yes、boot apply 已计数）。

## 6. 四次切换的发布值与稳态核对（文件读数 + 判读）

| 步骤 | 目标 | 发布值（`RBFBScaledActive/ActiveIdx/Writes/WriteOk/Restores/Why`） | Cap/Flip/Exp/Bad | 判读 |
|---|---|---|---|---|
| after-1 | 1600 | Yes/1/2/2/0/0 | 3199/3200/3200/0 | APPLY；稳态 3200 一致 |
| after-2 | 1440 | Yes/0/3/3/0/0 | 2879/2880/2880/0 | APPLY；稳态 2880 一致 |
| after-3 | 1280 | No/0/3/3/1/0 | 2879/2560/2560/1 | RESTORE；原生 1280 走恢复路径 |
| after-4 | 1440 | Yes/0/4/4/1/0 | 2879/2880/2880/0 | APPLY；稳态 2880 一致 |

- **`RBFBScaledWrites` 只随 APPLY 增加**：2→3（after-2 1440 APPLY）→3（after-3 1280
  RESTORE 不增 writes）→4（after-4 1440 APPLY）。RESTORE 只让 `ScaledRestores`
  0→0→1→1。`WriteOk` 始终等于 `Writes`，`ScaledWhy=0`。
- **原生 1280 的 `RBFBCapPlanHubpPitch=2879` 属预期**：该键记录最近一次 APPLY 的
  cap 计划 pitch；1280 走 RESTORE 不重新 APPLY，故保留上次 APPLY（1440）的 2879。
- **1280 `RBFBAmtrFlipPitchBad=1` 属已知过渡计数**：原生 1280 切换时 restore 过渡
  路径一次性计 1 次 mismatch；切回 1440（after-4）归零为 `Bad=0`。对照 3bnd-ix/
  3bnd-iz 的同一读数，不是回归。
- **defer 计数器**：`Prepares` 2→3→4→5、`Commits` 2→3→3→4、`Restores` 0→0→1→1，
  `Aborts`/`Pending`/`Why` 全程 0。与 4 次切换（3 APPLY + 1 RESTORE）加 boot apply
  精确对账。

## 7. 实机/用户验证结论

- **已验证（本次）**：默认开启（boot-args 无正 token）下 deferred B3 write 处于
  Armed，boot 首次 1440 apply 已计入；4 次切换（1440↔1600、1440↔1280）发布值及
  稳态 pitch 一致，计数器无异常，用户目视无花屏。
- **未覆盖（保留边界）**：
  - 睡眠/唤醒（快照无 wake 事件）。
  - 无 flip / pending 停滞场景（快照均有 `RBFBAmtrFlipPitchSets>0`）。
  - 长时运行（窗口约 3 分钟，仅切换后稳态采样）。
  - 逐帧/录屏的客观视觉证据（当前仅用户目视）。
  - 快照不含 UUID/直接 CG 分辨率读数，"加载 3bnd-ja 构建"与"模式值"依赖用户
    自述与 `ModeLastAsked`/`RBFBScaledId*` 推断。

## 8. 风险与遗留

- 默认开启已可确认，但上述未覆盖项仍需在后续阶段（如睡眠唤醒、长时稳定）补测，
  不应据本次短窗口结果外推到全部场景。
- 回滚路径：boot-args 加 `-rbgpunofb3defer`（或 `-rbgpustock`）即可关闭默认 deferred
  路径，无需改代码。
- 需总指挥决定：是否接受本次默认开启实机验证并据此关闭 3bnd-ja 的"待用户复测"项。

## 9. 子代理结论

- 是否达成阶段目标：是（只读分析完成，报告与 JOURNAL 已落盘，JOURNAL 已提交）。
- 是否可进入下一阶段：默认开启实机验证成立，可关闭 3bnd-ja 复测待办；睡眠唤醒/
  长时等未覆盖项建议作为独立后续任务保留。
- 子代理签名/日期：subagent (3bnd-jb), 2026-12-29
