# 子代理执行报告 — 亮度热键实验与开机最高亮度运行时分析（3bnd-ji）

## 1. 任务与阶段

- 阶段：3bnd-ji（阶段 3：分析用户 2026-12-29 在“切换分辨率后菜单栏 100%”状态下按一次“亮度减”的 HistRing 采集，以及“现在的 Radeonized 加速每次开机都是最高亮度”的补充）
- 基线提交：`b8f0ea5`
- 分支：`wujie14-680m`
- 输入数据：
  - `/tmp/rb-bright-key.txt`（热键后采集；4 行；`RBFBBlHistCount=1027`、`RBFBBlLastLevel=19280`、`RBFBBlLastCount=18828`、`RBFBBlHistRing` 32 条）
  - 对照：`/Users/monoku/Desktop/亮度调整.txt`（3bnd-jh 同 boot 三段采集）与 `docs/local/hidpi-b3-switch-brightness-sync-runtime-report.md`（3bnd-jh）、`docs/local/hidpi-b3-mode-fade-runtime-report.md`（3bnd-jf）
- 对应文档：
  - `docs/local/hidpi-b3-switch-brightness-sync-diagnosis-report.md`（3bnd-jg，C1–C6 候选）
  - `docs/local/hidpi-b3-switch-brightness-sync-runtime-report.md`（3bnd-jh，C4a/C4b 区分实验）
  - `docs/local/subagent-report-template.md`
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：下文明确区分「用户实机观测」「文件实测读数」「分析判读」。所有修复方向均为建议，不是已实施的修复。

### 1.1 用户实机观测（由总指挥转述，2026-12-29）

- 在 1440x900 下把亮度调到约 30%，切到 1600x1000 后菜单栏显示 100%。
- 不拖滑块，直接按一次“亮度减”快捷键后**屏幕瞬间最亮，然后降了一格亮度**；立即采集 `/tmp/rb-bright-key.txt`。
- 随后在系统设置里拖动滑块，菜单栏亮度也随之降了（即同步恢复）。
- 补充：**现在的 Radeonized 加速，每次开机都是最高亮度**。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-brightness-sync-runtime2-report.md` | 新增本报告（按要求不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-ji 条目并提交 | 否 |

未改动源码/测试；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`；未提交 `/tmp/rb-bright-key.txt` 或桌面文件；未改动 `docs/local/README.md`。

## 3. 输入文件与独立解码（文件实测读数 + 分析判读）

### 3.1 文件内容

`/tmp/rb-bright-key.txt` 共 4 行：

| 行 | 键 | 值 |
|---:|---|---:|
| 1 | `RBFBBlLastCount` | 18828 |
| 2 | `RBFBBlHistRing` | 512 字节（32 条 × 16 字节） |
| 3 | `RBFBBlLastLevel` | 19280 |
| 4 | `RBFBBlHistCount` | 1027 |

文件只包含这四个键；**没有** `RBFBBlHistFirst`、`RBFBBlLevel0`、`RBFBBlParm*`、`RBFBBlRefuse`/`ParmSetFails` 或构建 UUID。因此本文件只能证明 HistRing/LastLevel/LastCount 的写入历史，不能单独证明计数组件/当前字典/客户端状态。

### 3.2 解码方法与校验（文件实测读数）

- 格式来自 `src/common/rb_blhist.h:36-41,69-79`：每条 16 字节，小端 4×u32：`ms`（uptime 毫秒）、`key`（1=`brightness`，2=`linear-brightness`，3=`usable-linear-brightness`）、`asked`（客户端请求值）、`applied`（实际写入的限幅值；`0xFFFFFFFF`=拒绝/未生效）。
- 第 n 条写在 `ring[n % 32]`；`HistCount=1027` 表示已记录 0..1026，环内为 **n=995..1026** 共 32 条：n=995 在 slot 3，n=1023 在 slot 31，n=1024 在 slot 0，n=1026 在 slot 2。下次写入位置为 slot 3。
- 独立 Python 解码复核结果与总指挥给出的摘要一致；`asked/applied=24576/24000` 的换算与 3bnd-jf 已知值一致，旧 flash 段 `5120` 正好是 `RB_BL_LEVEL_FLOOR`（`0x1400`，`src/common/rb_backlight.h:112`），说明字段/字节序解读正确。

