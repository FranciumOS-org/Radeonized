# 子代理执行报告 — 切换分辨率过渡/花屏最小安全方案（3bnd-iv）

## 1. 任务与阶段

- 阶段：3bnd-iv（阶段 3 B3：切换分辨率“变暗/blank 过渡”最小安全修复方案）
- 基线提交：`34347d4`
- 分支：`wujie14-680m`
- 对应现状/证据文档：`docs/local/README.md`、
  `docs/local/hidpi-b3-switch-glitch-diagnosis-report.md`、
  `docs/local/hidpi-b3-switch-glitch-runtime-report.md`、
  `docs/local/hidpi-b3-boot-lockscreen-native-runtime-report.md`
- 用户新增观察：正规 Mac 切换分辨率时屏幕先变暗再变亮完成切换；本机是花屏
  一下后完成切换。
- 已有运行时事实（3bnd-is，用户实机）：4 次切换 `RBFBSwitchRet=0`、
  `RBFBSwitchFlipsDelta=0`、`RBFBSwitchFramesDelta=4/4/2/2`，切换后稳态
  `RBFBAmtrFlipPitch` 合同正确（1440: 2880/2880、1600: 3200/3200、
  1280: 2560/2560，`Bad=0`）。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_b3.h` | 新增 `rb_b3_defer_state` 及 begin/take/done/cancel 纯逻辑；只做状态记账 | 否 |
| `src/fbkext/RBAMDFramebuffer.hpp` | 新增 `b3DeferArmed`、`b3Defer`、pending 字缓存、`b3DeferPrepareSlot/b3DeferCommitWithFlip`、`hubpProgramWillWrite` | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | 解析 opt-in token `-rbgpufb3defer`；`setDisplayMode` 在 arming 时只做预检并挂起写；首个 `amtr` 路径调用延迟提交 | 是（仅复用既有允许写集） |
| `src/fbkext/RBAMDFramebufferB3.cpp` | 实现延迟预检与延迟提交（HUBP0 pitch/viewport/ADDR_CONFIG + DPP0 DSCL + 既有 OTG master lock）；发布 `RBFB3Defer*` 诊断键 | 是（仅复用既有允许写集） |
| `src/fbkext/RBAMDFramebufferHUBP.cpp` | 新增只读判定 `hubpProgramWillWrite()`，用于避免 B3 已写但地址未写 | 否（只读判定） |
| `src/fbkext/RBAMDFramebufferVBL.cpp` | 在既有周期发布块中发布 `RBFB3Defer*` 键 | 否 |
| `tools/hosttest/b3_test.c` | 新增延迟状态机 hosttest | 否 |
| `tools/hosttest/defaults_test.c` | 将 `-rbgpufb3defer` 加入 known 表并断言其保持 opt-in、无前缀冲突 | 否 |
| `docs/JOURNAL.md` | 追加 3bnd-iv 条目 | 否 |

未改动 `docs/local/README.md`；未新增任何硬件寄存器写；未改动 1440 的
`bytesPerRow=11776` + HUBP pitch=2879 合同或 1600 路径；未提交
`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 方案评估与实现说明

### 3.1 方案对比

- **A. 把 B3 写延迟到 `setDisplayMode` 后首个 `amtr` flip，与 flip 同一锁窗口提交**
  - **选中并实现为默认关闭的 opt-in 原型。**
  - 依据：3bnd-is 四次切换均 `FlipsDelta=0`、`FramesDelta=2–4`，支持
    `b3ApplySlot/b3RestoreNative` 在 WindowServer 尚未提交新档首帧前就把新
    pitch/viewport/DSCL 写入（窗口 B），同时 scaled↔scaled 还经过
    restore→apply 两次锁循环（窗口 A）。延迟到首个新档 `amtr` 后，旧档几何
    在等待首帧期间保持不变，不会再以新 pitch 扫描旧 surface；写集完全落在
    已验证的 HUBP0/DPP0 DSCL + 既有 OTG master lock 内。
  - 时序：`setDisplayMode` 返回后 WindowServer 必送新档 flip，现有实测
    `RBFBAmtrSetsSinceApply>0` 支持这一点；但若没有 flip 到来，写会保持
    pending，不会自动回退（见风险）。
