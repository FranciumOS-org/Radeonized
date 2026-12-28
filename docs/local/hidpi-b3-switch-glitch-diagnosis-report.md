# 子代理执行报告 — 切换分辨率瞬态花屏诊断（3bnd-ip）

## 1. 任务与阶段

- 阶段：3bnd-ip（阶段 3 B3 切换分辨率瞬态花屏诊断）
- 基线提交：`d67b9b2`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/README.md`、
  `docs/local/hidpi-b3-actual-pitch-success-report.md`、
  `docs/local/hidpi-b3-1440-default-runtime-report.md`
- 目标：静态梳理一次模式切换从 WindowServer/CoreDisplay 请求到首帧 flip
  的调用链，判断现有诊断是否足以解释“点击切换后短暂花屏、随后成功”；
  必要时仅添加只读、低风险诊断，并给出用户实机采集步骤。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 新增 `rb_b3_switch_record` 及 begin/end/delta 纯逻辑；只读快照结构 | 否 |
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增 `switchRec`、`switchSeq` 及 `b3SwitchBegin/End` 声明 | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | `setDisplayMode()` 各返回路径调用 `b3SwitchBegin/End`，返回值与原有路径不变 | 否（仅记录） |
| `src/fbkext/RBAMDFramebufferB3.cpp` | 实现切换记录；`b3Reset` 清零；`b3Publish` 发布 `RBFBSnapHubpPitch` | 否（仅读 OTG 帧计数） |
| `src/fbkext/RBAMDFramebufferVBL.cpp` | 在既有周期发布块中发布 `RBFBSwitch*` 键 | 否 |
| `tools/hosttest/b3_test.c` | 新增切换记录纯逻辑 hosttest 与断点保护 | 否 |

未改动 `docs/local/README.md`；未新增任何硬件写；未改动 1440 的
`bytesPerRow=11776` + HUBP pitch=2879 合同或 1600 路径；未提交
`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 实现说明

### 3.1 一次模式切换的静态调用链

1. **WindowServer/CoreDisplay 查询阶段**
   - `getPixelInformation()`（`src/fbkext/RBAMDFramebuffer.cpp:2153`）
     对 B3 缩放档返回 `bytesPerRow = rb_dscl_aligned_bytes_per_row(scaled_w)`
     （1440 档 11776、1600 档 12800），同时 `activeWidth/activeHeight` 仍为
     缩放 backing 尺寸（2880x1800 / 3200x2000）。
   - `validateDetailedTiming()`（`src/fbkext/RBAMDFramebuffer.cpp:2045`）
     只做 B2/B3 预检与诊断发布，不安装模式、不写寄存器；B3 路径仍通过
     `rb_b3_slot_validate` 校验 V2 timing。
2. **模式请求阶段**
   - `setDisplayMode(displayMode, depth)`（`src/fbkext/RBAMDFramebuffer.cpp:2196`）
     先 `modeReqCalls++`，随后按 `scaledIndexOf()` 分流：
     - 目标为缩放档且当前已在另一缩放档：先 `b3RestoreNative()`
       （`src/fbkext/RBAMDFramebuffer.cpp:2224`），再 `b3ApplySlot()`
       （`src/fbkext/RBAMDFramebuffer.cpp:2228`）。
     - 目标为原生档（1280x800）：若 `scaledActive` 为真，先
       `b3RestoreNative()`（`src/fbkext/RBAMDFramebuffer.cpp:2240`）。
3. **B3 恢复原生路径**（`src/fbkext/RBAMDFramebufferB3.cpp:518`）
   - 使用 `scaledSnap` 快照写回 HUBP0 viewport/pitch 与 DPP0 DSCL 寄存器，
     获取 OTG master update lock、写入、`rb_otg_lock_program_done`、解锁、
     `b3WaitFrames` 等待帧计数、读回校验。重试最多 2 次。
4. **B3 应用缩放档路径**（`src/fbkext/RBAMDFramebufferB3.cpp:323`）
   - 读取快照、`rb_b3_slot_plan_ok` 重建 plan、预检
     `rb_b3_preflight_why`（含 `rb_b3_flip_safe` 检查 FLIP_CTL 的
     FLIP_TYPE/TRIPLE_BUFFER/pending 位，`src/fbkext/RBAMDFramebufferB3.cpp:381`）。
   - 拿到 OTG master update lock（`b3Acquire`，`src/fbkext/RBAMDFramebufferB3.cpp:405`），
     然后按 Linux v6.6 `dpp1_dscl_set_scaler_manual_scale` 顺序写：
     HUBP0 pitch（`src/fbkext/RBAMDFramebufferB3.cpp:423`）→ 1440 专用
     ADDR_CONFIG 0x21002（`:427`）→ viewport → DPP0 DSCL control/recout/
     mpc/SCL_MODE/ratios/coef → SCL_MODE 第二字。
   - `rb_otg_lock_program_done`、`b3Release` 解锁（`:458`、`:469`），
     `b3WaitFrames` 等待帧计数（`:481`），读回校验（`:485`）；失败则回滚
     `b3RestoreNative()`。成功时置 `scaledActive` 并记录 `amtrSetsAtApply`
     （`:504`）。
