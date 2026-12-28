# 子代理执行报告 — 开机锁屏先 1280x800 后切 1440x900 诊断（3bnd-ir）

## 1. 任务与阶段

- 阶段：3bnd-ir（阶段 3：开机锁屏先以 1280x800 花屏一下、再切到默认 B3 1440x900 的静态诊断 + 最小只读诊断）
- 基线提交：`be0413b`
- 分支：`wujie14-680m`
- 对应方案/现状文档：`docs/local/README.md`（只读，未修改）、
  `docs/local/hidpi-b3-switch-glitch-diagnosis-report.md`、
  `docs/local/hidpi-b3-shutdown-native-diagnosis-report.md`
- 目标：梳理固件/fb 初次点亮 → 锁屏 native 模式 → WindowServer/CoreDisplay
  首次 `setDisplayMode` → `b3ApplySlot` → 首帧 flip 的启动时序；评估现有
  只读诊断是否足以回答“锁屏前是否发生 `setDisplayMode(200)`、首次切换的
  `ActiveBefore`/`FlipsDelta`/`FramesDelta`”；必要时仅增加最小只读诊断，
  并给出用户实机采集、判读与回滚步骤。本阶段不修改 1440 合同、1600 路径
  或任何硬件寄存器写集。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 新增 `struct rb_b3_first_switch` 与 `rb_b3_switch_keep_first_scaled()`：只保存第一个 B3 缩放模式请求的只读快照 | 否（纯逻辑） |
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增 `firstScaledSwitch` 字段 | 否 |
| `src/fbkext/RBAMDFramebufferB3.cpp` | `b3Reset()` 清零第一次快照；`b3SwitchEnd()` 在每条 `setDisplayMode` 结束时尝试保存首个缩放请求 | 否（仅内存；OTG 帧计数仍为既有只读） |
| `src/fbkext/RBAMDFramebufferVBL.cpp` | 在既有 VBL 周期块发布 `RBFBFirstScaled*` 键 | 否（仅 `setProperty` 只读键） |
| `tools/hosttest/b3_test.c` | 新增首个缩放请求快照的 hosttest 断言 | 否 |
| `docs/JOURNAL.md` | 追加 `## 3bnd-ir (2026-12-28)` 记录 | 否 |
| `docs/local/hidpi-b3-boot-lockscreen-native-diagnosis-report.md` | 本报告（按任务要求**不提交**） | 否 |

明确未改动：`getPixelInformation()` 的 1440 `bytesPerRow=11776` 合同、
`rb_dscl_words_build()` 的 1440 HUBP pitch=2879 / 1600 pitch=3199 合同、
`b3ApplySlot()` / `b3RestoreNative()` 的硬件写序列、模式表、boot-arg 默认值、
`docs/local/README.md`；未提交 `tools/modeset.m`、`.vscode/`、
`tools/re/__pycache__/`。

## 3. 实现说明

### 3.1 启动/锁屏到 1440 的静态时序链（源码事实，非实机实测）

1. **固件/GOP 初次点亮（kext 启动前）**：面板由固件以原生 2560x1600 backing
   点亮；`geoW/geoH/geoRow` 来自启动时读取的原生栅格，`getInformationForDisplayMode()`
   在 native 模式下 nominal 为 `geoW x geoH`（2560x1600），配合 opt-in
   `-rbgpufbhidpi` 由 CoreDisplay 派生为 1280x800 逻辑 HiDPI。deferred
   诊断中“1280x800”对应的是 native 逻辑尺寸，不是 B3 缩放档。
2. **`RBAMDFramebuffer::start()` 初始化（`src/fbkext/RBAMDFramebuffer.cpp:538`）**：
   - `hubpSetup()`（`:1143`）缓存原生 HUBP 状态；`modeReset()`（`:1145`）、
     `b3Reset()`（`:1146`）把 `scaledActive=false`、`scaledActiveSlot=0`
     （`RBAMDFramebufferB3.cpp:101-102`），并把 `RBFBScaledActiveIdx=0` 写入
     注册表；然后 `blSetup()`（`:1150`）建立 BAR5 映射，`modeSetup()`（`:1178`）
     初始化 native 模式表（`modeCur=kModeIDFast=100`，`modeArmed=true`）。
   - `b3Preinstall()` 在 `IOFramebuffer::start()` **之前**调用
     （`RBAMDFramebuffer.cpp:1348`，superclass start 在 `:1471`）。它检查
     `scaledWriteArmed/scaledTimingArmed/timingReady/scalerPublished`，按
     `rb_b3_tier_at(1, i)` 建立缩放槽位（tier0=2880x1800 即 1440x900、
     tier1=3200x2000 即 1600x1000，其余被拒绝），并立即通过 `b3Publish()`
     写入 `RBFBPreinstallDone/RBFBPreinstallWhy/RBFBPreinstallTiers/
     RBFBPreinstallWhy0..3`。该步只读寄存器、只在内存建表，不写硬件。