### 3.3 Ring 全量解码（文件实测读数）

| n | slot | ms | key | asked | applied | 备注 |
|---:|---:|---:|---|---:|---:|---|
| 995 | 3 | 17958382 | 2 linear | 24576 | 24576 | 段1 起点 |
| 996 | 4 | 17958541 | 2 linear | 20480 | 20480 | −4096 |
| 997 | 5 | 17958692 | 2 linear | 16384 | 16384 | −4096 |
| 998 | 6 | 17958858 | 2 linear | 12288 | 12288 | −4096 |
| 999 | 7 | 17959008 | 2 linear | 8192 | 8192 | −4096 |
| 1000 | 8 | 17959169 | 2 linear | 4096 | 5120 | 限幅到 floor |
| 1001 | 9 | 17959326 | 2 linear | 0 | 5120 | 限幅到 floor |
| 1002 | 10 | 17960578 | 2 linear | 4096 | 5120 | 仍为 floor |
| 1003 | 11 | 17960853 | 2 linear | 8192 | 8192 | +4096 |
| 1004 | 12 | 17961105 | 2 linear | 12288 | 12288 | +4096 |
| 1005 | 13 | 17961305 | 2 linear | 16384 | 16384 | +4096 |
| 1006 | 14 | 17961463 | 2 linear | 20480 | 20480 | +4096 |
| 1007 | 15 | 17961621 | 2 linear | 24576 | 24576 | 段1 终点 |
| 1008 | 16 | 19710689 | 1 brightness | 24576 | 24576 | 段2 起点 |
| 1009 | 17 | 19710690 | 2 linear | 24576 | 24576 | |
| 1010 | 18 | 19710690 | 3 usable | 24576 | DECLINED | 按设计拒绝 |
| 1011 | 19 | 19710737 | 2 linear | 24576 | 24576 | |
| 1012 | 20 | 19710838 | 2 linear | 24576 | 24576 | |
| 1013 | 21 | 19711759 | 2 linear | 24576 | 24576 | |
| 1014 | 22 | 19712734 | 2 linear | 24576 | 24576 | |
| 1015 | 23 | 19713539 | 2 linear | 24576 | 24576 | |
| 1016 | 24 | 19714520 | 2 linear | 24576 | 24576 | 段2 终点 |
| 1017 | 25 | 19717563 | 2 linear | 19280 | 19280 | 单独一条，−5296 |
| 1018 | 26 | 19863999 | 1 brightness | 19280 | 19280 | 段3 起点 |
| 1019 | 27 | 19864000 | 2 linear | 19280 | 19280 | |
| 1020 | 28 | 19864000 | 3 usable | 19280 | DECLINED | 按设计拒绝 |
| 1021 | 29 | 19864038 | 2 linear | 19280 | 19280 | |
| 1022 | 30 | 19864111 | 2 linear | 19280 | 19280 | |
| 1023 | 31 | 19865061 | 2 linear | 19280 | 19280 | |
| 1024 | 0 | 19866023 | 2 linear | 19280 | 19280 | |
| 1025 | 1 | 19866819 | 2 linear | 19280 | 19280 | |
| 1026 | 2 | 19867850 | 2 linear | 19280 | 19280 | 段3 终点 |

### 3.4 四段的时间与形状（文件实测读数 + 分析判读）

