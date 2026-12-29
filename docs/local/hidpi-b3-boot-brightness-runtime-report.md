# 子代理执行报告 — 开机最高亮度运行时分析（3bnd-jj）

## 1. 任务与阶段

- 阶段：3bnd-jj（阶段 3：分析用户重启后、未调整亮度时的只读采集，归因“加速后每次开机都是最高亮度”）
- 基线提交：`1e4fb72`
- 分支：`wujie14-680m`
- 输入数据：
  - `/tmp/rb-boot-bright.txt`（`RBAMDFramebuffer` 的 `RBFBBlLevel0|LastLevel|LastCount|HistCount|HistFirst|HistRing`，6 行）
  - `/tmp/rb-boot-display.txt`（`AppleBacklightDisplay` 的 `IODisplayParameters`，13 行）
- 对应文档：
  - `docs/local/hidpi-b3-switch-brightness-sync-runtime2-report.md`（3bnd-ji，C4b 与开机最高亮度假设）
  - `docs/local/hidpi-b3-switch-brightness-sync-runtime-report.md`（3bnd-jh，切换后 19778 基线）
  - `docs/local/subagent-report-template.md`
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：下文区分「用户实机观测」「文件实测读数」「分析判读」。所有方向均为建议，不是已实施的修复。

### 1.1 用户实机观测（由总指挥转述，2026-12-29）

- 已重启；在**未调整亮度**时采集：菜单栏控制中心、系统设置亮度滑块、面板实际亮度均为 100%。
- 随后用户已降低亮度（不影响本次关机前/开机初态数据）。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-boot-brightness-runtime-report.md` | 新增本报告（按要求不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-jj 条目并提交 | 否 |

未改动源码/测试；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`；未提交 `/tmp` 文件；未改动 `docs/local/README.md`。

## 3. 实现说明与独立复核（文件实测读数）

### 3.1 `/tmp/rb-boot-bright.txt` 标量读数

| 键 | 值 | 分析判读 |
|---|---:|---|
| `RBFBBlLevel0` | 65536 | `blSetup()` 从芯片读到的驱动接管前初始电平，满量程 |
| `RBFBBlLastLevel` | 65536 | 最近一次写入后的 level，等于满量程 |
| `RBFBBlLastCount` | 64000 | 最近一次写入的 PWM count（Level0/LastLevel 按 bit 存在高位，count 为周期内计数值） |
| `RBFBBlHistCount` | 146 | 开机以来经驱动写入历史的总条数（含拒绝） |
| `RBFBBlHistFirst` | 128 字节 = 8 条 | 启动最早的 8 条写入，见表 3.2 |
| `RBFBBlHistRing` | 512 字节 = 32 条 | 最近 32 条写入，n=114..145，见表 3.3 |

文件没有采集 `RBFBBlParmSets*`、`RBFBBlSets`、`RBFBBlReadback`、`RBFBBlRefuse` 或构建 UUID；因此本次只能证明“芯片初始值 + 写入历史”，不能直接给出写入客户端进程名或总成功/失败计数。

### 3.2 `RBFBBlHistFirst` 全量解码（文件实测读数）

格式：每条 16 字节小端 4×u32：`ms`（uptime 毫秒）、`key`（1=`brightness`、2=`linear-brightness`、3=`usable-linear-brightness`）、`asked`、`applied`（`0xFFFFFFFF`=拒绝/未生效；`src/common/rb_blhist.h:36-41`）。

| idx | ms | key | asked | applied | 备注 |
|---:|---:|---|---:|---:|---|
| 0 | 9567 | 1 brightness | 65536 | 65536 | 接受 |
| 1 | 9568 | 2 linear | 65536 | 65536 | 接受 |
| 2 | 9568 | 3 usable | 65536 | DECLINED | 按设计拒绝 |
| 3 | 9582 | 1 brightness | 65536 | 65536 | 接受 |
| 4 | 9583 | 2 linear | 65536 | 65536 | 接受 |
| 5 | 9583 | 3 usable | 65536 | DECLINED | 按设计拒绝 |
| 6 | 10746 | 2 linear | 65536 | 65536 | 接受 |
| 7 | 12764 | 2 linear | 65536 | 65536 | 接受 |