3. **WindowServer/CoreDisplay 初始化时驱动的回答**：
   - `getStartupDisplayMode()`（`RBAMDFramebuffer.cpp:2276`）固定返回
     `kModeIDFast=100`；`setStartupDisplayMode()`（`:2293`）接受但不持久化，
     注释明确“there is nowhere to persist it”。因此**每次启动都从 native
     100 开始**，1440 必须由运行时的 `setDisplayMode(200)` 进入。
   - `getCurrentDisplayMode()`（`:2183-2194`）返回
     `scaledActive ? rb_b3_mode_id(scaledActiveSlot) : (modeArmed ? modeCur : 100)`。
     启动时 `scaledActive=false`、`modeCur=100`，所以返回 **100**（native
     1280x800 逻辑 / 2560x1600 backing），不是 200。
   - `getDisplayModes()`（`:1915-1928`）在 B3 boot tokens 下（未启用
     `-rbgpufbmodes` 时 base=1）返回 `[100, 200, 201]`；`getPixelInformation()`
     （`:2153-2181`）对 1440 槽返回 aligned `bytesPerRow=11776`、active
     2880x1800。
   - 因此，**“锁屏先显示 native”静态上是预期路径**（`getStartupDisplayMode`
     与 `getCurrentDisplayMode` 都是 100），而“切到 1440”依赖 WindowServer /
     CoreDisplay 随后发出 `setDisplayMode(200)`；静态只能确认驱动侧两条
     入口，无法仅从驱动判断 CoreDisplay 的首次请求是先 100 再 200 还是
     直接 200，需用户日志与新增快照佐证。
4. **首次缩放的 `setDisplayMode` 路径**（`RBAMDFramebuffer.cpp:2196`）：
   - 每次调用先 `modeReqCalls++` 并 `b3SwitchBegin(displayMode)`（`:2201`），
     无论后续是否拒绝都会 `b3SwitchEnd(ret)`。
   - 目标 `200` 时 `scaledIndexOf()` 命中；启动时 `scaledActive=false`，
     跳过 `:2224` 的 `b3RestoreNative()`，直接进入 `b3ApplySlot(0)`（`:2228`）。
   - 若首次请求是 native 100 且 `modeCur==100`，走 `:2253-2261` 的
     `modeApplies++` 无操作成功路径；它同样占用一个 `SwitchSeq`。
5. **`b3ApplySlot(0)` 的写路径与瞬时窗口**（`RBAMDFramebufferB3.cpp:325`）：
   - 先建立 `rb_dscl_words`、读取快照、预检（含 `rb_b3_flip_safe` 对 HUBP
     FLIP_CTL 检查），然后在 OTG master update lock 内写 HUBP0 pitch/
     ADDR_CONFIG/viewport 与 DPP0 DSCL 全序列（`:423-458`），解锁后
     `b3WaitFrames()` 等 2 帧并读回校验（`:481-497`），成功置
     `scaledActive=true; scaledActiveSlot=0`（`:501-504`）。
   - **没有 blanking/unblanking、没有写前 vblank 等待、没有 fade**。因此，
     静态上存在两个可能显示错配的窗口：
     1. `b3ApplySlot()` 执行期间，OTG 仍在扫描 native surface，而 HUBP/DPP
        已切到缩放参数（且 OTG master lock 是否让这些字段在帧边界原子提交
        只能由硬件验证）；
     2. `b3ApplySlot()` 返回成功后、WindowServer 送来第一帧 2880x1800
        `amtr` flip 之前，HUBP 已是缩放 pitch/viewport，扫描面仍是旧 native
        surface。
   - `b3RestoreNative()`（`:520`）不是首次 native→1440 的必经路径；它只出现
     在 `scaledActive` 为真时（或失败回滚 `:464/474/493`）。