| 段 | 条目 | 时间（ms，uptime） | 时长 | 内容 | 分析判读 |
|---|---|---:|---:|---|---|
| 1 | n=995..1007（13 条） | 17958382→17961621 | 3.239 s | key2 24576→20480→…→5120（asked 0/4096 被 floor 限幅）→…→24576 | uptime 约 4h59m；不是开机（3bnd-jf 开机 ramp 在 ms≈42555），不是本次热键；是早先某次显示事件的“降到底再回升”ramp/过渡，终点 24576 |
| 2 | n=1008..1016（9 条） | 19710689→19714520 | 3.831 s | key1×1、key2×7、key3 拒绝×1，全部 asked=applied=24576 | 与 3bnd-jf/3bnd-jh 切换后“9 条重配置同步”签名逐项一致；在热键窗口之前（距段1 约 29.15 min），最可能是本次切到 1600 后 CoreBrightness 的重同步；值 24576 即 3bnd-jf 中用户称为 100% 的 level |
| 3 | n=1017（1 条） | 19717563 | — | key2 19280/19280 | 距段2 末条 3.043 s；单条线性写入，形态与按一次“亮度减”一致；相对 24576 降 5296 |
| 4 | n=1018..1026（9 条） | 19863999→19867850 | 3.851 s | key1×1、key2×7、key3 拒绝×1，全部 19280 | 距 n=1017 约 146.436 s（2.44 min）；又是一次 9 条重同步（与切换签名相同），不是滑块逐格 ramp（3bnd-jh 基线中滑块拖动是连续 key2 ramp，见第 5 节） |

- 整个 32 条范围内**没有 65536**、**没有 >24576**、没有 key1/key2 的失败或拒绝（唯一 `applied=0xFFFFFFFF` 是按设计拒绝的 key3，asked=24576/19280）。
- `RBFBBlLastLevel=19280`、`RBFBBlLastCount=18828`，与 3bnd-jf 的 24576→24000 换算一致（19280/24576=0.7845，18828/24000=0.7845）。按 65536 满量程算 19280≈29.42%；但**不能**把 UI 百分比与 raw 简单线性对应（已知 3bnd-jf 用户称 100% 时 raw=24576，3bnd-jh 约 30% 时 raw=19778），本报告只按 raw 值和行为判读。

## 4. 热键前后的写入值与顺序（分析判读）

按第 3 节的时间线与用户描述，最自然的对应是：

1. **段 2（n=1008..1016，全部 24576）**对应切换分辨率后的 CoreBrightness 重同步（或由随后的热键动作触发的重同步）：驱动被实际要求写了 9 次 24576。与 3bnd-jh 不同，这次写入值就是“100%”档（24576），所以面板会真正到最亮；这解释了“瞬间最亮”——不是 UI 假象，驱动/硬件确实收到了 24576。
2. **n=1017（key2 19280）**是随后的一次单条线性写入，相对 24576 降 5296，对应“亮度减”快捷键的**降一格**。
3. **段 4（n=1018..1026，全部 19280）**是更晚的又一次 9 条重同步（end 19867850），值与当前 19280 相同，重写不改变亮度；结合用户“随后拖动滑块，菜单栏同步恢复”，它可能对应那次滑块/状态重同步，也可能是另一次 CoreBrightness 重配置。

**证据边界/时序保留**：

- 段 2 末条与 n=1017 相差 3.043 s（段 2 首条到 n=1017 为 6.874 s）；仅凭 ring 不能证明段 2 的触发者是“切换”还是“热键按下时 CoreBrightness 先同步 100% 再减一格”。两种读法都得到同一顺序：**先写 24576（最亮），再写 19280（降一格）**。
- 文件包含段 4（截至 uptime 19867850），比 n=1017 晚 146.436 s；如果段 4 是用户后续拖动滑块产生的，那么文件实际是在滑块之后才被覆盖/写入，而不是严格在按热键后“立即”采集。按文件内容我们只能记录这一事实，不能假定采集时刻。
- 段 1（17958 s 的 down-then-up ramp）早于本次动作约 29 min，且形态是 13 条 key2 渐变而不是本次的 9 条重同步；它说明这台机器上还存在别的会写 key2 的 fade/过渡路径（可能是更早的一次显示切换/配置），但不参与本次热键解释。

## 5. 与 3bnd-jh 的差异（文件实测读数 + 分析判读）

