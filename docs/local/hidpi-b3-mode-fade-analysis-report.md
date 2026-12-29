# 子代理执行报告 — 切换分辨率“先暗再亮”过渡机制分析与方案（3bnd-je）

## 1. 任务与阶段

- 阶段：3bnd-je（阶段 3 B3：切换分辨率“先暗再亮”过渡的只读分析与方案报告）
- 基线提交：`36ee9ff`
- 分支：`wujie14-680m`
- 对应现状/方案文档：
  - `docs/local/README.md`（当前状态、写集硬化约束）
  - `docs/local/hidpi-b3-switch-fade-fix-report.md`（3bnd-iv 方案 A/B/C/D 评估）
  - `docs/local/hidpi-b3-defer-default-runtime-report.md`（3bnd-ja/jb 默认开启与复测）
  - `docs/local/hidpi-b3-boot-lockscreen-native-runtime2-report.md`（3bnd-jd）
  - `docs/JOURNAL.md` 的 3bnd-ip 至 3bnd-jd
- 当前运行构建（总指挥给定，非本子代理实测）：
  - UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（3bnd-ja，`-rbgpufb3defer` 默认开启）
  - 2026-12-29 只读读数：`RBFBGammaCalls=0`；`IOFBGammaCount=256`、`IOFBGammaWidth=8`、`IOFBGammaHeaderSize=12`；`RBAMDBacklightParams`/`AppleBacklightDisplay` 存在，`IODisplayParameters` 含 `fade-time1=500`、`fade-time2=4000`、`fade-time3=500`、`fade-style=0`、`brightness=24576`、`linear-brightness=24576`