6. **首帧 flip 与首帧之后的观测点**：`setDisplayMode` 返回前记录
   `RBFBSwitch*`（`b3SwitchEnd`）；返回后 WindowServer 才会提交新档翻转
   （`setAttribute('amtr')`，见 `RBAMDFramebuffer.cpp:2702+`）。现有
   `RBFBAmtrFlipPitch*` / `RBFBAmtrSetsSinceApply` 只在 flip 路径更新，能
   反映稳态是否进入 1440，不能单独区分上述两个窗口。

### 3.2 为什么“先 native 锁屏”不是异常本身

- 驱动不保存上次缩放档：`setStartupDisplayMode()` 不持久化，启动模式固定
  为 100；`getCurrentDisplayMode()` 启动时也是 100。因此启动早期锁屏以
  1280x800 逻辑 native 显示是当前代码的**静态预期行为**。
- “花屏一下”更可能发生在随后执行 `setDisplayMode(200)` → `b3ApplySlot(0)`
  的写/首帧窗口，或发生在 WindowServer 尚未把首帧 1440 surface 送入前的
  扫描错配窗口；这需要用户日志与 `RBFBFirstScaled*`/`RBFBSwitch*` 读数来
  确认。本报告不把该推测写成实测。
- 另有独立的 **DMCUB 启动横向亮线**候选：`docs/local/3bnd-hn-dmub-boot-line-proposal.md`
  记录 Apple logo/进度条阶段约 1 秒出现一条横向亮线，原因是 9 MiB 的
  DMCUB 区域仍落在 2560x1600 启动画面内，属既有 cosmetic 问题，与分辨率
  切换无关。若用户看到的是单条横线而非整屏/整窗花屏，应归入该候选而不是
  本次 resolution-switch 链。

### 3.3 现有只读诊断的能力评估

| 诊断键 | 发布位置/时机 | 能否回答锁屏前首次切换 |
|---|---|---|
| `RBFBPreinstallDone/Why/Tiers/Why0..3` | `b3Preinstall()`（`RBAMDFramebufferB3.cpp:260`，start 内、WindowServer 前）立即 `b3Publish()` | 能确认启动时已建 1440/1600 槽位（如 `Tiers=4`、`Why0/1=0`、`Why2/3=4`），**不能**证明后来执行过 apply；槽位存在不等于已切换 |
| `RBFBScaledActive/ActiveIdx/Writes/WriteOk/ReadbackOk/Restores/Rollbacks/Why` | apply/restore/preinstall 内立即 `b3Publish()`（`B3.cpp:132-163`） | 能看当前/累计状态，但不能恢复首次 apply 的瞬时 before/after；`ActiveIdx` 初始值就是 0（tier0=1440），必须与 `RBFBScaledActive` 成对读，不能把 `ActiveIdx=0` 当作 1440 已激活 |
| `RBFBModeReqCalls/LastAsked/LastRet/ModeCur` | 只在 VBL 周期块发布（`VBL.cpp:797-803`）；`deliverVBL` 首帧发布一次、之后每 288 vblank 一次（`VBL.cpp:1339-1349`） | 只保留最近一次请求/累计计数；若启动后又发生任何 `setDisplayMode`，无法还原首次请求 |
| `RBFBSwitchSeq/Asked/Ret/ActiveBefore/After/FlipsBefore/After/Delta/Writes.../Frames...` | 记录在 `b3SwitchBegin/End`（`B3.cpp:239-257`），只在 VBL 周期块发布（`VBL.cpp:804-819`） | 只保留**最近一次** `setDisplayMode` 记录；每条新请求都会覆盖。首次 `setDisplayMode(200)` 的 `ActiveBefore=NO_ACTIVE`、`FlipsDelta`、`FramesDelta` 在后续请求（唤醒/重配置/用户切换等）后可能丢失；且 288 vblank ≈ 2 s 的周期可能晚于后续请求 |
| `RBFBAmtrFlipPitch/PitchExp/PitchBad/SetsSinceApply` | `amtr` 路径与 apply 内 | 能验证稳态 1440 flip pitch=2880/Bad=0，不能给出首次 apply 的帧窗口 |
| `RBFBSnapHubpPitch` / `RBFBCapPlanHubpPitch` | `b3Publish`/apply 快照 | 能验证 apply 前原生快照 pitch 和 1440 plan pitch 2879，不能定位首帧窗口 |