| 项目 | 3bnd-jh（`亮度调整.txt`） | 3bnd-ji（`/tmp/rb-bright-key.txt`） |
|---|---|---|
| 切换后重同步 9 条的 asked/applied | **全部 19778**（约 30%） | **全部 24576**（3bnd-jf 用户称为 100%） |
| 切换后 `LastLevel` | 19778（`LastCount` 19314） | 之后被热键降到 19280（`LastCount` 18828） |
| 面板/滑块 | 面板约 30%、系统设置滑块约 30% | 面板先到最亮（24576），热键写入 19280；随后滑块同步恢复 |
| 菜单栏 | 100% | 100% |
| 是否出现 100% 的驱动写入 | **没有**（无 >19778、无 65536；切换期间所有写入 19778） | **有**（段 2 的 9 条 24576；另段 4 与单条 19280） |
| `HistFirst` 启动期 | 8 条 key1/key2 全 65536（接受）、key3 拒绝 | 本次文件未采集 |
| `RBFBBlLevel0` | 65536（桌面文件 5487 行等快照） | 本次文件未采集 |
| 构建 UUID/客户端 | 未记录 UUID；System Settings 持 shared user client | 未记录 |

**差异判断**：

- 3bnd-jh 的 100% **没有经过驱动写入路径**（切换的 9 条都是 19778）；因此那一次更符合“UI/消费者缓存显示 100%，驱动保持 30%”（C4a 类，或写入后又被重置）。3bnd-ji 的这次，驱动**确实收到了 24576**，并且热键的单条写入从 24576 降到 19280，因此本次运行**最符合 C4b**：CoreBrightness 在显示重配置/该状态下把内部值当作 1.0，重新把 100% 下发到驱动，热键从 1.0 起步。
- 两次 run 的前置条件可能不同，但本数据不足以确定是哪一项。仅能列出证据内可见的差别：
  - 3bnd-jh 的基线 ring 最后 32 条是用户调暗的 key2 ramp（23204→19778，ms 17674617–17675655，约 1.04 s，形态像连续滑块拖动）；3bnd-ji 之前的最后记录是段 1 的 down/up fade（终点 24576），本次 32 条内**没有**看到切前把亮度设到 30% 的写入（可能发生在更早、已被 ring 覆盖，或经不记 hist 的 `'brig'` 路径）。因此不能确认两次“30% 是怎么设的”一致。
  - 是否在设置 30% 后重启过、切换前 System Settings 是否打开、切换方向/次数、CoreBrightness 持久状态、运行构建 UUID、统一日志均未知。
- 结论边界：**不能用“CoreBrightness 总是在切换时重置 100%”解释两次 run**；只能确认 3bnd-ji 这一次的 CoreBrightness 确实下发了 24576，而 3bnd-jh 那一次没有。C4b 在本次证据最强，但触发条件仍需对齐实验（同 boot、同设 30% 方式、同滑块/热键顺序）才能定论。
- 关于“是不是 C4b 而非 C4a”：本次驱动实际写入了 24576，菜单栏 100% 与驱动值一致，所以不是“只有 UI 缓存显示 1.0 而写入仍从 30% 起”的 C4a；写入值从 100% 起，支持 C4b。但驱动本身只是忠实执行客户端请求，**不能据此认定驱动有错**。

## 6. “开机总是最高亮度”事实核对（用户观测 + 代码/历史文件实测读数 + 分析判读）

### 6.1 用户观测

- 总指挥转述（2026-12-29）：现在的 Radeonized 加速，每次开机都是最高亮度。本次任务未提供新的重启采集，`/tmp/rb-bright-key.txt` 也不是开机采集（ring 只覆盖 uptime 约 5h 的 995..1026 条）。

### 6.2 静态代码事实（实测读数）

| 事实 | 位置 | 结论 |
|---|---|---|
| 驱动初始化只读固件留下的 PWM 电平 `blLevel0`，不写背光 | `src/fbkext/RBAMDFramebufferBacklight.cpp:314`（`blLevel0 = rb_bl_level_from_pwm(blCntl, blPeriod)`） | 启动时驱动不会自行把亮度设为 max |
| `blLastLevel` 只在 `blWriteDuty()` 里更新（写入时） | `src/fbkext/RBAMDFramebufferBacklight.cpp:525-529` | 没有初始化默认值到 max 的路径 |
| `blSetLevel()` 的全部调用点只有全名键 `doIntegerSet()` 与 `'brig'` connection setter | `src/fbkext/RBAMDBacklightParams.cpp:323`、`src/fbkext/RBAMDFramebuffer.cpp:2521` | 开机要出现亮度写入，必须由客户端（CoreBrightness/OS）调用 |
| `publish()` 每次读芯片当前值并发布，不写硬件 | `src/fbkext/RBAMDBacklightParams.cpp:147-272`（`level = blCurrentLevel()`） | 发布路径不会把面板写亮 |
| `doUpdate()` 只 `blParmUpdates++` + `publish()`，不 `blSetLevel()` | `src/fbkext/RBAMDBacklightParams.cpp:121-130` | 模式重配置本身不写背光 |

