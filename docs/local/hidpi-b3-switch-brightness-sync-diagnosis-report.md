# 子代理执行报告 — 切换分辨率后亮度显示不一致诊断（3bnd-jg）

## 1. 任务与阶段

- 阶段：3bnd-jg（阶段 3：诊断“1440x900 调到约 30% 亮度后切到 1600x1000，实际亮度与系统设置滑块仍约 30%，但顶部菜单栏控制中心显示 100%”）
- 基线提交：`932eb65`
- 分支：`wujie14-680m`
- 运行构建（总指挥给定，未在本阶段改动/安装）：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（3bnd-ja，`-rbgpufb3defer` 默认开启）
- 对应文档：
  - `docs/local/hidpi-b3-mode-fade-analysis-report.md`（3bnd-je）
  - `docs/local/hidpi-b3-mode-fade-runtime-report.md`（3bnd-jf）
  - `docs/local/README.md`（写集约束，本阶段未改动）
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。本报告没有新增实机读数。

> 证据分类约定：下文明确区分「用户实机观测」「文件/代码实测读数」「分析判读」。所有修复方向均为建议，不是已实施的修复。

### 1.1 用户实机观测（由总指挥转述，2026-12-29）

- 1440x900 下通过系统亮度把亮度调到约 30%。
- 随后切换到 1600x1000。
- 切换后：屏幕实际亮度仍约 30%；“系统设置 → 显示器”亮度滑块仍约 30%；顶部菜单栏（控制中心）亮度显示 **100%**。
- 已知同 boot 的 3bnd-jf 只读实验（100% 亮度时，`/tmp/rb-fade-*.txt`）：每次切换背光计数增长（`RBFBBlParmSets +8`、`RBFBBlSets +9`、`RBFBBlHistCount +9`、`RBFBBlParmUpdates +1`），新增 9 条历史全为 `asked=applied=24576`，`RBFBBlLastLevel=24576`，`RBFBGammaCalls=0`。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-brightness-sync-diagnosis-report.md` | 新增本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-jg 条目并提交 | 否 |

未改动源码/测试；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`；未改动 `docs/local/README.md`。

## 3. 静态梳理（代码实测读数）

### 3.1 driver 如何接收、保存、发布亮度

| 环节 | 代码位置 | 事实 |
|---|---|---|
| 参数处理器挂载 | `src/fbkext/RBAMDBacklightParams.cpp:353-411` | 创建 `RBAMDBacklightParams`（`IODisplayParameterHandler`），`attach()` 为 framebuffer 的 service-plane 子节点，`registerService()` 后由 `IODisplay::searchParameterHandlers` 发现；`setDisplay()` 记录 `display` 并先 `publish()` 一次（`:97-110`）。 |
| 两个写入口 | `RBAMDBacklightParams.cpp:286-342`、`src/fbkext/RBAMDFramebuffer.cpp:2503-2531` | 全名键走 `doIntegerSet()`：`brightness`、`linear-brightness` 接受，`usable-linear-brightness` 按设计**拒绝**并计数/记录；`'brig'`（`brightness` 前 4 字节由 IOFramebufferParameterHandler 派生）走 `setAttributeForConnection`，成功后调用 `blParams->refresh()`。两条入口最终都调用 `blSetLevel()`。 |
| 写入与保存 | `src/fbkext/RBAMDFramebufferBacklight.cpp:448-461,483-530` | `blSetLevel()` 先过 `blGate()`（PWM 使能/period/lock 有效性），`rb_bl_clamp(level, floor)` 限幅（floor `0x1400`=5120），`rb_bl_count_from_level()` 换算后写 `BL_PWM_CNTL`、清 `UPDATE_PENDING`、回读 `BL_PWM_CNTL`。`blLastCount`、`blLastLevel`、`blReadback` 在 `blWriteDuty()` 更新（`:525-529`）。 |
| 接收历史 | `RBAMDBacklightParams.cpp:276-281,310-329`、`src/common/rb_blhist.h` | 每次全名键写入记一条 16 字节 ring 记录：`ms`、`key`（1=`brightness`，2=`linear-brightness`，3=`usable-linear-brightness`）、`asked`、`applied`（`0xFFFFFFFF`=拒绝/未生效）。`RBFBBlHistCount` 为总数，`RBFBBlHistRing` 发布最近 32 条（`RBAMDFramebufferVBL.cpp:973-980`）。 |
| 发布到 IODisplay | `RBAMDBacklightParams.cpp:147-272` | `publish()` 复制当前 `IODisplayParameters`（不原地改注册表集合），把 `brightness`、`linear-brightness`、`usable-linear-brightness` 三个键都设为 `blCurrentLevel()`（**每次从 PWM 寄存器重读**，最小 0、最大 65536，`RBAMDFramebufferBacklight.cpp:390-400`），再 `display->setProperty(gIODisplayParametersKey, next)`。发布失败/无字典都有计数。 |
| 模式切换时的 doUpdate | `RBAMDBacklightParams.cpp:121-130`、`RBAMDFramebufferVBL.cpp:760-770` | `doUpdate()` 只做 `blParmUpdates++` 和 `publish()`；**不调用 `blSetLevel()`，不增加 `RBFBBlSets`**。 |
| 属性/诊断发布 | `RBAMDFramebufferVBL.cpp:680-770,968-980` | `RBFBBlParmUpdates/ParmSets/ParmSetsPerc/Lin/Usable/ParmSetFails/ParmLastAsked`、`RBFBBlGets/Sets/LastLevel/LastCount/Readback/Hist*` 等按 VBL 周期发布。 |