结论：**现有诊断不足以可靠回答**“锁屏前是否有 `setDisplayMode(200)`、首次
`SwitchSeq`、首次 `ActiveBefore` 是否 `NO_ACTIVE`、首次 apply 的
`FlipsDelta/FramesDelta`”。因此新增一个只在内存中保留的“首次缩放请求”快照；
不新增硬件写，不改变 `setDisplayMode` 返回码与任何时序。

### 3.4 新增最小只读诊断

- `src/common/rb_b3.h:262-284`：`struct rb_b3_first_switch { uint32_t valid;
  struct rb_b3_switch_record rec; }` 与
  `rb_b3_switch_keep_first_scaled()`：只有 `asked` 落在
  `RB_B3_MODE_ID_BASE..RB_B3_MODE_ID_BASE+RB_B3_MAX_MODES-1`（200..203）且尚未
  保存时才复制记录；后续缩放请求不覆盖。
- `RBAMDFramebufferB3.cpp:250-258`：`b3SwitchEnd()` 在写完最新 `switchRec`
  后调用上述纯函数；`b3Reset()`（`:108`）清空快照。
- `RBAMDFramebufferVBL.cpp:822-853`：在既有周期发布块中发布：
  `RBFBFirstScaledValid`、`RBFBFirstScaledSeq`、`RBFBFirstScaledAsked`、
  `RBFBFirstScaledRet`、`RBFBFirstScaledActiveBefore`、
  `RBFBFirstScaledActiveAfter`、`RBFBFirstScaledFlipsBefore/After/Delta`、
  `RBFBFirstScaledWritesBefore/After`、
  `RBFBFirstScaledRestoresBefore/After`、
  `RBFBFirstScaledFramesBefore/After/Delta`。
- 语义：`FirstScaledSeq` 大于 1 表示在首次缩放请求之前至少发生过一次
  `setDisplayMode`（例如 native 100 的 no-op 请求）；`ActiveBefore=0xffffffff`
  表示此前没有任何 B3 缩放档 active；`FlipsBefore>0` 表示之前已有 `amtr`
  flip（例如 native 锁屏已经呈现过帧）；`FlipsDelta/FramesDelta` 是首次
  缩放请求内部的 flip 增量与 OTG 帧增量。
- 明确未做：未增加任何寄存器写；OTG 帧计数仍只有既有 `b3FrameCount()` 的
  只读读取；未改 `b3ApplySlot` / `b3RestoreNative` 写集；未改 1440
  `bytesPerRow=11776` + HUBP pitch=2879 合同；未改 1600 路径；未新增
  `IOLog`、NVRAM 或落盘写。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过：`hosttest: all passed` |
| break-it | 临时移除 `rb_b3_switch_keep_first_scaled()` 的 `f->valid` 保护，使后续缩放请求覆盖首次记录；运行 `make hosttest` | 真实失败：`FAIL b3:674: f.rec.seq == 2u && f.rec.asked == 200u`、`FAIL b3:675: f.rec.flips_before == 42u`、`FAIL b3:678: f.rec.seq == 2u`，`hosttest: 3 FAILED`（exit 2）；恢复后 `make hosttest` 再次 `hosttest: all passed`（exit 0） |
| fbkext 构建 | `make fbkext` + `dwarfdump --uuid` | 构建成功；UUID `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`（x86_64） |
| 静态合同核对 | 源码检查 | 1440 `bytesPerRow=11776`、HUBP pitch=2879、1600 pitch=3199 均未改动；新增代码仅内存/只读属性 |

## 5. 实机/用户验证

- **未采集**：截至本报告，用户没有提供本次 3bnd-ir 构建的任何启动/锁屏
  ioreg 或日志读数；以下全是待用户执行的采集步骤与判读规则，不预填结果。
- 既有 1440 稳态合同（回归对照，不得破坏）：`RBFBScaledActive=Yes`、
  `RBFBScaledActiveIdx=0`、`RBFBCapPlanHubpPitch=2879`、
  `RBFBAmtrFlipPitch=2880`、`RBFBAmtrFlipPitchExp=2880`、
  `RBFBAmtrFlipPitchBad=0`、`RBFBAmtrSetsSinceApply>0`、
  `RBFBScaledWriteOk=1`、`RBFBReadbackOk=1`。

### 5.1 安装与 boot 确认（仅用户执行）

1. 确认构建产物 UUID：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
   应为 `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`。由用户执行安装并重启：
   ```sh
   sudo tools/fbinstall.sh
   ```