5. **首帧 flip**
   - `setAttribute('amtr')`（`src/fbkext/RBAMDFramebuffer.cpp:2702`）
     在每次事务到来时递增 `amtrSets`，并只读检查 `_AMD_PIPE_FLIP+0x14` 的
     flip pitch；`scaledActive` 时期望值为当前 slot 的 `scaled_w`。
   - `RBFBAmtrSetsSinceApply` 只统计 apply 完成之后的 amtr 事务数。

### 3.2 当前是否存在 blanking / vblank 等待 / fade / atomic update / 中途扫描窗口

静态事实（非实机观测）：

- **没有 blanking/unblanking**：`b3ApplySlot`/`b3RestoreNative` 不写 OTG/DPP
  enable 或 blank 控制，只写 HUBP pitch/viewport 与 DPP DSCL 序列。
- **没有写前等待 vblank**：写入前只有 `rb_b3_flip_safe` 的“当前无
  pending flip”检查；锁请求在 `rb_otg_lock.h` 里最多轮询 10 次（1 µs 间隔），
  之后立即写寄存器；`b3WaitFrames` 是在解锁之后等待帧计数，而不是写前
  对齐到 vblank。
- **没有 fade**。也没有通用的 atomic surface flip commit；唯一的同步手段是
  OTG master update lock（`rb_otg_lock.h`，`RB_OTG_LOCK_FRAME_WAIT=2` 帧）。
  HUBP/DSCL 字段是否全部受同一把 master lock 延迟、以及 HUBP pitch 是否在
  锁内原子生效，静态代码无法证明，需要用户实机采集判断。
- **明确存在两个中途窗口**：
  1. `b3RestoreNative()` 与 `b3ApplySlot()` 是两次独立锁/解锁循环：
     缩放档→另一缩放档时，屏幕可能先以“原生 pitch/viewport”扫描旧的缩放
     front buffer，随后才切换到新档；
  2. `b3ApplySlot()` 成功后返回，到 WindowServer 送来新档第一帧 flip 之间，
     HUBP 已经是新档 pitch/viewport，而当前扫描面仍是上一档 surface
     （`RBFBScaledWrites`/`RBFBCap*` 只记录最终状态，捕捉不到这几帧）。
- 预检只要检测到 pending flip 就拒绝 apply（`RB_B3_E_UNSAFE_FLIP`），因此
  切换过程是否与翻页并发，取决于 WindowServer 时序；这也是本次新增只读
  切换记录的观测点。

### 3.3 现有诊断是否足够

现有诊断（`RBFBModeReqCalls/LastAsked/LastRet`、`RBFBScaledActiveIdx`、
`RBFBAmtrFlipPitch*`、`RBFBAmtrSetsSinceApply`、`RBFBCapPlanHubpPitch`、
`RBFBScaledWrites/WriteOk`、last apply capture）能回答**切换后的稳态**是否
正确，但都只保留最终值或累计值，缺少“本次模式请求期间”的瞬时视图：

- 无法在单次 ioreg 快照中区分“apply 期间已有 flip 到来”与“apply 完成后
  flip 才恢复”；
- 无法判断本次切换是否经历了“先 restore 再 apply”的中间态，以及 apply
  相对本档前一次 flip 的顺序；
- `RBFBCap*` 只在缩放 apply 时更新，不记录原生 restore 或 `setDisplayMode`
  返回；
- VBL 发布是周期性的（沿用既有节流），瞬时 1-2 帧窗口无法靠手工轮询
  ioreg 捕捉。

因此新增**只读** `rb_b3_switch_record`：记录最近一次 `setDisplayMode()`
请求的序号、请求模式、返回码、切换前后 active slot、切换前后 amtr flip
计数、scaled apply 次数、restore 次数、OTG 帧计数，并派生 flip/frame
delta。它只在内存中读计数并通过既有周期 setProperty 发布，不新增硬件写。

### 3.4 新增/修改的 API、诊断键

- `src/common/rb_b3.h`：`struct rb_b3_switch_record`、
  `RB_B3_SWITCH_NO_ACTIVE`、`RB_B3_SWITCH_RET_PENDING`、
  `rb_b3_switch_record_begin/end`、`rb_b3_switch_flip_delta`、
  `rb_b3_switch_frame_delta`。