- 性质：**只读分析与方案报告**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：本文区分「代码/文档已证实」「总指挥提供的只读读数」「分析假设/待验证」；未做新的硬件读取，不把假设写成实测结论。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-mode-fade-analysis-report.md` | 新增本报告（按任务要求不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-je 条目（提交） | 否 |

未改动 `docs/local/README.md`；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 已证实的代码现状（静态核对）

### 3.1 gamma 路径：接口存在，但只计数、不编程

- `setGammaTable` 只做 `gammaCalls++`、发布 `RBFBGammaCalls`/`RBFBGammaChannels`/`RBFBGammaDataCount`/`RBFBGammaDataWidth`/`RBFBGammaDataNull`，第一个调用打一条 IOLog，然后直接返回 `kIOReturnSuccess`；**不写任何 LUT/寄存器**
  （`src/fbkext/RBAMDFramebuffer.cpp:1670-1697`）。
- `IOFBGammaCount=256`、`IOFBGammaWidth=8`、`IOFBGammaHeaderSize=12` 在 `start()` 发布（`RBAMDFramebuffer.cpp:1469-1473`），是 IOGraphics 读取 gamma 能力的输入。
- `RBFBGammaCalls` 在每次调用时立即 `setProperty`（非 VBL 周期发布），因此前后读数可直接看出是否被调用。
- 在仓库自带的 DCN 3.1.2 头文件里，有 `CM0_CM_GAMCOR_*` 一组 gamma 相关寄存器（`CONTROL` 0x0d3d、`LUT_INDEX` 0x0d3e、`LUT_DATA` 0x0d3f、`LUT_CONTROL` 0x0d40，BASE_IDX 2；`third_party/linux-ref/dcn_3_1_2_offset.h:3893-3900`），但**本仓库没有对应 Linux `.c` 实现**，也没有验证过这些寄存器与 DPP0/pipe0 的接线；不能仅凭名字认定它就是当前管道的 System Gamma/Regamma LUT。

### 3.2 背光/参数路径：可驱动亮度，但不实现 fade

- `RBAMDBacklightParams::publish()` 会复制显示器的 `IODisplayParameters`，把 `brightness`、`linear-brightness`、`usable-linear-brightness` 加上；Apple 自己的 `fade-time*`/`fade-style` 键通过整字典复制被**原样保留**，本驱动代码不读取也不解释它们（`src/fbkext/RBAMDBacklightParams.cpp:147-267`；JOURNAL 2y1 也记录了这一点）。
- `doIntegerSet` 收到 `brightness`/`linear-brightness` 后直接调用 `blSetLevel(value)`，立即写 PWM，没有渐变/延迟/fade（`RBAMDBacklightParams.cpp:286-343`）。
- `blSetLevel()` 经 `rb_bl_clamp` 限制到 `blFloor`（实测/记录为 5120），不能到 0（`RBAMDFramebufferBacklight.cpp:448-461`；JOURNAL 2zw：`RBFBBlFloor 5120`）。真正的 0 计数由睡眠路径 `blSleepWrite` 写入，本任务明确不依赖睡眠/唤醒。
- 背光相关计数（`RBFBBlParmSets*`、`RBFBBlSets`、`RBFBBlHistCount`/`Ring`、`RBFBBlParmUpdates` 等）由 VBL 周期发布块发布，每 288 个 vblank 发布一次（`RBAMDFramebufferVBL.cpp:1356` 等），读数有周期滞后；`RBFBBlHistRing` 记录最近每次 set 的 `ms/key/asked/applied`（`src/common/rb_blhist.h`）。

### 3.3 当前 B3 写集、blank 与 gamma 的位置

- 当前默认 deferred B3 路径在 `setDisplayMode` 只做预检/挂起，首个 `amtr` flip 时在既有 OTG master update lock 内写 HUBP0 pitch/viewport、DPP0 DSCL，并与 `hubpProgram` 的主面地址同锁提交（`RBAMDFramebuffer.cpp:2236,2265,2888`；`RBAMDFramebufferB3.cpp:275,364`）。**该路径没有 blank、没有 fade、没有 gamma LUT 写**。
- 允许写集（`docs/local/README.md:158-160`）：已验证的 HUBP0/DPP0 DSCL 与既有 OTG master lock；OTG 时钟/光栅、PHY、DP link、背光/电压/gamma LUT 均不在其内。
- `HUBP_BLANK_EN` 位：
  - 头文件定义：`HUBP0_DCHUBP_CNTL` offset 0x05f3 BASE_IDX 2（`dcn_3_1_2_offset.h:2535-2536`），`HUBP_BLANK_EN`=bit0 mask 1（`dcn_3_1_2_sh_mask.h:10037,10055`）。
  - 换算成 BAR5 dword：BASE_IDX 2 段基址 `0x34c0` + 0x05f3 = **0x3ab3**，与 `src/common/rb_poke_tbl.h:45` 的 `0x03ab3 HUBP0_DCHUBP_CNTL` 一致。
  - HUBP1 的同名字段已由插件 `-rbgpup1blank` 实机验证（`src/common/rb_p1blank.h:17-21`，HUBP1_DCHUBP_CNTL 绝对 dword 0x3b8f = 0x34c0+0x06cf；JOURNAL 3bnd-fy：DAL 把 HUBP1 指到坏地址时置 bit0 使输出黑，下一个好地址清 bit0）。**HUBP0 上未验证**，且不在 B3 已验证写集内。
- `DSCL0_SCL_BLACK_COLOR`（0x0d0a，BASE_IDX 2；`dcn_3_1_2_offset.h:3797`）存在，字段为 `SCL_BLACK_COLOR_RGB_Y`/`CBCR`；当前没有被写，也没有验证它是否能作为整屏黑场而不是缩放器边界色。

## 4. 问题 1：真 Mac 的“变暗再亮”可能由什么实现（候选假设）

以下是**待验证假设**，不是结论。当前从驱动外只能直接观测到两条接口：`setGammaTable` 计数与 `brightness` 参数写历史。

| 假设 | 机制 | 支持/反对的现有证据 | 可检验方式 |
|---|---|---|---|
| H1 Gamma LUT 淡出/淡入 | CoreDisplay/WindowServer 在 reconfiguration 前后调用 framebuffer 的 `setGammaTable`，用 gamma 表把画面压黑再恢复 | `IOFBGamma*` 已发布、接口存在；但当前 `RBFBGammaCalls=0`，而本驱动是 no-op；没有“切换前后都在 0”的 A/B 读数 | 用户在同一 boot 内做“空闲对照 → 切换 → 再读”：看 `RBFBGammaCalls` 是否增长 |
| H2 背光/亮度淡出/淡入 | 通过 `AppleBacklightDisplay`/CoreBrightness 的 `brightness`/`linear-brightness` 参数（可能配合 `fade-time*`）在切换时短暂调暗再调亮 | `AppleBacklightDisplay` 存在，`IODisplayParameters` 携带 Apple 的 `fade-time*`，且我们的参数路径可工作（JOURNAL 2y1/2y2/2zw）；但 `fade-*` 只是被整字典复制，本驱动无 fade 实现；当前 `brightness=24576` 只是瞬时值 | 同一 boot 内读 `RBFBBlHistCount`/`RBFBBlHistRing`/`RBFBBlParmSets`/`RBFBBlSets` 在切换前后是否变化 |
| H3 驱动层 pipe blank | Apple 的显示驱动在 `setDisplayMode`/模式切换时用 HUBP blank（或等效黑场）遮住重配置，再在新帧时 unblank | 真 Mac 的显示驱动我们不可读；本项目的 `setDisplayMode` 现在**没有**任何 blank（3bnd-iv 已核对）；`HUBP_BLANK_EN` 在 HUBP1 已验证、HUBP0 未验证 | 现有计数器不能直接测；需要获批做 HUBP0 opt-in 试验或新的只读/受控写验证 |
| H4 完整 modeset 的天然黑场/链接重训 | 真 Mac 切换分辨率通常改变 OTG timing/DP link，面板/链路本身黑一瞬，看起来像“先暗再亮” | 本项目 B3 档位只改 HUBP0 pitch/viewport + DPP0 DSCL（scaler 路径），**不改 OTG 时钟/光栅、不改 DP link**；因此本项目的模式切换本来就没有这层天然黑场；写集又禁止 OTG/PHY/link 写 | 这是行为/机制推断，无法在本机只读证实；也解释了为什么“花屏消失后没有暗/亮” |
| H5 纯合成器软件淡入淡出 | WindowServer/CoreDisplay 用合成器或私有淡入 API 实现，不一定经由我们的 framebuffer 接口 | 驱动外不可见；我们无法从 kext 侧强制触发；不作为本阶段实现路径 | 需用户态日志/视频对比，超出本阶段；无证据 |

**判读要点**：

- 当前 `RBFBGammaCalls=0` 是一条**单点快照**，没有说明该 boot 自启动以来是否发生过切换，也没有空闲对照。它不能证明“切换不调用 gamma”，只能说明“到目前为止没有调用”。必须以同一 boot 内 `delta` 判定（见第 6 节）。
- `fade-time1/2/3=500/4000/500`、`fade-style=0` 是 Apple 自己发布并被我方 `publish()` 原样保留的键；本仓库无代码消费它们。它们是“真 Mac 可能使用背光 fade”的线索，**不是**本机已发生背光 fade 的证据。
- 若 H1/H2 的 delta 都为 0，则“真 Mac 外观”的最可能来源不在我们能调用的 gamma/backlight 接口里，而是在未见过的驱动 blank 或完整 modeset 路径（H3/H4）。在当前写集约束下，这会把讨论导向 HUBP0 blank 方案（需扩展写集批准）。

## 5. 问题 2：当前代码/接口内的可行路径逐项评估

### A. 实现 `setGammaTable`（DPP/CM gamma LUT），让 CoreDisplay 自己的 fade 生效

- 实现要点（若将来获批）：
  1. 先确认系统是否调用：本阶段用户只读实验测 `RBFBGammaCalls` 增量。
  2. 如确有调用，需要另开诊断阶段记录传入表：`channelCount`/`dataCount`/`dataWidth`、`data` 的前若干项与形状（尤其 `256` 项、`8` bit、`IOFBGammaHeaderSize=12` 的 header 布局）。
  3. 从 DCN 3.1.2 上游源码核对管道实际使用的 LUT 寄存器/写入序列（本仓库只有 offset/mask，`CM0_CM_GAMCOR_*` 与 DPP0/DSCL 的接线未证明；不能凭名字直接写）、LUT 数据格式/18-bit 扩展、写使能/锁/更新时机。
  4. 在 `setGammaTable` 中按调用把表转换为硬件格式，并在合适的 update lock 内提交；失败必须保留原 LUT 并计数/发布原因。
- 需要新增硬件写：gamma LUT 数据/索引/控制寄存器（例如尚未验证的 `CM0_CM_GAMCOR_*` 或实际对应块），**属于未验证写**。
- 风险：LUT 格式/块选错会导致全屏黑、偏色或 gamma 错乱；`setGammaTable` 在启动/登录阶段可能被系统调用，错误影响面大；当前 no-op 虽然不产生视觉过渡，但至少是安全基线；需要 opt-in/回滚 token 与故障回退。
- 验证手段：`RBFBGammaCalls` 增量（证明调用）、表内容诊断、用户目视、对比空闲/切换、异常时回退。只读阶段先不做任何 LUT 写。
- 是否在现有允许写集内：**否**（gamma LUT 明确禁止；需总指挥/用户批准并另开阶段）。

### B. 扩展 `-rbgpup1blank` 思路，把 HUBP0 `HUBP_BLANK_EN` 纳入 opt-in

- 实现要点（若获批）：
  1. 目标“切换期间黑场、首帧后亮场”：在挂起 deferred B3 写的同时（`setDisplayMode` 的 defer 分支）对 HUBP0 的 `DCHUBP_CNTL`（BAR5 dword 0x3ab3，BASE_IDX 2 offset 0x05f3）做 read-modify-write，置 `HUBP_BLANK_EN`（bit0）；在首个 `amtr` 的 `b3DeferCommitWithFlip()` 内、与 pitch/viewport/DSCL/地址同一 OTG master lock 提交后清掉该位；或先 blank、首个新帧提交后再 unblank（要避免同一 vupdate 内 unblank 导致黑场不可见，需实机验证时序）。
  2. **必须有不依赖 flip 的 fail-safe unblank 路径**：若没有后续 `amtr`（窗口无更新、切到非 B3、系统状态变化），不能让屏幕长期停在 blank。可以在 VBL 周期路径按帧计数/超时清 bit，或在任何 prepare/commit 失败、cancel、restore 分支清 bit；并记录 blank/unblank 计数与读回。
  3. 写之前保存原 `DCHUBP_CNTL` 值；只改 bit0，保留其他位（遵循 HUBP1 的 `rb_p1blank_cntl` 形态）；读回 bit0；所有失败路径可观测。
- 需要新增硬件写：`HUBP0_DCHUBP_CNTL.HUBP_BLANK_EN`，**多一个 HUBP0 寄存器写**（且可能需配套更新锁内写入）。
- 参考证据：HUBP1 同 bit 已在 `-rbgpup1blank` 上实机有效（3bnd-fy）；但 HUBP0 是主面板、被 DAL/WindowServer 持续使用，**未在 HUBP0 验证**，不能直接外推。
- 风险：HUBP0 blank 未验证；若 unblank 失败或时序错，屏幕黑屏；可能与 Apple 加速器/ DAL 对 HUBP0 的控制竞争；blank 期间若系统读/写 HUBP0，行为未知；属于写集扩展，需明确批准。
- 验证手段：`HUBP0_DCHUBP_CNTL` 读回/计数、`RBFB3Defer*` 计数、空闲/切换 A/B、用户目视；先做最小 opt-in（默认关闭、可 boot token 关闭），并准备失败恢复。没有验证前不把“black→new frame”说成已实现。
- 是否在现有允许写集内：**否**（HUBP0 blank 不在允许写集内；需批准；方案不是渐变，只是相近的暗→亮）。

### C. 用现有 driver 背光接口做 fan-out 调暗/调亮

- 实现要点（若获批）：在 `setDisplayMode` / deferred 首帧路径临时 `blSetLevel(low)` 再恢复保存的 `blLastLevel`；不依赖睡眠（不得调用 `fbslEvent`/`blSleepWrite` 的睡眠语义，也不应把 0 当目标，因为 `blSetLevel` 有 floor）。
- 为什么可能不安全/冲突：
  1. **所有权冲突**：`AppleBacklightDisplay`/CoreBrightness 通过 `linear-brightness` 管理亮度；驱动在切换窗口自行改写 PWM，随后 `publish()`/CoreBrightness 可能同时写入，恢复值被覆盖或把系统亮度设回旧值；用户拖动 slider 或自动亮度时将出现竞争。
  2. **不是“黑”**：`blSetLevel` 受 `blFloor`（5120）下限，只能变暗，不能完全黑；在用户当前 brightness 接近 floor 时几乎没有可见效果。写 0 只能走 `blSleepWrite`，属于睡眠路径，任务明确不采用，且对面板/状态风险更高。
  3. **写集与副作用**：README 的 B3 允许写集不含背光；虽然背光 PWM 路径本身已在亮度功能中验证可用（2zw），但在模式切换中自动写入是新的行为，需要用户可回滚开关、精确快照和失败恢复。
  4. **时序**：`blSetLevel` 同步写寄存器，没有渐变；如果需要渐变必须引入异步 ramp，增加复杂度和失控风险。
- 验证：用户亮度读数/`RBFBBlHist*`/目视；但当前不建议作为首选。
- 是否在现有允许写集内：**否**（B3 写集不含背光；需单独批准和 opt-in，且不推荐首选）。

### D. 其他可行方式

- **D1 用现有 HUBP0/DPP0 DSCL 字段临时输出黑**：现有已验证 DSCL 字段没有 blank/disable；`DSCL0_SCL_BLACK_COLOR` 是“黑颜色”常量（可能只影响边界/重采样黑区），未写未验证；改 recout/MPC size 置 0 不是合法空白语义，风险大。结论：没有已验证的现有字段可输出整屏黑，不建议把“修改 size/black color”当作安全方案。
- **D2 合成器 fade API**：CoreGraphics/CoreDisplay 的软件淡入淡出（如 `CGDisplayFade` 一类用户态 API）不由 kext 调用，也无法在 `setDisplayMode` 内可靠注入；不属于驱动可安全控制的范围，且会引入用户态依赖。结论：不作为本阶段实现路径。
- **D3 OTG/DP link 黑场**：完整 modeset 天然黑场（H4）可能最接近真 Mac，但需要改 OTG 时钟/光栅、PHY 或 DP link，明确违反当前写集，且验证成本/黑屏风险高。结论：不在候选实现内。
- **D4 只保留 deferred B3**：已经解决错配花屏，但不会产生暗/亮过渡；本阶段不把它当作 fade 方案。

**方案汇总：**

| 方案 | 新硬件写 | 现有允许写集内 | 可产生“暗→亮” | 风险 | 说明 |
|---|---|---|---|---|---|
| A gamma LUT | gamma LUT 寄存器 | 否 | 若 CoreDisplay 在切换调用才可能 | 高（LUT/块未验证） | 先只读测 `RBFBGammaCalls` |
| B HUBP0 blank | HUBP0_DCHUBP_CNTL bit0 | 否 | 是（黑场→新帧，无渐变） | 中高（HUBP0 未验证，需 fail-safe） | 最小硬件写扩展候选 |
| C 背光 fan-out | 复用已验证 PWM 写 | 否（B3 写集外） | 变暗≠全黑，且受 floor 限制 | 中高（CoreBrightness 竞争） | 不推荐首选，不依赖睡眠 |
| D1 DSCL 黑场 | `SCL_BLACK_COLOR` 等 | 否/未验证 | 不确定 | 高 | 不建议 |
| D2 合成器 fade | 无/用户态 | 不适用 | 可能 | 不在驱动控制内 | 不可行 |
| D3 OTG/link | 禁止 | 否 | 可能（真实 modeset） | 高 | 禁止 |

## 6. 问题 3：推荐的最小、安全渐进路线

### 6.1 推荐路线

**先不申请任何写集扩展，先用现有构建做只读判定**：在当前 UUID
`8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（deferred 默认开启）下，在同一 boot
内执行“空闲对照 → 切换 → 再读”，用现有计数器区分 H1（gamma）与 H2（背光）：