### 6.3 历史文件事实（实测读数）

从 `/Users/monoku/Desktop/亮度调整.txt`（3bnd-jh 同一 boot）复核：

- 各快照 `RBFBBlLevel0 = 65536`（例如 5487、20808、36231、51762 行）：固件/启动阶段留给驱动的初始电平就是满量程 65536。
- `RBFBBlHistFirst` 8 条（ms 12481–15630，启动期）：key1/key2 全部 `asked=applied=65536`（被接受），key3 `asked=65536` 被拒绝（`0xFFFFFFFF`）。这说明启动时有客户端（CoreBrightness/OS）经 `doIntegerSet()` 实际写入了 65536。
- 3bnd-jf 的历史 ring 中保留的启动期 ramp 是 ms 42555–43914、key2、28832→24576（约 50 ms 一步）：同样是客户端写入的启动过渡，而不是驱动自己产生的折线。

**分析判读**：从代码看，“驱动初始化默认 max”**没有被支持**；从历史数据看，启动时是固件初始已是满量程，且/或 macOS/CoreBrightness 客户端把 65536 写到驱动（HistFirst 直接记录到了）。因此“每次开机最高亮度”更可能是：(a) 固件/引导画面留下的初始电平就是满量程；以及/或 (b) CoreBrightness 启动时未能恢复上次亮度、按默认 1.0 写出（与本次切换后状态被重置为 1.0 的 C4b 现象同类）。由于没有当前运行构建的新开机采集，**这是待验证假设，不是结论**。

### 6.4 需要用户补采的最小只读项（重启后、未动亮度前）

保持当前构建，不 sudo、不改 boot-args；重启后先不要拖滑块/按亮度键：

```sh
# 1) 驱动侧：Level0 / 前 8 条 / ring / LastLevel / 计数
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBBl(Level0|LastLevel|LastCount|Readback|HistCount|HistFirst|HistRing|Sets|ParmSets|ParmSetsPerc|ParmSetsLin|ParmSetsUsable|ParmUpdates|ParmSetFails|Refuse|DeadReads|ParmLastAsked)' > /tmp/rb-boot-bright.txt

# 2) 显示字典（AppleBacklightDisplay 的 brightness/linear-brightness/usable-linear-brightness 值）
ioreg -l -w0 -c AppleBacklightDisplay > /tmp/rb-boot-display.txt

# 3) 只读查看持久化亮度设置（域/文件是否存在以实际输出为准）
defaults read com.apple.CoreBrightness 2>/dev/null || true

# 4) 记录：菜单栏百分比、系统设置滑块百分比、屏幕肉眼亮度
```

判读准则（分析判读）：

- `HistFirst` 出现 key1/key2 的高值（65536 或 24576）且 `applied=asked` → 客户端在启动时写了最高亮度；结合 `Level0=65536` → 固件初始也为满量程。
- `Level0=65536` 而 `HistFirst` 没有高值写入 → 面板在驱动接管前就是满量程（固件/引导），而不是 CoreBrightness 写入。
- `Level0` 低、`HistFirst` 有界面/客户端写入高值 → CoreBrightness/OS 启动恢复路径写了 100%。
- `defaults read com.apple.CoreBrightness` 有/无当前显示状态的亮度条目、是否与 30% 附近对应 → 判断是否存在“持久化值缺失/被重置为 1.0”。
- 可附加只读日志（非必须）：`log show --last 2m --style compact --predicate 'process == "corebrightnessd"'`（若权限/过滤不可用，不影响上述最小项）。或在用户允许后记录 `kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i RBAMDFramebuffer` 以固定构建身份（只读）。