- **B. 在允许写集内找 blank/disable 位**
  - 结论：**当前 B3 已验证写集（HUBP0 pitch/viewport/ADDR_CONFIG + DPP0
    DSCL）里没有 blank/disable 位。**
  - 唯一明确的 blank 位是 `HUBP0_DCHUBP_CNTL.HUBP_BLANK_EN`（`0x05f3`，
    `dcn_3_1_2_sh_mask.h`），且同一字段已在管 1 的 `-rbgpup1blank` 上实机
    验证（`src/common/rb_p1blank.h`、JOURNAL 3bnd-fy）。但它不在 B3 已验证
    写集内，按硬约束未写，只作为需总指挥/用户批准的下一步选项。
- **C. 真实 gamma/fade 路径**
  - 静态确认：驱动发布了 `IOFBGammaCount=256`、`IOFBGammaWidth=8`、
    `IOFBGammaHeaderSize=12`，但 `setGammaTable` 只计数/发布参数并返回成功，
    **不编程任何 LUT**（`RBFBGammaCalls` 仅计数）。如果 CoreDisplay 通过
    gamma fade 做过过渡，本驱动不会产生变暗；这是候选分析，**不是已有实测
    结论**（本次没有用户 `RBFBGammaCalls` 读数）。实现 gamma fade 需要新增
    LUT/寄存器写，超出当前允许写集，故只形成方案、不实现。
- **D. 其他最小方案**
  - 单纯“写前 vblank 同步”不能消除 `FlipsDelta=0` + `FramesDelta>0` 的跨帧
    错配窗口，且会引入额外等待；未采用。
  - 用背光调暗实现“变暗”被硬约束禁止；未采用。

### 3.2 实现说明（方案 A 原型）

- 新 boot token：`-rbgpufb3defer`，**默认关闭**。需同时满足既有 B3 写臂
  `-rbgpufbscaledwrite`，以及默认开启的 `-rbgpufbamtr`、`-rbgpufbhubp`；
  `-rbgpustock`/`-rbgpuoff` 下不生效。规则 30 已手工全量扫描：无其他
  `-rbgpu*` token 以 `-rbgpufb3defer` 为前缀，或被它前缀；hosttest 的
  known 表也加入该 token 检查。
- `setDisplayMode`（arming 时）：
  - 缩放档：不再调用 `b3RestoreNative()` + `b3ApplySlot()` 两次锁循环，而是
    `b3DeferPrepareSlot()` 做原有预检（plan、coef、bar、snapshot、flip safe）
    并把目标字缓存；不写 HUBP/DPP，直接返回成功。
  - 缩放→原生：挂起 restore；不立即写回原生快照。
  - 原生→缩放：挂起 apply；保持 `scaledSnap` 为 native 基准快照，scaled→scaled
    不再把基准快照覆盖成上一个缩放档。
- 首个 `amtr` 路径：
  - 仅在 `hubpProgramWillWrite(mc)` 为真时提交；否则保持 pending 等下一次
    flip，避免“B3 已写但地址未写”。
  - 在既有 OTG master update lock 内写：HUBP0 pitch、1440 专用 ADDR_CONFIG
    `0x21002`、viewport、DPP0 DSCL 全序列/系数、以及 `hubpProgram(mc)` 的
    新 primary surface address；随后解锁。目标是 pitch/viewport/scaler 与
    地址在同一 vupdate 提交。
  - 不在 `amtr` 中做等待循环（规则 31：不阻塞加速器线程）。解锁后立即读回
    校验；校验成功更新 `scaledActive`/`scaledWriteOk`/`scaledReadbackOk` 或
    restore 计数，失败记录 `RBFB3DeferAborts/Why`（不回滚、不阻塞）。