- 新发布键（VBL 周期块，`RBAMDFramebufferVBL.cpp`）：
  `RBFBSwitchSeq`、`RBFBSwitchAsked`、`RBFBSwitchRet`、
  `RBFBSwitchActiveBefore`、`RBFBSwitchActiveAfter`、
  `RBFBSwitchFlipsBefore/After/Delta`、
  `RBFBSwitchWritesBefore/After`、`RBFBSwitchRestoresBefore/After`、
  `RBFBSwitchFramesBefore/After/Delta`。
- `RBFBSnapHubpPitch`（`RBAMDFramebufferB3.cpp`，来自 `scaledSnap.hubp_pitch`，
  即预检快照里的 HUBP pitch）。
- 默认 token、`bytesPerRow`、HUBP pitch、1440/1600 既有写集均未改动。

### 3.5 明确未做什么

- 未添加 blanking、vblank 同步、fade、DSCL_UPDATE 或任何新的 HUBP/DPP/OTG
  写操作；
- 未改变 `setDisplayMode` 的返回值、拒绝码或模式表；
- 未使用 `IOLog` 作为新增诊断；沿用 `setProperty` + ioreg 周期发布；
- 未修改 `docs/local/README.md`；未安装/加载 kext、未改 boot-args、未重启。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过（`hosttest: all passed`） |
| break-it | 将 `rb_b3_switch_flip_delta()` 的返回值临时改为 `0` | 出现真实 FAIL：`FAIL b3:626: rb_b3_switch_flip_delta(&r) == 3u`，`hosttest: 1 FAILED`；恢复后 `make hosttest` 全部通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `37015963-3C27-372D-8B27-4EA3D75AF079`（x86_64） |
| 静态合同核对 | 源码检查 | 1440 仍写 pitch=2879（`rb_dscl_words_build` 未改）、`bytesPerRow=11776` 仍由 `getPixelInformation` 未改；1600 路径未改 |

## 5. 实机/用户验证

- **当前没有用户实机观测数据**：本报告只包含构建/静态证据；以下为待用户
  执行的采集步骤，不预填任何读数。

### 5.1 安装与基础确认（仅用户执行）

1. 确认本机工作分支构建产物 UUID 等于
   `37015963-3C27-372D-8B27-4EA3D75AF079`：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
2. 用户执行安装并重启：
   ```sh
   sudo tools/fbinstall.sh
   ```
   重启后确认运行中的 AuxKC 内的 UUID 与上面一致：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   ```
3. 确认四个 B3 boot token 仍在（`-rbgpufbtiming -rbgpufbscaledtiming
   -rbgpufbscaler -rbgpufbscaledwrite`），并确认这是本次重启（`rbgpu-boot`
   增加，按规则 8/33 先确认 boot 再读数）。

### 5.2 切换采集步骤

在每个切换前、切换瞬间和等待 10 秒后分别采集：

```sh
# 切换前基线（保存完整快照）
ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-before.txt

# 在系统设置里点击目标分辨率后，立刻采集日志窗口（zsh 的 log 是内建，必须写全路径）
/usr/bin/log show --last 15s --style compact \
  --predicate 'process == "kernel" OR process == "WindowServer"' \
  > /tmp/rb-switch-instant.log

# 等待 10 秒后再次采集
sleep 10
ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-after-10s.txt
/usr/bin/log show --last 15s --style compact \
  --predicate 'process == "kernel" OR process == "WindowServer"' \
  > /tmp/rb-switch-after-10s.log