2. 重启后先确认 AuxKC 内 UUID 与 boot 号（规则 8/33，先确认 boot 再读数）：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   nvram -p | grep -E 'rbgpu-boot|rbgpu-fb'
   sysctl -n kern.boottime
   ```
   确认四个 B3 token 仍在（`-rbgpufbtiming -rbgpufbscaledtiming
   -rbgpufbscaler -rbgpufbscaledwrite`），并记录 `rbgpu-boot` 作为本次采集的
   boot 标识。

### 5.2 重启后尽早采集（仅用户执行）

```sh
# 重启后尽快（登录后即可）保存完整注册表快照
ioreg -l -w0 -c RBAMDFramebuffer > /var/tmp/rb-boot-radar.txt
grep -E 'RBFB(Preinstall|FirstScaled|Switch|Mode|Scaled|Amtr|Snap|Cap)' \
  /var/tmp/rb-boot-radar.txt

# 当前 boot 的日志（zsh 的 log 是内建，必须写 /usr/bin/log）
/usr/bin/log show --last boot --style compact \
  --predicate 'process == "WindowServer" OR process == "CoreDisplay" OR process == "loginwindow" OR process == "kernel"' \
  > /var/tmp/rb-boot-log.txt
grep -Ei 'RBFB|setDisplayMode|DisplayMode|display.*mode|1440|1280x800' \
  /var/tmp/rb-boot-log.txt | tail -200