- 启动期（uptime 9.567–12.764 s）出现了两次 key1+key2+key3 组（key3 被拒）及随后两次 key2，全部是 `65536`；**key1/key2 没有被拒绝**。
- 该 1+1+1 的 key 组合，以及 key1/key2 同值重发，与 3bnd-ji 中 CoreBrightness 重同步签名同类（当时是 1×key1 + 7×key2 + 1×key3 拒绝）。客户端进程身份未在文件中记录。

### 3.3 `RBFBBlHistRing` 全量解码（文件实测读数 + 分析判读）

`HistCount=146`，最后一条 n=145 位于 slot `145%32=17`，环内按时间顺序为 n=114..145（slot 18..31、0..17）。以下是按时间排序的全部 32 条：

| n | slot | ms | key | asked | applied |
|---:|---:|---:|---|---:|---:|
| 114 | 18 | 38102 | 2 linear | 65536 | 65536 |
| 115 | 19 | 38126 | 2 linear | 65536 | 65536 |
| 116 | 20 | 38137 | 2 linear | 65536 | 65536 |
| 117 | 21 | 38160 | 2 linear | 65536 | 65536 |
| 118 | 22 | 38171 | 2 linear | 65536 | 65536 |
| 119 | 23 | 38185 | 2 linear | 65536 | 65536 |
| 120 | 24 | 38202 | 2 linear | 65536 | 65536 |
| 121 | 25 | 38213 | 2 linear | 65536 | 65536 |
| 122 | 26 | 38226 | 2 linear | 65536 | 65536 |
| 123 | 27 | 38237 | 2 linear | 65536 | 65536 |
| 124 | 28 | 38268 | 2 linear | 65536 | 65536 |
| 125 | 29 | 38280 | 2 linear | 65536 | 65536 |
| 126 | 30 | 38302 | 2 linear | 65536 | 65536 |
| 127 | 31 | 38327 | 2 linear | 65536 | 65536 |
| 128 | 0 | 38338 | 2 linear | 65536 | 65536 |
| 129 | 1 | 38360 | 2 linear | 65536 | 65536 |
| 130 | 2 | 38371 | 2 linear | 65536 | 65536 |
| 131 | 3 | 38393 | 2 linear | 65536 | 65536 |
| 132 | 4 | 38404 | 2 linear | 65536 | 65536 |
| 133 | 5 | 38426 | 2 linear | 65536 | 65536 |
| 134 | 6 | 38438 | 2 linear | 65536 | 65536 |
| 135 | 7 | 38460 | 2 linear | 65536 | 65536 |
| 136 | 8 | 38473 | 2 linear | 65536 | 65536 |
| 137 | 9 | 38486 | 2 linear | 65536 | 65536 |
| 138 | 10 | 38501 | 2 linear | 65536 | 65536 |
| 139 | 11 | 38513 | 2 linear | 65536 | 65536 |
| 140 | 12 | 38535 | 2 linear | 65536 | 65536 |
| 141 | 13 | 38546 | 2 linear | 65536 | 65536 |
| 142 | 14 | 38570 | 2 linear | 65536 | 65536 |
| 143 | 15 | 38586 | 2 linear | 65536 | 65536 |
| 144 | 16 | 38597 | 2 linear | 65536 | 65536 |
| 145 | 17 | 38618 | 2 linear | 65536 | 65536 |

- 最近 32 条**全部**为 key2、`asked=applied=65536`，从 uptime 38.102 s 到 38.618 s，约 0.5 s 内连续 32 次，间隔约 11–26 ms；没有拒绝、没有低值、没有 key1/key3。
- `HistCount=146` 说明本次开机至少已经发生过 146 次通过驱动接口的亮度写入尝试（含 key3 拒绝）；其中 n=8..113 已被环覆盖，内容未知，但总计 146 次与“开机后客户端反复写 65536”的形态一致。
- 与 `HistFirst` 的 ms 9567–12764 相比，ring 记录的 38102–38618 是稍晚的另一轮连续写入（开机约 38 s）。两者之间的 106 条（n=8..113）不可见；`HistCount=146` 本身即证明写入次数远多于可见条目。
- 采集点 LastLevel=65536、LastCount=64000、显示字典全 65536，说明采集瞬间芯片与已发布参数都处于满量程；用户随后才降低亮度。

### 3.4 `/tmp/rb-boot-display.txt` 读数（文件实测读数）

有效的顶层字典（第 3 行）如下；其余行是基类 `IOFramebufferParameterHandler is not serializable` 的占位输出：