```

只读判读键：

```sh
grep -E 'RBFB(Switch|Scaled|Amtr|Mode|Cap|Snap|Hubp)' /tmp/rb-after-10s.txt
```

建议依次做以下切换并在每次切换后重复采集：

1. 1440x900 → 1600x1000
2. 1600x1000 → 1440x900
3. 1440x900 → 1280x800（原生）
4. 1280x800 → 1440x900
5. 1440x900 → 1600x1000（重复一次，确认可重复）

### 5.3 预期/判读表（缺省值不得臆造为结果）

| 键/条件 | 稳定状态预期 | 判读 |
|---|---|---|
| `RBFBSwitchSeq` | 每次 `setDisplayMode` 请求 +1 | 与用户点击次数及日志中 `setDisplayMode` 对应，用于定位最后一次切换 |
| `RBFBSwitchAsked` | 缩放档应为 200（1440）或 201（1600）；原生档为原生模式号（`kModeIDBase=100` 起） | 确认 WindowServer 请求的形状 |
| `RBFBSwitchRet` | 0 = `kIOReturnSuccess`；非 0 = 拒绝/失败 | 非 0 时回看 `RBFBScaledWhy`、`RBFBCapWhy` |
| `RBFBSwitchActiveBefore/After` | 1440 为 0、1600 为 1；原生为 `0xffffffff`（NO_ACTIVE） | 确认切换前后 slot；`0` 不能当作“无 active” |
| `RBFBSwitchWritesAfter - Before` | 缩放↔缩放/原生→缩放应为 1；原生↔原生为 0 | 1 表示本次请求调用了一次 `b3ApplySlot` |
| `RBFBSwitchRestoresAfter - Before` | 缩放→另一缩放或缩放→原生应 >=1；原生→缩放若无 restore 则为 0 | 1 以上表示经历了 `b3RestoreNative` 中间态 |
| `RBFBSwitchFlipsDelta` | >0 表示 apply/restore 期间已有 `amtr` flip 到来 | >0 支持“切换期间已有翻页并发”的窗口；0 则支持“apply 完成到首帧 flip 之间扫描旧面”的窗口 |
| `RBFBSwitchFramesDelta` | 非 0 表示本次 `setDisplayMode` 跨越的 OTG 帧数；按 24-bit 回绕解释 | 数值越大，WindowServer 在模式请求中被阻塞的帧数越多 |
| `RBFBSnapHubpPitch` | apply 前快照的 HUBP pitch（原生估算为 2559，需以实机为准） | 展示 restore/预检时被恢复的中间 pitch |
| `RBFBCapPlanHubpPitch` | 1440 应为 2879，1600 应为 3199（来自既有合同） | 应等于本档实际 flip 面 pitch - 1 |
| `RBFBAmtrFlipPitch` / `RBFBAmtrFlipPitchExp` | 1440：2880 / 2880；1600：3200 / 3200（既有合同） | 10 秒后两者应一致；`FlipPitchBad` 应为 0 |
| `RBFBAmtrSetsSinceApply` | 10 秒后 >0 | 说明切换完成后有新档 flip 持续推进 |
| `RBFBScaledWriteOk` / `RBFBReadbackOk` | 有成功 apply 后应 >=1 | 0 表示本次切换未成功写入/读回 |
| `/usr/bin/log` 窗口 | 观察 `setDisplayMode` / `RBAMDFramebuffer:` 行与时间戳 | 与 `RBFBSwitchSeq`、用户点击时间对齐；不要把缺失行当作 0 帧 |

### 5.4 失败回滚

- 若重启后无法进入桌面或显示异常：不要 `kmutil unload` framebuffer（会
  panic，规则 2sq）；由用户重新执行 `sudo tools/fbinstall.sh` 从构建产物
  重装，或使用其 `live.bak` 备份恢复原 AuxKC 集合后重启。
- 若需要停用功能：保持/恢复既有 `-rbgpu-fb` 的关闭开关即可回到固件
  framebuffer；不要改 boot-args 由助手，必须由用户执行。
- 本次改动没有新写寄存器，理论回滚风险仅限诊断字段；旧构建 UUID
  `512E6678-CEB5-3DD4-AB6A-72BA7381530B` 为当前已知可用基线。

## 6. 风险与遗留

- 未闭合问题（需要用户实机数据判定）：
  1. 切换瞬间花屏是否由 `RBFBSwitchFlipsDelta>0`（切换期间已有 flip）导致，
     还是 `RBFBSwitchFlipsDelta=0` 但 `FramesDelta>0`（新 pitch 已生效、
     首帧新 surface 尚未到来）导致；
  2. `b3RestoreNative()` + `b3ApplySlot()` 两次锁循环是否可合并/改为等待
     显式 vblank；
  3. HUBP pitch/viewport 与 DPP DSCL 是否真正被 OTG master update lock
     原子提交，需结合日志与帧计数判断。
- 需要总指挥决定的事项：
  1. 是否批准让用户安装本构建（UUID `37015963-3C27-372D-8B27-4EA3D75AF079`）
     并按 5.2 步骤采集；
  2. 采集后是否进入下一步（例如把 restore+apply 合并为单次锁周期，或增加
     写前 vblank 同步——这些会涉及硬件时序改动，需单独评审）；
  3. 是否将 `RBFBSwitch*` 诊断键作为长期保留键。
- 回滚路径：见 5.4；本次无需回滚源码即可通过重装旧 UUID 构建恢复运行状态。

## 7. 子代理结论

- 是否达成阶段目标：是。完成静态调用链梳理，判断现有稳态诊断不足以捕获
  瞬时切换窗口，新增最小只读切换记录，hosttest/break-it/fbkext 构建均完成。
- 是否可进入下一阶段：取决于总指挥审阅及用户实机采集结果；在拿到
  `RBFBSwitch*` 与 `/usr/bin/log` 的实机读数前，不对花屏机制下定论。
- 子代理签名/日期：Particle-1（子代理），2026-12-28