```

- `--last boot` 只取本次 boot；同时保存 `nvram -p | grep rbgpu-boot` 和
  `sysctl -n kern.boottime` 的输出，避免把多个 boot 的日志混在一起。
- 如采集文件在多次重启间保留，请在文件名或开头记录当次 `rbgpu-boot` 值。
- 视觉补充（可选）：记录花屏是“整屏/整窗错位”还是“约 1 秒的单条横向亮线”，
  以及它发生在 1280x800 锁屏画面出现之后、1440 画面出现之前还是之后。

### 5.3 判读表（读数尚未采集，以下为解释规则）

| 读数/观察 | 判读 |
|---|---|
| `RBFBPreinstallDone=Yes`、`Tiers=4`、`Why0/1=0`、`Why2/3=4` | 启动早期 `b3Preinstall()` 已建立 1440/1600 槽位；只证明模式表存在，不证明发生过切换 |
| `RBFBFirstScaledValid=1`、`FirstScaledAsked=200`、`FirstScaledActiveBefore=0xffffffff`、`FirstScaledActiveAfter=0` | 本次 boot 第一次请求 B3 缩放档即 1440；请求前没有缩放档 active（native 起点） |
| `RBFBFirstScaledSeq=1` | 本次 boot 第一次 `setDisplayMode` 就是缩放请求（此前没有 native 100 请求） |
| `RBFBFirstScaledSeq>1` | 首次缩放请求之前已有其它 `setDisplayMode`（常见为 native 100 的 no-op）；具体按日志与 `SwitchSeq` 对齐 |
| `RBFBFirstScaledFlipsBefore>0` | 首次缩放请求之前已有 `amtr` flip，支持“native 锁屏已经上屏/翻页后，WindowServer 再请求 1440” |
| `RBFBFirstScaledFlipsBefore=0` | 首次缩放请求前没有 `amtr` flip；此时“先显示的 native 锁屏”无法由本计数支持，需结合日志 |
| `RBFBFirstScaledFlipsDelta>0` | `b3ApplySlot` 期间已有 `amtr` flip 到来，支持“apply 写窗口与翻页并发”这一候选 |
| `RBFBFirstScaledFlipsDelta=0` 且 `FramesDelta>0` | apply 期间没有新 flip 但跨了 OTG 帧，支持“apply 内部/返回后到首帧新 surface 之间扫描错配”候选；仍需视觉与日志对齐 |
| `RBFBFirstScaledFramesDelta` | 首次缩放请求阻塞的 OTG 帧数（24-bit 按回绕解释）；数值越大，请求在写路径停留越久 |
| `RBFBFirstScaledRet=0`、`WritesAfter-Before=1`、`RestoresAfter-Before=0` | 首次缩放 apply 成功；`ActiveAfter=0` 表示已切到 tier0（1440） |
| `RBFBFirstScaledRet!=0` 或 `RestoresAfter-Before>0` | apply 被拒绝/回滚；结合 `RBFBCapWhy`、`RBFBScaledWhy` 判断 |
| `RBFBFirstScaledValid=0`，但 `RBFBScaledActive=Yes` 或 `LastAsked` 为 200/201 | 快照未捕获或记录被清零；不能断言“没有缩放请求”，需重采 |
| `RBFBScaledActive=No` 且 `RBFBScaledActiveIdx=0` | **不是** 1440 生效：`ActiveIdx` 初值即 0，必须与 `RBFBScaledActive` 成对读 |
| 稳态：`RBFBScaledActive=Yes`、`ActiveIdx=0`、`RBFBAmtrFlipPitch=2880`、`Exp=2880`、`Bad=0`、`CapPlanHubpPitch=2879` | 1440 稳态合同保持；这是回归判据 |
| `/usr/bin/log` 中首次 1440/`setDisplayMode` 行时间与 `FirstScaledSeq`、`SwitchSeq` 对齐 | 支持 WindowServer/CoreDisplay 在某时刻请求 1440；日志缺失不等于没有请求，需检查谓词/窗口与 boot 号 |
| 仅出现约 1 秒单条横向亮线，与模式切换时间不一致 | 归入既有 DMCUB 启动亮线候选（`3bnd-hn-dmub-boot-line-proposal.md`），不归因于本次 apply 窗口 |
| 只有 native 1280x800 画面正常、切到 1440 瞬间花屏后恢复 | 与 `b3ApplySlot` 无 blanking 的写/首帧窗口一致，仍需 `FirstScaled*` 的 delta 与日志佐证，不能在采集前定论 |

### 5.4 失败回滚

- 不要 `kmutil unload` framebuffer（会 panic，规则 2sq）；若重启后显示
  异常或无法进入桌面，由用户重新执行 `sudo tools/fbinstall.sh` 安装构建产物，
  或从 `live.bak` 恢复原 AuxKC 后重启；不要由助手修改 boot-args。
- 本阶段只读改动无新硬件寄存器写；运行回滚可回到上一已知可用 UUID
  `512E6678-CEB5-3DD4-AB6A-72BA7381530B`；源码回滚为撤销本阶段提交。
- 本次未改 1440 合同与 1600 路径，回滚不涉及模式表/写集合并。

## 6. 风险与遗留

- 未闭合问题（需要用户实机数据）：
  1. CoreDisplay 首次请求究竟是先 `setDisplayMode(100)` 还是直接
     `setDisplayMode(200)`，以及发生在锁屏渲染之前还是之后；
  2. 首次 1440 apply 的 `FlipsDelta`/`FramesDelta` 与视觉花屏窗口是否对齐；
  3. “1280x800 花屏”是整屏错位还是单条横线（后者是 DMCUB 启动亮线候选）；
  4. 1440 切换窗口是否需要后续单独评审 blanking/vblank 同步（本诊断阶段
     不实现任何时序/硬件写改动）。
- 新增键仅保留本次 boot 的首次缩放请求快照，重启后重置；`RBFBFirstScaled*`
  与 `RBFBSwitch*` 仍通过 VBL 周期块发布（约 2 s），采集时应确认 boot 号且
  在页面稳定后读取。
- 需要总指挥决定的事项：
  1. 是否批准用户安装本构建（UUID
     `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`）并按 5.1–5.2 采集一次启动/锁屏
     证据；
  2. 是否将 `RBFBFirstScaled*` 保留为长期只读诊断键；
  3. 拿到用户数据后再决定是否进入写时序（blanking/首帧同步）阶段，该阶段
     涉及硬件时序，需单独评审。
- 回滚路径：见 5.4。

## 7. 子代理结论

- 是否达成阶段目标：是（诊断阶段）。完成启动/锁屏到 1440 的静态时序链、
  现有只读诊断能力评估，确认必须保留首次缩放请求快照才能可靠回答开机
  竞态问题，并新增最小只读 `RBFBFirstScaled*`；hosttest/break-it/fbkext
  构建均完成。
- 是否可进入下一阶段：在用户按 5.1–5.2 采集并区分
  `RBFBFirstScaled*`、`RBFBSwitch*` 与 `/usr/bin/log` 之前，不宣称开机
  花屏的机制已经确定；若确认为 `b3ApplySlot` 写/首帧窗口，再另行评审
  硬件时序改动。
- 子代理签名/日期：Particle-1（子代理），2026-12-28