### 3.2 切换时 3bnd-jf 观察到的“背光参数重写”是哪条路径

分析判读（有 3bnd-jf 文件读数与 3bnd-je 的栈记录/反汇编依据）：

1. **`RBFBBlParmUpdates +1`**：走 `RBAMDBacklightParams::doUpdate()`。调用链来自 `IOFramebuffer::doSetup()` → `setupForCurrentConfig()` → `doSetDisplayMode()` → `deliverDisplayModeDidChangeNotification()` → `framebufferEvent()` → `IODisplay::doUpdate()`（`docs/JOURNAL.md` 2y1 boot 251 的 panic 栈已证实这条链会调用我们的 `doUpdate`）。这一步只是重新发布字典，**不是硬件写**。
2. **`IOFramebufferParameterHandler::displayModeChange` 会整体替换 `IODisplayParameters`**：它按 FourCC 属性（`brig`、gamma、`vblm`）生成新字典；我们的 `doUpdate()` 再把三个全名键按当前芯片值补回（`docs/JOURNAL.md` 2y1 记载 “displayModeChange replaces the whole property … our key would be dropped on every mode change”）。注意这会形成“先丢全名键、再由 `doUpdate()` 补回”的时序窗口（见 3.3 C2）。
3. **`RBFBBlParmSets +8` / `RBFBBlSets +9` / `RBFBBlHistCount +9`**：这 9 条来自外部客户端通过 `doIntegerSet()` 的写入（1 条 `brightness`、7 条 `linear-brightness`、1 条被拒绝的 `usable-linear-brightness`），不是 `doUpdate()` 自己产生的。证据：`doIntegerSet()` 路径才会 `blParmSets++`、`blHistRecord()` 和 `blSetLevel()`；`doUpdate()`/`publish()` 只读芯片（`blGets++`）。3bnd-jf 在 100% 时这些写入的 `asked` 全部等于当前值 24576，符合“模式切换后 CoreBrightness/显示层重新同步当前亮度”的形态，不是 fade。
4. **`RBFBBlGets +11`**：来自 `publish()` 和成功的 `doIntegerSet()` 里 `blCurrentLevel()` 的实时寄存器读；`RBFBGammaCalls` 为 0，说明没有走 gamma 路径。
5. 当前项目不支持睡眠；`kConnectionPower`/`fbslEvent()`/`blSleepWrite()` 不参与本问题的切换路径（本阶段亦未依赖睡眠）。