## 7. 结论与下一步建议

### 7.1 结论（分析判读）

1. **Ring 复核**：`/tmp/rb-bright-key.txt` 32 条完整解码；热键相关写入顺序为：9 条重同步全部 `24576`（段 2）→ 单条 `19280`（n=1017，−5296，“降一格”）→ 稍后 9 条重同步全部 `19280`（段 4）。没有 65536、没有 >24576、没有 key1/key2 拒绝或失败。
2. **本次最可能是 C4b**：CoreBrightness 在显示重配置后把当前状态当作 1.0/100%，经 `doIntegerSet()` 写了 24576，热键从 1.0 起步；驱动忠实执行，无拒绝/失败。不是 C4a（不是只有 UI 显示 100% 而写入仍从 30% 起）——本次驱动确实收到了 24576。
3. **与 3bnd-jh 的差异**：3bnd-jh 切换时 9 条写回全是 19778（30%），100% 只在用户态显示；本次是 24576。两次 run 的前置条件（30% 设置方式、是否重启/打开设置、状态是否一致等）无法从现有数据确定，因此不能把 C4b 断言为无条件规律；只能确认本次有 100% 驱动写入，3bnd-jh 那次没有。
4. **开机最高亮度**：代码不支持“驱动初始化默认 max”；历史数据（`RBFBBlLevel0=65536`、启动期 `HistFirst` 65536 写入）指向固件初始满量程和/或 CoreBrightness 启动时按 1.0 写入；当前缺少重启后的新采集，结论待那组只读数据确认。

### 7.2 下一步建议

- **用户态恢复（可用且不需要驱动改动）**：
  - 切换分辨率后或开机后，若菜单栏/亮度键显示 100%，在系统设置拖动亮度滑块到目标值即可同步（用户本次已观测到“拖动滑块后菜单栏随之下降，同步恢复”）；或按一次亮度减/加键（注意：本次一次“亮度减”从 1.0 先使面板到最亮 24576，再落到 19280，等于先最大再降一格）。
- **驱动侧方案（仅建议，不实现）**：
  - 目前**不建议**改驱动。若要在驱动内“切换/启动后主动同步当前亮度”，现有 `publish()` 已经每次读取芯片当前值并发布；它不能改变 CoreBrightness 自己的 1.0 状态，也无法阻止客户端把 24576 写进来。若驱动强行忽略/改写客户端写入来“纠正”UI，等于伪造值或与 CoreBrightness 争写，违反“不能伪造值、不碰睡眠、不写未批准备份/寄存器”的约束，不可取。
  - 只有未来数据证明存在 C2（`displayModeChange` 后全名键短暂缺失导致消费方回落 1.0）或类似驱动侧时序问题时，才另开经批准阶段考虑“在模式重配置后更早/同步地重新发布当前芯片值”（只读、不新增硬件写）；本次段 2 明确是 CoreBrightness 主动写 100%，不是缺字典的证据。
  - 不做：不写背光切换路径、不改 `BL_PWM_CNTL/LOCK`、不写睡眠/唤醒路径、不伪造 `usable-linear-brightness` 或 65536、不改 min/max、不改 boot-args。
- **建议的下一次只读采集**：第 6.4 节的“重启后未动亮度前”采集（含 `HistFirst`、`Level0`、显示字典、菜单栏/滑块/肉眼值及 `com.apple.CoreBrightness` 只读值），用于闭环“开机最高亮度”；若还关心 C4 触发条件，可按 3bnd-jh 报告 8.3/8.4 补做切换瞬间密集字典采样与统一日志，并记录构建 UUID。