1. 若 `RBFBGammaCalls` 在切换时增长 → H1 成立（CoreDisplay 在调用
   `setGammaTable`）；下一步另开**只读诊断 + gamma 方案阶段**（先记录表形状，再
   申请 gamma LUT 写集）。
2. 若 gamma 不增长但 `RBFBBlHistCount`/`RBFBBlParmSets`/`RBFBBlSets` 增长且
   `RBFBBlHistRing` 出现切换时刻的调暗/恢复记录 → H2 成立（背光参数路径被
   调用）；此时要单独评估 C 的竞争问题，不能直接让驱动与之争写。
3. 若两者都不变 → 现有驱动接口没有收到 fade 请求；真 Mac 的暗/亮更可能来自
   未见过的驱动 blank（H3）或完整 modeset（H4）。此时再向总指挥申请：
   - 优先评估 **方案 B**（HUBP0 `HUBP_BLANK_EN` opt-in + fail-safe unblank），
     因为它是当前最接近“暗场→首帧后亮场”的最小硬件写扩展；
   - 方案 A 在无调用证据前不应投入实现；方案 C 不作为首选。

### 6.2 用户只读实验步骤（仅用户执行；不需要 sudo/改 boot-args）

1. 确认当前 boot/构建身份（只读）：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   ioreg -l -w0 -c RBAMDFramebuffer | grep -E \
     'RBFB3DeferArmed|RBFBScaledWriteArmed|RBFBGammaCalls'
   ```
2. 记录切换前基线（当前分辨率、空闲状态）：
   ```sh
   ioreg -l -w0 -c RBAMDFramebuffer | grep -E \
     'RBFBGamma(Calls|Channels|DataCount|DataWidth|DataNull)|RBFBBl(HistCount|ParmSets|ParmSetsPerc|ParmSetsLin|ParmUpdates|Sets|LastLevel|LastCount|Readback|Gets)|RBFBModeLastAsked|RBFBSwitchSeq|RBFB3Defer(Prepares|Commits|Restores)' \
     | tee /tmp/rb-fade-before.txt
   ```
3. **空闲对照**：不做任何操作，等 15 秒后再执行同一 `ioreg` 命令保存到
   `/tmp/rb-fade-idle.txt`；用来排除后台周期性写入/自动亮度造成的假 delta。
4. 在“系统设置 → 显示器”手动切换一次（例如 1440x900 → 1600x1000），等 6 秒
   后执行同一命令保存到 `/tmp/rb-fade-after-1600.txt`。
5. 再切回 1440x900，等 6 秒保存到 `/tmp/rb-fade-after-1440.txt`（可选再做一次
   1440→1280→1440，以覆盖 restore 路径）。
6. 额外记录背光历史 ring 与 Apple 参数（只读）：
   ```sh
   ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBBlHist(Count|Ring)'
   ioreg -l -w0 -c AppleBacklightDisplay | grep -E \
     'fade-time|fade-style|brightness|linear-brightness|IODisplayParameters' | head
   ```
7. 可选（只读日志，避免 zsh 内建 `log`）：
   ```sh
   /usr/bin/log show --last 2m --style compact \
     --predicate 'process == "WindowServer"' \
     | grep -iE 'reconfig|mode|fade|gamma|brightness'
   ```
   注意统一日志的 level/predicate/window 会静默过滤内容；没有命中不当作“未发生”。

### 6.3 判读表

| 观测（与空闲对照相比） | 判读 | 下一步 |
|---|---|---|
| `RBFBGammaCalls` 在切换后增加（空闲不增加） | H1：切换路径调用 `setGammaTable`；当前 no-op 丢弃了 fade 效果 | 进入只读 gamma 表形状诊断；之后申请 gamma LUT 写集（仍需批准） |
| `RBFBGammaCalls` 不变；`RBFBBlHistCount`/`RBFBBlParmSets`/`RBFBBlSets` 增加，且 `RBFBBlHistRing` 含切换时刻的 `asked` 降低后恢复 | H2：背光参数路径在切换时写入；可能是 CoreBrightness 的亮度 fade | 评估 C 的冲突/恢复方案；仍需 opt-in 与批准，不可直接并发双写 |
| 只有 `RBFBBlParmUpdates` 增加，`RBFBBlSets`/`HistCount` 不变，或 hist 中 `asked` 始终等于当前值 | 只是参数刷新/同步，不是 fade | 不据此实现背光 fade |
| `RBFBGammaCalls` 与背光写入均不变 | 现有驱动未收到 gamma/背光 fade 请求；暗/亮可能来自驱动 blank（H3）或真实 modeset（H4） | 申请评估方案 B（HUBP0 blank opt-in）或另做驱动外取证 |
| `RBFBGammaCalls` 在空闲对照中也增加 | 非切换导致的 gamma 活动（系统/颜色管理）；不能归因于切换 | 区分调用时间，增加对照或重复实验 |
| hist 中出现 `RBFBBlHistCount` 增长但 `applied` 未变/被拒绝 | 写入未生效或只是同步 | 不当作 fade 调用 |

### 6.4 为什么暂不直接实现

- 方案 A 需要 LUT 写集扩展且当前无“系统会调用”的证据；在 `RBFBGammaCalls=0` 的单点读数下直接写 LUT 属于没有消费者先行的硬件写，违反规则与任务约束。
- 方案 B 会扩展 `HUBP0_DCHUBP_CNTL` 写集，且 HUBP0 面上未验证；没有 fail-safe unblank 设计前不能碰，否则可能黑屏且用户无法操作。
- 方案 C 会与 CoreBrightness 竞争且不能真正到黑；且需扩展 B3 写集。
- 方案 A/B/C 均不依赖睡眠/唤醒；睡眠路径（`fbslEvent`/`blSleepWrite`）不参与本方案。

## 7. 风险与遗留

- **未闭合问题**：
  1. `RBFBGammaCalls=0` 是导入时的单点读数，未证明“切换时也为 0”；必须用第 6 节同一 boot 的 delta 判定。
  2. `CM0_CM_GAMCOR_*` 与当前 pipe0 实际 gamma 数据路径的对应关系未建立（仓库无 Linux `.c`，也无实机验证）；任何 gamma 实现前必须先读源码/做只读诊断。
  3. HUBP0 `HUBP_BLANK_EN` 只在 HUBP1 验证；HUBP0 与 DAL/WindowServer 的交互、unblank 时序未知。
  4. 真 Mac 的“先暗再亮”可能来自完整 modeset/链路重训（H4），而非本项目可仿的软件 fade；在写集禁止 OTG/PHY/link 的约束下，只能在“黑场（B）”与“变暗（C）”之间做近似。
  5. `fade-time*` 键语义与其消费者不在本仓库，不能用其存在证明背光 fade 正在发生。
- **回滚路径**：
  - 本阶段无代码/硬件改动，无需回滚。
  - 任何后续 A/B/C 实现都必须先有默认关闭的 opt-in token 与可读的负 token（如形式上的 `-rbgpuno...`；具体命名在实施阶段按规则 30 做全量前缀扫描）；B 还必须有不依赖 flip 的自动 unblank 失败恢复；C 必须保存并恢复原亮度且避免与睡眠路径耦合。
- **需要总指挥/用户决定的事项**：
  1. 批准执行第 6.2 节只读实验并回收读数；不在本阶段写代码。
  2. 若实验显示 H1，是否批准下一阶段只读记录 gamma 表形状，再决定是否扩展 gamma LUT 写集。
  3. 若实验显示 H1/H2 均无，是否批准另开阶段评估方案 B（HUBP0 `HUBP_BLANK_EN` opt-in）及其 fail-safe 设计；这是当前最接近目标外观的最小硬件写扩展。
  4. 方案 C 是否保留为后备（不推荐）；若保留，需明确车辆所有者的 CoreBrightness 共存/恢复要求和回滚 token。

## 8. 子代理结论

- 是否达成阶段目标：是。完成真 Mac 过渡机制的可检验假设、A/B/C/D 方案逐项评估（含写集归属、风险、验证手段）与最小安全渐进路线；未修改源码/测试/硬件。
- 是否可进入下一阶段：待用户先执行第 6.2 节只读实验；在读数出来前不申请写集扩展、不实现 gamma/blank/backlight 写。任何后续写集扩展需总指挥/用户明确批准。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