### 3.3 “菜单栏 100% 而实际/滑块 30%”的可能来源（均为待验证候选，非结论）

先明确两个可观测事实（用户实测）：**实际面板亮度**和**系统设置滑块**仍是约 30%，**仅菜单栏/控制中心显示 100%**。当前构建的 `publish()` 已把三个全名键都设为 `blCurrentLevel()`（3bnd-ek，`RBAMDBacklightParams.cpp:248-263`），因此在读取字典前不能断定是驱动写错值还是消费者读错源。

| 编号 | 候选机制 | 代码/历史依据 | 可检验判据（见第 4 节） |
|---|---|---|---|
| C1 | **CoreBrightness 在切换后回写了一个偏大的值（可能 100%/接近满值）**；实际被后续写回 30% 或该次写入失败/未生效 | `linear-brightness` 是 CoreBrightness 实际写键（`docs/JOURNAL.md` 2y2 boot 253）；3bnd-jf 每次切换都出现 1+7 条 `linear-brightness` 写入 | `RBFBBlHistRing` 新增条目若出现 `asked` 明显高于基线且 `applied=asked`，说明驱动确实被写入过更高值；若 `applied=0xFFFFFFFF`，说明被拒绝。若所有新增 `asked≈基线值`，则 100% 未经过驱动写入路径。 |
| C2 | **模式切换瞬间 `IODisplayParameters` 被整体替换，全名键短暂缺失，某个消费者按默认最大值（100%）显示并缓存** | `docs/JOURNAL.md` 2y1：`displayModeChange` 整体 `setProperty` 替换字典，只保留 FourCC；我们的全名键靠 `doUpdate()` 重新 `publish()`；`doUpdate()` 之后才恢复 | 切换后立即（约 0.5 s）与 10 s 后分别抓 `AppleBacklightDisplay` 的 `IODisplayParameters`：若早期缺 `brightness`/`linear-brightness`/`usable-linear-brightness` 或某键为 65536、10 s 后恢复为 30%，支持该候选；若 10 s 后三键仍为基线值而菜单栏仍 100%，则 / 支持消费者缓存（C4）。 |
| C3 | **`usable-linear-brightness` 语义/旧行为**：历史构建曾把它固定在 `RB_BL_LEVEL_FULL`（65536），当前 3bnd-ek 已改为当前值；若某消费者把“能力上限”当作“当前亮度”，或在切换期间读到缺失/上限值，会显示 100% | `docs/JOURNAL.md` 3bnd-ei/3bnd-ek（boot 759：`usable-linear-brightness` 65536，其他键 20480；随后 3bnd-ek 修为同 `level`） | 记录切换前后 `IODisplayParameters` 中三个键各自的值，尤其 `usable-linear-brightness`；同时看 `RBFBBlParmSetsUsable`（每次切换 +1，按设计拒绝）与对应 hist key=3 的 `asked`。若只有这个键为 65536 或为 100% 对应值，则是本候选。 |
| C4 | **菜单栏/控制中心读取的不是我们发布的字典**（CoreBrightness 自己的缓存/BrightnessSystemClient，按显示或模式存储），切换后缓存回到 1.0；系统设置滑块读的是 `IODisplayParameters` | `docs/JOURNAL.md` 2y2：亮度 UI 经 CoreBrightness（`BrightnessSystem`/`BrightnessSystemClient`）写 `linear-brightness`；`linear-brightness` 字符串也出现在 CoreDisplay。驱动只写 `IODisplayParameters`，无法控制 CoreBrightness 内部缓存 | 若切换 10 s 后 `brightness`、`linear-brightness`、`usable-linear-brightness` 全部为基线 30% 值，`RBFBBlHistRing` 新增条目 `asked≈基线`，但菜单栏仍 100%：则问题在驱动之外的消费者缓存（C4）；可用统一日志观察 `corebrightnessd`/`WindowServer`/`ControlCenter`，并试系统设置里重新拖动滑块后菜单栏是否恢复。 |
| C5 | **切换时 `blSetLevel()` 被门控拒绝（PWM 寄存器瞬时不可用）**，实际保持 30%，但发起写 100% 的客户端仍按请求显示 | `blGate()` 失败时不写寄存器，`doIntegerSet()` 记 `blParmSetFails++` 与 hist `applied=0xFFFFFFFF`（`RBAMDBacklightParams.cpp:323-326`） | 查 `RBFBBlParmSetFails`、`RBFBBlRefuse`、`RBFBBlDeadReads` 及 ring 中 `applied=0xFFFFFFFF` 的条目；若存在 `key=2` 的 `asked=高值 / applied=拒绝`，支持本候选。 |
| C6 | **scale/单位假设不一致**：驱动把 `linear-brightness` 与 `brightness` 都按 `[0,65536]` 原始等级发布，若某个 UI 按感知曲线换算，可能在边界显示失真 | `RBAMDBacklightParams.cpp:230-247` 注释明确 “scale 是假设”；但 3bnd-jf 与 2y2 显示同一键能驱动滑块，当前用户现象是“切换后从 30% 变成 100%”的阶跃，不像纯曲线误差 | 以同一 boot 切换前后的同一键数值与视觉值对比；纯 scale 问题不会只在切换后出现，且不会伴随某键从基线跳变到 65536。低优先级。 |