| 键 | min | max | value |
|---|---:|---:|---:|
| `brightness` | 0 | 65536 | 65536 |
| `linear-brightness` | 0 | 65536 | 65536 |
| `usable-linear-brightness` | 0 | 65536 | 65536 |
| `brig` | 0 | 65536 | 65536 |
| `ggsc` / `rgsc` / `bgsc` | 0 | 65536 | 65536 |
| `vblm` | 0 | 196608 | 65536 |
| `fade-time1` / `fade-time3` | 0 | 10000 | 500 |
| `fade-time2` | 0 | 10000 | 4000 |
| `fade-style` | 0 | 10 | 0 |
| `ownr` | — | — | 4294968553 |

- 用户态可见的三路 brightness 与 `brig` 均为 65536（满量程），与用户观测的菜单栏/系统设置 100% 和驱动 LastLevel=65536 一致。
- 文件没有记录当前原始显示模式、显示名称或参数作者进程；无法仅凭本文件把某个 value 绑定到某个 client。

### 3.5 代码事实核对（文件实测读数）

| 事实 | 位置 | 结论 |
|---|---|---|
| 驱动初始化只读取芯片 PWM 电平为 `blLevel0`，没有启动时写 max 的路径 | `src/fbkext/RBAMDFramebufferBacklight.cpp:314`（`blLevel0 = rb_bl_level_from_pwm(...)`）；`RBAMDFramebuffer.cpp:1161` 调用 `blSetup()` | 驱动不会自行把亮度设满 |
| `blLastLevel`/`blLastCount`/`blSets` 只在 `blWriteDuty()` 中更新 | `src/fbkext/RBAMDFramebufferBacklight.cpp:527-529` | 初始化没有默认 max 写入 |
| `blSetLevel()` 只由全名键 `doIntegerSet()` 和 `'brig'` connection setter 调用 | `src/fbkext/RBAMDBacklightParams.cpp:323`、`src/fbkext/RBAMDFramebuffer.cpp:2521` | 每次写入都来自客户端请求 |
| 写入前由 gate 决策，失败会记录 `blRefuse`/`blHistRecord(DECLINED)` | `RBAMDFramebufferBacklight.cpp:448-460`；`RBAMDBacklightParams.cpp:323-329` | 本次 HistFirst/ring 中 key1/key2 均被接受 |
| `publish()` 只读 `blCurrentLevel()` 后发布字典，不写硬件 | `src/fbkext/RBAMDBacklightParams.cpp:203`；`publish()` 147-272 | 发布路径不会把面板写亮 |
| `doUpdate()` 只累计 `blParmUpdates` 并 `publish()` | `src/fbkext/RBAMDBacklightParams.cpp:124-130` | 模式重配置本身不写背光 |
| `blTeardown()` 只在驱动 stop 时恢复原始 `blOrigCntl`，不是开机路径 | `src/fbkext/RBAMDFramebufferBacklight.cpp:360-369` | 与开机最高亮度无关 |

## 4. 归因分析（分析判读）

### 4.1 三项候选逐项判定

1. **固件/引导初始满量程：已证实（就 `blSetup()` 时刻的芯片状态而言）**
   - `RBFBBlLevel0=65536` 是 `blSetup()` 在驱动任何写入可用之前从 `BL_PWM_CNTL/PERIOD` 读出的；`blSetLevel()` 在 `blReady` 置位前不可能成功，因此该值代表驱动接管前的硬件/固件初始电平。
   - 边界：只能确认“驱动接管前芯片已是满量程”，不能区分是固件/引导写入、上一轮状态保持还是面板控制器自身状态。

2. **CoreBrightness/OS 启动时写 1.0：写入事实已证实；客户端身份未直接证实，属于强候选**
   - `HistFirst` 在 uptime 9.567–12.764 s 记录了 8 次客户端写入，key1/key2 全部 `asked=applied=65536`；ring 在 38.102–38.618 s 又有 32 次 key2 全部 `65536`；`HistCount=146`。
   - 写入经过 `doIntegerSet()`，只能由 IODisplay 参数客户端发起；与 3bnd-ji 的 1+7+1 重同步签名同类，最可能是 CoreBrightness/WindowServer 的启动/重同步写入。但本次文件无进程名、PID 或 `RBFBBlParmSets*`，因此不能把它当作“CoreBrightness 身份已证实”。
   - 不能确认这是“恢复了已保存的 100%”还是“没有可用持久值时退回 1.0”：已做只读检查 `defaults read com.apple.CoreBrightness` 返回 `Domain com.apple.CoreBrightness does not exist`；`~/Library/Preferences/com.apple.CoreBrightness.plist` 与 `/Library/Preferences/com.apple.CoreBrightness.plist` 均不存在；`/var/root/Library/Preferences/com.apple.CoreBrightness.plist` 因权限拒绝（未 sudo，未再尝试）。`defaults domains` 只看到 `com.apple.Displays-Settings.extension` 与 `pro.betterdisplay.BetterDisplay`，不能据此判断亮度持久值。故“未恢复上次亮度”仍是候选机制，不是已证事实。