- 新增诊断键（VBL 周期发布；`b3Publish` 也同步发布）：
  `RBFB3DeferArmed`、`RBFB3DeferPending`、`RBFB3DeferSlot`、
  `RBFB3DeferPrepares`、`RBFB3DeferCommits`、`RBFB3DeferRestores`、
  `RBFB3DeferAborts`、`RBFB3DeferWhy`。
- 未改变：默认（未加 token）时的 `b3ApplySlot/b3RestoreNative` 行为、1440
  对齐 stride 合同、1600 路径、既有 `RBFBSwitch*` 键。
- 明确未做：未写 `HUBP0_DCHUBP_CNTL`/`HUBP_BLANK_EN`、未写 OTG 时钟/光栅、
  未写 PHY/DP link/背光/电压、未写 gamma LUT、未新增 IOLog 诊断、未安装/
  加载 kext、未改 boot-args、未重启。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过（`hosttest: all passed`） |
| break-it | 临时把 `rb_b3_defer_begin_apply()` 的 slot/count 守卫破坏为过宽条件 | 出现真实 FAIL：`FAIL b3:698: !rb_b3_defer_begin_apply(&d, 4u, 4u)`，`hosttest: 1 FAILED`；恢复源码后 `make hosttest` 再次全部通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`（x86_64） |
| 静态合同核对 | 源码检查 | `rb_dscl_words_build` 未改：1440 pitch 仍 2879、1600 仍 3199；`getPixelInformation` 未改：1440 `bytesPerRow=11776`；新路径默认不激活 |
| 诊断键静态核对 | `strings build/out/RBAMDFramebuffer.kext/...` | `RBFB3DeferArmed/Pending/Slot/Prepares/Commits/Restores/Aborts/Why` 均在产物中 |

## 5. 实机/用户验证

- **当前没有用户实机观测数据**：以下为待用户执行的验证步骤，不得把预测写成
  实测结果，也不得在用户确认前宣称修复成功。

### 5.1 安装与确认（仅用户执行）

1. 确认构建产物 UUID：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
   应为 `5C1A480E-86EA-3D64-BAA4-16D063CD4185`。
2. 安装并重启（仅用户）：
   ```sh
   sudo tools/fbinstall.sh
   ```
3. （可选，先做默认关闭对照）重启后确认 AuxKC 内 UUID 等于新构建 UUID：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   ```
4. 确认 B3 四个既有 token 仍在（`-rbgpufbtiming -rbgpufbscaledtiming
   -rbgpufbscaler -rbgpufbscaledwrite`），并记录 `rbgpu-boot`。

### 5.2 启用 opt-in 原型并采集

1. 由用户把 token 加入 boot-args（助手不执行）：
   ```sh
   sudo tools/efi.sh bootarg add -rbgpufb3defer
   ```
2. 重启，确认 `rbgpu-boot` 递增、AuxKC UUID 正确，并确认系统设置里 1440/
   1600/1280 仍可用。
3. 先做默认关闭对照：不带 token 时切换一次，观察是否仍有花屏；再带 token
   做同一序列：
   1. 1440x900 → 1600x1000
   2. 1600x1000 → 1440x900
   3. 1440x900 → 1280x800
   4. 1280x800 → 1440x900
4. 每次切换前后采集：
   ```sh
   ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-defer-before.txt
   # 切换后等待 10 秒
   sleep 10
   ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-defer-after.txt
   grep -E 'RBFB(3Defer|Switch|Scaled|AmtrFlipPitch|CapPlanHubpPitch|SnapHubpPitch)' /tmp/rb-defer-after.txt
   ```