**当前最需要区分的是 C1（驱动收到的写入值）、C2/C3（字典值/键缺失）、C4（驱动外消费者缓存）**。它们由第 4 节同一组只读采集即可区分；本阶段不预设结论。

## 4. 只读采集步骤（用户执行；不需要 sudo、不改 boot-args、不改代码）

> 前提：保持当前 `-rbgpufb3defer` 默认构建，不安装/卸载、不改参数。所有命令仅读取 ioreg/日志并写 `/tmp`。若命令找不到属性名，请以 `ioreg -l -w0 -c RBAMDFramebuffer | grep -i brightness` 实际输出为准。

### 4.0 记录构建身份（只读）

```sh
kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
  --show-kext-uuids | grep -i RBAMDFramebuffer
ioreg -l -w0 -c RBAMDFramebuffer | grep -E \
  'RBFBBlBuiltIn|RBFBBlArmed|RBFBBlReady|RBFBBlParmArmed|RBFBBlParmSetDisplays|RBFB3DeferArmed'
```

期望 UUID 仍为 `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（或记录实际值，避免把不同构建的数据混判）。

### 4.1 切换前：1440x900，亮度约 30%

1. 在“系统设置 → 显示器”确认当前为 1440x900；把亮度滑块调到约 30%，等 2 秒让面板稳定。
2. **目视记录**（写进笔记）：菜单栏/控制中心显示的亮度百分比、系统设置滑块百分比、面板目视亮度。
3. 抓驱动键（基线）：

```sh
ioreg -l -w0 -c RBAMDFramebuffer | grep -E \
  'RBFBBl(ParmSets|ParmSetsPerc|ParmSetsLin|ParmSetsUsable|ParmUpdates|ParmSetFails|ParmLastAsked|ParmPublished|ParmPublishFails|ParmNoDict|Sets|Gets|LastLevel|LastCount|Readback|HistCount|HistRing|HistFirst|Floor|Refuse|DeadReads)|RBFBModeLastAsked|RBFBSwitchSeq' \
  | tee /tmp/rb-bright-before-1440.txt