3. **驱动自身把亮度初始化到 max：已排除（静态代码 + 数据均不支持）**
   - 代码没有初始化写入 max 的路径；所有写入都由客户端请求触发；`publish()` 仅反映 `blCurrentLevel()`。
   - `HistFirst`/ring 记录的 `asked=applied=65536` 是客户端通过参数接口要求的结果，驱动忠实执行；驱动内部没有“默认 max”逻辑。

### 4.2 “开机最高亮度”的完整解释

- 在本 boot 的采集时刻，**两个事实同时成立**：驱动接管前芯片已是 65536（`Level0`），且用户态客户端在启动后反复写入 65536（`HistFirst` 与 ring）。因此面板“开机即最高亮度”首先是固件/接管前状态，随后被客户端写入保持为满量程。
- 菜单栏/系统设置显示 100% 与显示字典三值为 65536、`LastLevel=65536` 一致；这是客户端写入后的字典状态，不是驱动自造的。
- 本次数据不能区分“面板在登录界面前就是最高”还是“驱动/客户端写高后才到最高”（无更早时间点采样）；只能确认到 `blSetup()` 时已是 65536，且约 9.5 s 起客户端写 65536。

### 4.3 与 3bnd-ji C4b 是否同源（审慎结论）

- **同类、相容，但未证实同源。**
  - 相同点：两次都是用户态客户端（3bnd-ji 明确有 CoreBrightness 特征的 9 条重同步；本次同类 1+1+1/key2 重发）在显示建立/重配置时刻主动写入“满/默认”值，且驱动侧都只执行客户端请求；这支持“CoreBrightness 未保留上次较低亮度，按 1.0 重下发”的共同候选根因。
  - 不同点：数值不同——3bnd-ji 的 1.0 写入是 `24576`（当时 UI 100% 对应的 raw），本次 boot 是 `65536`（`RB_BL_LEVEL_FULL` 满量程，也是显示字典的 max）。两者不是同一 raw 值，不能仅凭数值断言同一分支。
  - 本次还叠加了固件/接手前即满量程这一独立因素；3bnd-ji 的切换场景没有该因素（切换发生在运行中）。
  - 没有 CoreBrightness 进程日志、持久亮度值或客户端身份，无法证明“开机不恢复上次亮度”与“切换后重置 1.0”是同一个内部状态；只能列为当前最强假设。

## 5. 验证与工具记录

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | 未运行（本阶段无源码/测试改动） | N/A |
| break-it | N/A | N/A |
| fbkext 构建 | 未构建（只读分析） | N/A |
| 独立解码 | Python 解析 `/tmp/rb-boot-bright.txt` 的 `HistFirst`（8 条）与 `HistRing`（32 条，按 n%32 映射）、标量 | 通过；`HistCount=146` 对应 n=114..145；全部 key1/key2 接受、key3 拒绝 |
| 显示参数解码 | 解析 `/tmp/rb-boot-display.txt` 的 `IODisplayParameters` 顶层字典 | `brightness`/`linear-brightness`/`usable-linear-brightness`/`brig` 均为 65536；fade-time1/3=500、fade-time2=4000、fade-style=0 |
| 静态核对 | `rb_blhist.h`、`RBAMDFramebufferBacklight.cpp`、`RBAMDBacklightParams.cpp`、`RBAMDFramebuffer.cpp`、`RBAMDFramebufferVBL.cpp` | 已核对，见 3.5 |
| 只读偏好检查 | `defaults read com.apple.CoreBrightness`；`ls` 常见 plist 路径；`ls /var/root/...` | 用户域不存在；两个常见路径不存在；root 路径权限拒绝（未 sudo） |