5. 期望（判读用，不是已测结果）：
   - `RBFB3DeferArmed=1`；每次切换 `RBFB3DeferPrepares` 增加，成功提交后
     `RBFB3DeferCommits`（缩放 apply）或 `RBFB3DeferRestores` 增加；
     `RBFB3DeferAborts` 不增加、`RBFB3DeferWhy=0`、`RBFB3DeferPending` 回 0。
   - 稳态：1440 `RBFBAmtrFlipPitch=2880/2880 Bad=0`、
     `RBFBCapPlanHubpPitch=2879`；1600 `3200/3200 Bad=0`；1280
     `2560/2560 Bad=0`；`RBFBScaledActive/Idx` 与目标一致。
   - 由于写被延迟到 `amtr`，`RBFBSwitchFramesDelta`/`WritesAfter` 的旧读数
     可能变小或不含这次提交，应优先看 `RBFB3DeferCommits/Restores`。
   - **目视预期（待验证）**：切换瞬间不再出现“新 pitch 扫描旧 surface”的
     花屏窗口（或明显缩短）；本方案**不会**产生正规 Mac 的背光变暗/淡入
     淡出效果，只解决几何/内容错配窗口。若目视仍花屏，记录是整屏错位还是
     单条亮线，并保留 `RBFB3Defer*` 读数。
6. 回滚：由用户移除 token 并重启：
   ```sh
   sudo tools/efi.sh bootarg remove -rbgpufb3defer
   ```
   或直接使用既有 B3 关闭开关；不要 `kmutil unload` framebuffer（会 panic，
   规则 2sq）。

## 6. 风险与遗留

- **未闭合问题**：
  1. 方案 A 依赖 WindowServer 在 `setDisplayMode` 后必然送新档 `amtr` flip。
     实机数据支持，但若因某种状态（休眠/无翻转/切到非 B3）没有 flip，写会
     停留 pending，模式不会在硬件生效；当前无自动回退定时器（避免在
     `amtr` 路径引入等待/定时器）。
  2. 方案 A 在 `amtr` 中只做即时读回，不做 `b3WaitFrames` 两帧等待；读回
     语义比原路径弱，已用 `RBFB3Defer*` 和既有 `RBFBAmtrFlipPitchBad` 观察。
  3. 方案 A 不实现变暗/blank 过渡；是否还需要“暗场”体验需用户/总指挥决定。
  4. 方案 B 需要把 `HUBP0_DCHUBP_CNTL.HUBP_BLANK_EN` 加入允许写集；该位在
     HUBP1 已实机验证（`-rbgpup1blank`）且 Linux mask 有定义，但 HUBP0 上
     未验证，需单独批准与阶段。
  5. 方案 C gamma fade：`setGammaTable` 目前是“接受但不编程”的计数占位；
     要确认 CoreDisplay 是否调用 gamma 做过渡，需用户实机读取
     `RBFBGammaCalls`（只读）；真正实现越出当前写集。
- **回滚路径**：删除 `-rbgpufb3defer` 重启即回到既有行为；源码层移除本次
  提交即可；不涉及默认路径。
- **需要总指挥/用户决定的事项**：
  1. 是否批准用本构建（UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`）做
     opt-in 实机验证；若批准，按 5.1–5.2 执行。
  2. 是否允许把写集扩展到 `HUBP0_DCHUBP_CNTL`（仅 `HUBP_BLANK_EN`）以实现
     真正的 dark/blank 过渡；批准后可另开阶段，在延迟写的空窗内先 blank、
     改完/翻页后再 unblank。
  3. 是否探索 gamma fade（方案 C）；需先只读确认 `RBFBGammaCalls` 与
     CoreDisplay 是否通过 gamma 做过渡，再决定是否新增 LUT 写。
  4. 是否接受方案 A 作为过渡修复，还是必须等待方案 B/C 的“变暗”外观。

## 7. 子代理结论

- 是否达成阶段目标：是。完成 A/B/C/D 方案评估；在允许写集内实现方案 A 的
  默认关闭 opt-in 原型 `-rbgpufb3defer`，`make hosttest` 全部通过、break-it
  出现真实 FAIL 并恢复通过、`make fbkext` 成功。
- 是否可进入下一阶段：待总指挥评审与用户实机验证；在用户目视确认前不宣称
  修复成功。方案 B/C 需总指挥决定是否扩展写集/另开阶段。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