```

4. 抓显示字典（原始完整输出，便于事后检索）：

```sh
{
  ioreg -l -w0 -c AppleBacklightDisplay
  ioreg -l -w0 -c AppleDisplay
} | tee /tmp/rb-bright-display-before-1440.txt
```

5. 从上面文件确认 `IODisplayParameters` 中 `brightness`、`linear-brightness`、`usable-linear-brightness` 的 `value`/`min`/`max`，以及 `brig`（如存在）和 `fade-time*`。**记录三个键各自的基线原始数值**（不要只记百分比；`100%` 在该驱动尺度上不一定是 65536——3bnd-jf 在用户称 100% 时读到的是 24576）。

6. （可选但推荐）空闲对照：不做任何操作等 10 秒，再抓一次 3、4 的命令到 `-idle1` 文件；用于排除后台周期性写入。

### 4.2 切换到 1600x1000，等待 10 秒

1. 仅在“系统设置 → 显示器”切换一次到 1600x1000；不要动亮度滑块。
2. **切换后立即**（可选，约 0.5 秒内）抓一次显示字典到 `/tmp/rb-bright-display-after-1600-early.txt`（用来观察 C2 的全名键短暂缺失/替换）。
3. 等 **10 秒**后，重复 4.1 的第 3、4 步，保存为：
   - `/tmp/rb-bright-after-1600.txt`
   - `/tmp/rb-bright-display-after-1600.txt`
4. 再次目视记录：菜单栏、系统设置滑块、实际面板亮度（三个值分别记录）。

### 4.3 解码 `RBFBBlHistRing`（只读，Python 3）

```sh
python3 - <<'PY'
import re, struct, subprocess
out = subprocess.check_output(
    ["ioreg", "-l", "-w0", "-c", "RBAMDFramebuffer"], text=True)
cnt = int(re.search(r'"RBFBBlHistCount"\s*=\s*(\d+)', out).group(1))
blob = re.search(r'"RBFBBlHistRing"\s*=\s*<([0-9a-fA-F]+)>', out).group(1)
b = bytes.fromhex(blob)
names = {1: "brightness", 2: "linear-brightness", 3: "usable-linear-brightness"}
for n in range(max(0, cnt - 32), cnt):
    ms, key, asked, applied = struct.unpack_from("<IIII", b, (n % 32) * 16)
    ap = "DECLINED" if applied == 0xFFFFFFFF else str(applied)
    print(f"n={n} slot={n%32} ms={ms} key={names.get(key,key)} "
          f"asked={asked} applied={ap}")
PY
```

同时用 `grep -E 'RBFBBl(LastLevel|LastCount|Readback|ParmSets|ParmUpdates|Gets|HistCount|ParmSetFails)' /tmp/rb-bright-before-1440.txt /tmp/rb-bright-after-1600.txt` 对比前后增量。若只想看字典，可用：

```sh
grep -E 'IOClass|"IODisplayParameters"|"brightness"|"linear-brightness"|"usable-linear-brightness"|"brig"|fade-time|fade-style' \
  /tmp/rb-bright-display-before-1440.txt /tmp/rb-bright-display-after-1600.txt
```

### 4.4 可选只读日志（切换前开始抓，避免只看事后）

```sh
/usr/bin/log show --last 2m --style compact \
  --predicate '(process == "WindowServer" OR process == "corebrightnessd" OR process == "ControlCenter" OR process == "SystemUIServer")' \
  | grep -iE 'brightness|linear|display|mode|backlight' \
  > /tmp/rb-bright-log.txt