## 8. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | 未运行（本阶段无源码/测试改动） | N/A |
| break-it | N/A | N/A |
| fbkext 构建 | 未构建（只读分析） | N/A |
| 新文件解析 | Python 独立解码 `/tmp/rb-bright-key.txt`（32 条，按 n%32 映射、核对 HistCount=1027/LastLevel=19280/LastCount=18828） | 已完成；与总指挥摘要一致；key3 拒绝为设计行为 |
| 历史文件核对 | Python 解 `/Users/monoku/Desktop/亮度调整.txt` 的 `HistFirst`（8 条 65536 接受、key3 拒绝）并 grep `RBFBBlLevel0`（65536） | 已完成；与 3bnd-jh 报告一致 |
| 静态核对 | `src/common/rb_blhist.h`、`src/common/rb_backlight.h`、`src/fbkext/RBAMDBacklightParams.cpp`、`src/fbkext/RBAMDFramebufferBacklight.cpp`、`src/fbkext/RBAMDFramebuffer.cpp`、`src/fbkext/RBAMDFramebufferVBL.cpp`、`docs/JOURNAL.md` 2y1/2y2/3bnd-ei/3bnd-ek/3bnd-jf/3bnd-jh | 已核对 |

本阶段未做任何实机读取；不声称任何新读数或修复效果。

## 9. 实机/用户验证

- 用户提供读数（转述）：1440x900 约 30% → 切 1600x1000 菜单栏 100%；不拖滑块按一次亮度减后屏幕瞬间最亮然后降一格；随后拖滑块菜单栏同步下降；现在加速下每次开机最高亮度。
- 文件读数（本报告实测）：`/tmp/rb-bright-key.txt` 四段写入见第 3–4 节；最高写 24576，热键单条 19280，后段 9 条 19280；`LastLevel=19280`、`LastCount=18828`；无 65536/无失败拒绝（除 key3）。
- 未验证项：本次“热键后立即采集”与文件包含 146 s 后段 4 的时间差（采集时刻不能严格对应）；段 2 的触发者（切换 vs 热键时同步）无法从 ring 单独区分；3bnd-ji 本次的构建 UUID、切换前后字典、客户端列表未采集；3bnd-ji 新开机数据未采集；C4b 是否为所有切换/开机的普遍规律未确定。

## 10. 风险与遗留

- **未闭合问题**：
  1. 3bnd-ji 与 3bnd-jh 的 100% 写入差异（24576 vs 19778）的前置条件未知；不能断言“总是 C4b”。
  2. 段 4 是滑块的同步还是另一次重配置未定；采集时间线不精确。
  3. 开机最高亮度当前只有用户观测；`Level0=65536` / HistFirst=65536 来自 3bnd-jh 的旧数据，需要当前构建重启后的 `Level0`/`HistFirst` 确认是固件初始还是 CoreBrightness 写入。
  4. `24576` 与 UI 100% 的映射不是 raw/65536 的线性关系（历史已观察到 65536 写入与 24576=100%），本报告不做百分比换算结论。
- **回滚路径**：无代码/硬件改动，无需回滚。用户侧拖滑块/按亮度键即可恢复显示与菜单栏同步。
- **需要总指挥/用户决定的事项**：
  1. 是否让用户按第 6.4 节做一次“重启后未动亮度前”的只读采集（重点 `RBFBBlLevel0`、`HistFirst`、显示字典、`com.apple.CoreBrightness` 只读值）。
  2. 是否需要对齐实验（固定 30% 设置方式/同 boot/同顺序）以判定 C4b 触发条件；在无新证据前不申请驱动侧修改。
  3. 若后续新增诊断，必须仍在已批准写集内；本阶段不申请任何背光/睡眠/寄存器写扩展。

## 11. 子代理结论

- 是否达成阶段目标：是。独立复核 `/tmp/rb-bright-key.txt` 的 32 条 HistRing（正确按 slot=n%32 映射），确认热键相关序列为“9×24576 → 单条 19280 → 9×19280”，解释“瞬间最亮/降一格”对应条目；完成与 3bnd-jh 的差异对比（本次有 100% 驱动写入，3bnd-jh 无）、C4b 倾向判断及证据边界说明；完成开机最高亮度的代码/历史取证与最小只读补采清单；未改源码/测试/硬件。
- 是否可进入下一阶段：可进入“用户重启后只读采集 `Level0`/`HistFirst` + 显示字典 + CoreBrightness 只读值”的下一步；在此之前不建议实现任何驱动修复，不宣称问题已修复。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