本阶段未做任何实机读取；没有声称新的修复效果或实机回归结果。

## 6. 实机/用户验证

- 用户提供读数（转述）：已重启且未调亮度时，菜单栏控制中心、系统设置滑块、面板实际亮度均为 100%；随后已降低亮度。
- 文件读数（本报告实测）：`Level0=65536`、`LastLevel=65536`、`LastCount=64000`、`HistCount=146`；`HistFirst` 8 条 `65536`（key3 拒绝）；ring n=114..145 共 32 条全为 key2 `65536`；显示字典三值及 `brig` 全 `65536`。
- 未验证项：
  1. 写入客户端的进程身份（CoreBrightness/WindowServer/其他）未采集；`com.apple.Displays-Settings.extension` 与 `BetterDisplay` 域存在但无参与证据。
  2. 本次是单次 boot 数据，未证明每次开机都重复同一数值/同一时间线（与用户“每次”观测一致，但无多 boot 采样）。
  3. 上次保存的亮度值在何处、是否存在/恢复，未查清（CoreBrightness 域/常见 plist 不存在，root 路径不可读）。
  4. `24576`（3bnd-ji 的 100%）与 `65536`（本 boot 的满量程）的 UI 映射关系未解释；按 raw 值不强行换算百分比。
  5. 菜单栏/滑块/肉眼 100% 为转述的用户观测，本次未重新截图或量测。

## 7. 风险与遗留

- **未闭合问题**：
  1. 客户端身份与“是否恢复了旧亮度/默认 1.0”未证实；
  2. 开机与切换是否同一 CoreBrightness 根因未证实（仅同类候选）；
  3. 32 条连续 65536 写入的触发源（登录/显示重配置/周期性同步）未知，n=8..113 不可见；
  4. 无当前构建 UUID，无法排除构建差异。
- **回滚路径**：无代码/硬件改动，无需回滚；用户开机后调一次亮度即可恢复（本次已实际操作）。
- **需要总指挥/用户决定的事项**：
  1. 是否需要在后续（另行批准）用只读统一日志查 `corebrightnessd` 启动写入与保存值；不建议为此扩大任何硬件写集。
  2. 是否接受“驱动侧不改；用户态降低亮度一次”的当前处置。
  3. 若未来增加诊断，仍应限制为只读采集（如补齐 `RBFBBlParmSets*`、`RBFBBlSets`、UUID）。

## 8. 下一步最小安全方向（仅建议，不实现）

- **驱动侧：不建议改动。** 驱动没有 max 初始化路径，写入全部来自客户端；若在驱动里忽略/改写客户端 65536 或伪造发布值，会与 CoreBrightness 争写或伪造状态，违反“不伪造值、不碰睡眠、不写未批准备份/寄存器”的约束；无法解决客户端内部 1.0 问题。
- **用户态：最小恢复就是开机后降低一次亮度**（拖滑块或按亮度减），本次已证明可见同步恢复；无需驱动改动。没有发现可查的 `com.apple.CoreBrightness` 持久域/常见 plist 可用来判断/恢复上次亮度；不建议手改偏好文件或伪造保存值。
- **可选的只读后续**：下次重启后用统一日志只读观察 `corebrightnessd` 在开机 10 s 内是否记录亮度写入/保存值（需要用户同意）；或在已有采集中补 `RBFBBlParmSets*`/`RBFBBlSets`/构建 UUID，以区分客户端。若要做用户态 LaunchAgent 在登录时自动设亮度，属于新增背光写入的行为，需要单独批准与风险评估，当前不推荐。
- **风险边界**：不写背光切换/启动路径、不改 `BL_PWM_CNTL/LOCK`、不碰睡眠/唤醒、不改 boot-args、不 sudo、不加载 kext、不 push、不改 main。

## 9. 子代理结论

- 是否达成阶段目标：是。独立复核两个采集文件，确认 `Level0=65536` 的硬件初值、`HistFirst`/ring 中的 65536 客户端写入与显示字典全 65536；逐项排除了驱动初始化写 max，并把固件初值（已证实）与客户端 1.0 写入（写入事实已证实、身份/动机为强候选）分开；给出与 C4b 同类但未证同源的审慎结论及最小安全方向。
- 是否可进入下一阶段：可；建议先接受当前只读结论与用户态处置，不进入驱动修改阶段。若需定案客户端/持久化机制，另开只读日志阶段。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