```

注意统一日志过滤可能静默丢行；无命中不等于未发生。

### 4.5 判读表（与空闲对照比较；以“同一键前后数值”为准，不预设 100%==65536）

| 观测 | 分析判读 | 下一步 |
|---|---|---|
| 10 s 后 `brightness`/`linear-brightness`/`usable-linear-brightness` 三者都等于切换前基线；`RBFBBlHistRing` 新增条目 `asked`/`applied` 都约等于基线；`RBFBBlLastLevel`、`LastCount`、`Readback` 与基线一致 | 驱动内部状态一致在 30%；菜单栏 100% 不在驱动发布的字典里 → 支持 **C4**（CoreBrightness/ControlCenter 缓存）或切换瞬间缓存了 100% | 看 early 字典、统一日志；记录重新拖动滑块后菜单栏是否恢复；不改代码 |
| early 字典中 `brightness`/`linear-brightness`/`usable-linear-brightness` 缺失或某键为满值（如 65536），10 s 后恢复为基线；菜单栏仍 100% | 支持 **C2/C3**：`displayModeChange` 整体替换字典后短暂窗口/误读，消费者缓存了错误默认值 | 继续用 0.5 s 间隔抓字典至 10 s，确认缺失/满值窗口；修复方向仅考虑在 `doUpdate()`/模式切换后重新 `publish()`（只读当前芯片值，无新硬件写） |
| 10 s 后某键仍为满值或显著高于基线（例如 `usable-linear-brightness=65536`，其他键为基线） | 字典本身不一致 → **C3**（键语义/消费者选键）或 `publish()` 未覆盖；需要说明哪一键、值是多少 | 对照 3bnd-ek 代码与 3bnd-jf 旧值；下一步再评估 `publish()` 同步，不先改代码 |
| `RBFBBlHistRing` 新增 `key=2` 条目 `asked` 显著高于基线且 `applied=asked`（例如 65536） | 驱动确实在切换时被写入过更高亮度（**C1**）；若实际始终 30%，需看后续是否有 `asked≈基线` 的条目/多次读写顺序，或确认视觉瞬时变化 | 记录每条 ms 时间线；再评估是否需要在重配置期间保护用户亮度，不凭此直接改 |
| `RBFBBlHistRing` 新增条目 `asked` 高于基线但 `applied=0xFFFFFFFF`，或 `RBFBBlParmSetFails` 增加 | 写入被门控拒绝（**C5**）；客户端可能仍按请求显示 100%，面板保持 30% | 查 `RBFBBlRefuse`/`RBFBBlDeadReads`/`RBFBBlDeadReads` 与失败时刻；记录后评估 |
| 空闲对照期间 `HistCount`/`ParmSets`/`ParmUpdates` 自己增长 | 不是切换导致（后台 CoreBrightness/自动亮度），不能归因于切换 | 重做对照或排除该时段；记录对照差值 |
| `RBFBBlParmUpdates` 不增加或 `HistCount` 不增加 | 该切换没有触发参数重新同步路径（或采集太晚/太早） | 重采 early/10 s 两份；确认实际切换动作和构建 UUID |

### 4.6 回滚 / 恢复说明

- 本采集**只读**：不改 boot-args、不加载/卸载 kext、不改代码、不写寄存器。
- 若 1600x1000 出现异常，直接在“系统设置 → 显示器”切回 1440x900；若亮度视觉变化，拖动亮度滑块回到期望值即可（会走既有 `linear-brightness`/`blSetLevel` 路径）。
- 没有需要清理的系统改动；`/tmp/rb-bright-*.txt` 可按需保留或删除。当前项目不支持睡眠，本步骤也不涉及睡眠/唤醒。

## 5. 最小安全修复方向（仅建议，未实施）

1. **优先由数据决定，不先改代码**：
   - 若判读为 **C2/C3（字典短暂缺失/键值错误）**：最小方向是在模式重配置完成后重新确保 `RBAMDBacklightParams::publish()` 以当前 `blCurrentLevel()` 重发三个全名键（并核对 `displayModeChange` 替换字典的时序，必要时在通知之后补一次发布）。这条路线**只调用现有发布路径、不新增硬件寄存器写**；但它仍属于 3bnd 之后的驱动改动，需总指挥批准并重新构建/实机验证。
   - 若判读为 **C4（CoreBrightness 缓存）**：驱动无法直接写 CoreBrightness 缓存；不要为了“显示对齐”去伪造 `usable-linear-brightness=65536` 或争写背光。应先记录，必要时用用户态重设亮度恢复显示，再评估是否属于 macOS 已知行为。
   - 若判读为 **C1/C5（切换期间错误/被拒绝的 100% 写入）**：先查清客户端来源与失败原因；不要在切换路径盲目重写背光，也不要依赖睡眠/唤醒路径（本项目不支持睡眠）。
2. **写集确认**：
   - 背光 PWM 写（`BL_PWM_CNTL`/`BL_PWM_LOCK`）在历史上已由 2xs/2y* 阶段使用（`RBAMDFramebufferBacklight.cpp`、`rb_dcn_deny.h` 允许列表），**本次诊断不需要新增任何硬件写**。
   - 但 `docs/local/README.md` 第 167-168 行的当前 B3 写集说明“不写 … 背光”；若后续修复要在切换路径增加 `blSetLevel()` 重写（即便用已有寄存器），属于超出当前 B3 写集的变更，**需要总指挥明确批准**。仅修正 `publish()`/字典同步而不新增寄存器写入，则不需要扩展硬件写集，但同样需要单独阶段与批准。
3. **明确不做**：不改睡眠路径、不改 `RB_BL_LEVEL_FLOOR`、不把 `usable-linear-brightness` 写入口打开、不先命名/实现任何新 boot-arg、不宣称已修复。

## 6. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | 未运行（本阶段无源码/测试改动） | N/A |
| break-it | N/A | N/A |
| fbkext 构建 | 未构建（只读分析） | N/A |
| 静态核对 | 阅读 `RBAMDBacklightParams.cpp`、`RBAMDFramebuffer.cpp`、`RBAMDFramebufferBacklight.cpp`、`RBAMDFramebufferVBL.cpp`、`rb_blhist.h`、`rb_backlight.h` 与 3bnd-je/jf 报告/JOURNAL | 已核对；本报告引用的行号以基线 `932eb65` 为准 |

未做任何实机读取；本阶段不声称任何新读数或修复效果。

## 7. 实机/用户验证

- 用户提供读数（转述）：1440x900 约 30% 亮度切换到 1600x1000 后，实际亮度约 30%、系统设置滑块约 30%、菜单栏/控制中心 100%。无新的 ioreg/日志文件可供本阶段复核。
- 已有对照：3bnd-jf 的 100% 亮度只读实验 6 份文件，显示切换时只有同值重写（`asked=applied=24576`）、无 fade、`RBFBGammaCalls=0`。
- 未验证项：第 3.3 节各候选（C1–C6）尚未用第 4 节采集区分；菜单栏 100% 是驱动字典值、消费者缓存还是时窗可见，目前不能定论。

## 8. 风险与遗留

- **未闭合问题**：
  1. 缺少用户 30% 亮度场景的 `ioreg`（切换前/后驱动键 + 显示字典 + hist 解码），无法判定 100% 是否来自 `linear-brightness` 写入、某键字典值，还是 CoreBrightness 驱动外缓存。
  2. 切换后 `IODisplayParameters` 的短暂缺失窗口（`displayModeChange` 整体替换 → `doUpdate()` 补回）只是从 2y1 历史栈与代码推得，尚未在校验时间点实测。
  3. `100%` 在本驱动尺度中的原始值不能预设为 65536；3bnd-jf 在用户称 100% 时 `asked=24576`，应使用相对基线判读。
  4. 菜单栏/控制中心与系统设置滑块分别读取哪个键/哪一层缓存，仓库内没有其实现源码，只能通过上述 ioreg/日志实验作行为推断。
- **回滚路径**：无代码/硬件改动，无需回滚；采集步骤见 4.6。
- **需要总指挥/用户决定的事项**：
  1. 让用户按第 4 节执行一次只读采集（尤其 early + 10 s 字典与 `RBFBBlHistRing` 解码），回收结果后再定候选。
  2. 若数据指向 `publish()`/字典同步问题，是否另开阶段实施“切换后只读当前芯片值重发三键”的最小修复（不扩展硬件写集，但要批准驱动改动）。
  3. 确认当前 B3“不写背光”的写集边界是否覆盖后续任何亮度同步代码；背光 PWM 写虽为历史已有，但不得默认纳入 B3。

## 9. 子代理结论

- 是否达成阶段目标：是。已完成静态梳理（接收/保存/发布与切换时重写路径）、列出菜单栏 100% 与滑块 30% 的可检验候选、给出只读采集与解码步骤及判读表；未改源码/测试/硬件，未执行用户操作。
- 是否可进入下一阶段：可进入“用户只读采集”下一步；在拿到 30% 场景的驱动键/字典/hist 读数前，不申请修复实现，也不宣称问题已修复。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
