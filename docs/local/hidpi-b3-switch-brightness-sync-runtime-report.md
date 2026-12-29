# 子代理执行报告 — 切换分辨率后亮度显示不一致运行时分析（3bnd-jh）

## 1. 任务与阶段

- 阶段：3bnd-jh（阶段 3：分析用户“1440x900 亮度约 30% → 切到 1600x1000 后，面板实际与系统设置滑块仍约 30%，但菜单栏/控制中心显示 100%，亮度快捷键从 100% 开始调整”的只读采集数据）
- 基线提交：`30ebfe0`
- 分支：`wujie14-680m`
- 输入数据：`/Users/monoku/Desktop/亮度调整.txt`（93,113 行，约 22 MB；用户命令回显 + 三段 ioreg 输出）
- 对应文档：
  - `docs/local/hidpi-b3-switch-brightness-sync-diagnosis-report.md`（3bnd-jg，候选 C1–C6 与采集步骤）
  - `docs/local/hidpi-b3-mode-fade-runtime-report.md`（3bnd-jf，同 boot 100% 亮度对照）
  - `docs/local/subagent-report-template.md`
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：下文明确区分「用户实机观测」「文件实测读数」「分析判读」。所有修复方向均为建议，不是已实施的修复。

### 1.1 用户实机观测（由总指挥转述，2026-12-29）

- 1440x900、亮度约 30% 时：菜单栏、系统设置、面板实际亮度均约 30%。
- 切到 1600x1000 后：面板实际约 30%、系统设置滑块约 30%、**菜单栏控制中心 100%**。
- 按亮度快捷键时，亮度从 100% 开始调整（即控制中心/系统认为当前是 100%）。
- 采集数据：`/Users/monoku/Desktop/亮度调整.txt`。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-switch-brightness-sync-runtime-report.md` | 新增本报告（按要求不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-jh 条目并提交 | 否 |

未改动源码/测试；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`；未提交用户桌面文件；未改动 `docs/local/README.md`。

## 3. 采集文件结构与分段（文件实测读数）

数据文件包含用户从 3bnd-jg 报告复制的命令块和其输出。以行号分段：

| 段 | 文件行号（约） | 内容 | 备注 |
|---|---|---|---|
| 基线 before-1440 驱动键 | 3–41 | `ioreg ... RBAMDFramebuffer \| grep ...` 输出 | 关键键在 10–33 行 |
| 基线 before-1440 显示字典 | 42–30678 | 两次 `ioreg`（`AppleBacklightDisplay` 与 `AppleDisplay`）的完整输出 | 字典在 6139、21460 行；内含两次驱动键快照（4825–6001、20146–21322） |
| 切换后 early 显示字典 | 30679–61744 | 同上，命令保存为 `/tmp/rb-bright-display-after-1600-early.txt` | 字典在 36883、52414 行；内含两次驱动键快照（35569–36745、51100–52276） |
| 切换后 10s 驱动键 | 61745–61775 | 命令块（文件名写的是 `-before-1600`，但按上下文是“等待 10 秒后”的 after-1600 采集） | 关键键在 61752–61775 行 |
| 切换后 10s 显示字典 | 61776–93113 | 同上的两次 `ioreg` 输出 | 字典在 68124、83793 行；内含两次驱动键快照（66810–67986、82479–83655） |

- 每次显示采集出现两份相同字典，源于 `ioreg -c AppleBacklightDisplay` 与 `ioreg -c AppleDisplay` 都匹配同一个 `AppleBacklightDisplay` 节点（`AppleDisplay` 是父类）；**未见独立的 `AppleDisplay` 实例**（全文无 `+-o AppleDisplay` 节点，只有 `AppleBacklightDisplay`）。
- **采集时间精度**：切到 1600 后第一条历史记录 `ms=17741294`；early 第一份快照能读到 `HistCount=977`（含到 `ms=17741387`，即切换后约 0.09 s），第二份 `HistCount=978`（含到 `ms=17741461`，约 0.17 s）。因此 early 快照本身**不是**切换瞬时（切换后 ≥0.09 s），未覆盖 `displayModeChange` 到 `doUpdate()` 之间可能的极短字典缺失窗口。
- 本次采集命令未包含构建 UUID/身份键（`RBFBBlParmSetDisplays`、`RBFBBlBuiltIn` 等出现在完整 `ioreg` 树里，但运行构建 UUID 未记录）。不过 `usable-linear-brightness` 的值为 19778（不是旧构建固定的 65536），说明运行构建至少包含 3bnd-ek 的发布修复。
- `brig` 在基线字典中为 **24576**，三个全名键为 **19778**：`brig` 是 `IOFramebufferParameterHandler` 自己的 FourCC 键，不随全名键发布更新（`docs/JOURNAL.md` 2y2 已记录此滞后）；切换后 `brig` 变为 **19778**，与“模式重配置重新生成字典并读取当前芯片值”一致。

## 4. 分段读数（文件实测读数）

### 4.1 驱动端 `RBFBBl*` 计数与状态

保存的四份驱动快照（基线 10–33、early1 35569–36745、early2 51100–52276、after 61752–61775）：

| 键 | 基线 | early1 | early2 | after-10s | 基线→after |
|---|---:|---:|---:|---:|---:|
| `RBFBBlParmUpdates` | 11 | 12 | 12 | 12 | **+1** |
| `RBFBBlParmSets` | 964 | 967 | 968 | 972 | **+8** |
| `RBFBBlParmSetsPerc` | 9 | 10 | 10 | 10 | +1 |
| `RBFBBlParmSetsLin` | 955 | 957 | 958 | 962 | +7 |
| `RBFBBlParmSetsUsable` | 9 | 10 | 10 | 10 | +1 |
| `RBFBBlSets` | 972 | 976 | 977 | 981 | **+9** |
| `RBFBBlHistCount` | 973 | 977 | 978 | 982 | **+9** |
| `RBFBBlGets` | 993 | 999 | 1000 | 1004 | +11 |
| `RBFBBlParmPublished` | 984 | 989 | 990 | 994 | +10 |
| `RBFBBlParmLastAsked` | 19778 | 19778 | 19778 | 19778 | 0 |
| `RBFBBlLastLevel` | 19778 | 19778 | 19778 | 19778 | 0 |
| `RBFBBlLastCount` | 19314 | 19314 | 19314 | 19314 | 0 |
| `RBFBBlReadback` | 19314 | 19314 | 19314 | 19314 | 0 |
| `RBFBBlParmSetFails` | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlRefuse` | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlDeadReads` | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlFloorRefused` | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlParmPublishFails` | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlParmNoDict` | 1 | 1 | 1 | 1 | 0（启动期遗留） |
| `RBFBModeLastAsked` | 200 | 201 | 201 | 201 | +1 |
| `RBFBSwitchSeq` | 9 | 10 | 10 | 10 | **+1** |

- 增量与 3bnd-jf（100% 亮度时）形状一致：每次切换 `ParmUpdates +1`、`ParmSets +8`（1/7/1）、`Sets +9`、`HistCount +9`、`Gets +11`、`ParmPublished +10`。
- `LastLevel`/`LastCount`/`Readback` 全程恒定（19778 / 19314 / 19314），说明 9 次写入都写回了同一亮度、PWM 输出未离开 30% 对应档位；`LastLevel` 对应 19778/65536≈30.18%，与用户 30% 一致。
- `RBFBBlParmAdds` 9→10（基线 5020 行 vs early1 35764 行），说明切换时 `displayModeChange` 重新追加了一次 `'brig'` 参数，属正常模式重配置。

### 4.2 `AppleBacklightDisplay` 的 `IODisplayParameters`

三次采集 × 两次 dump 的 6 份字典（行号 6139/21460 基线、36883/52414 early、68124/83793 after）：

| 键（字典内） | 基线 | early（after-1600-early） | after-10s |
|---|---:|---:|---:|
| `brightness` value / min / max | **19778** / 0 / 65536 | **19778** / 0 / 65536 | **19778** / 0 / 65536 |
| `linear-brightness` value / min / max | **19778** / 0 / 65536 | **19778** / 0 / 65536 | **19778** / 0 / 65536 |
| `usable-linear-brightness` value / min / max | **19778** / 0 / 65536 | **19778** / 0 / 65536 | **19778** / 0 / 65536 |
| `brig` value / min / max | **24576** / 0 / 65536 | **19778** / 0 / 65536 | **19778** / 0 / 65536 |
| `ggsc` / `rgsc` / `bgsc` | 65536 | 65536 | 65536 |
| `vblm` | 65536 | 65536 | 65536 |
| `fade-style` / `fade-time1/2/3` | 0 / 500 / 4000 / 500 | 同左 | 同左 |

- 全文统计：`brightness`、`linear-brightness`、`usable-linear-brightness` 的字典值**只有 19778**（各出现 6 次），没有任何 `value=65536`；`brig` 有 2 次 24576（基线两份 dump）与 4 次 19778（early/after）。
- 基线 `brig=24576` 是上一模式切换时的旧值；切换后 `brig` 被重新生成为当前芯片值 19778（`getAttributeForConnection('brig')` → `blCurrentLevel()`）。这本身不构成菜单栏 100% 的来源（24576 也不是 100% 对应的 65536，且切换后已是 19778）。

### 4.3 `RBFBBlHistRing` 解码（16B 小端：ms/key/asked/applied）

- 基线（HistCount=973，ring 第 22 行）：环内最后 32 条（n=941..972）全部是 `key=2 linear-brightness` 的下降 ramp，`asked=applied` 从 **23204 → 19778**（ms 17674617→17675655，约 1.04 s），末条 ms=17675655、19778/19778。这是一次真实的用户调暗，而不是切换。
- 切换后新增 9 条（n=973..981，HistCount 973→982，ring 第 61764 行）：

| n | slot | ms | key | asked | applied |
|---:|---:|---:|---|---:|---:|
| 973 | 13 | 17741294 | 1 `brightness` | 19778 | 19778 |
| 974 | 14 | 17741295 | 2 `linear-brightness` | 19778 | 19778 |
| 975 | 15 | 17741295 | 3 `usable-linear-brightness` | 19778 | **DECLINED (0xFFFFFFFF)** |
| 976 | 16 | 17741387 | 2 `linear-brightness` | 19778 | 19778 |
| 977 | 17 | 17741461 | 2 `linear-brightness` | 19778 | 19778 |
| 978 | 18 | 17742364 | 2 `linear-brightness` | 19778 | 19778 |
| 979 | 19 | 17743341 | 2 `linear-brightness` | 19778 | 19778 |
| 980 | 20 | 17744142 | 2 `linear-brightness` | 19778 | 19778 |
| 981 | 21 | 17745145 | 2 `linear-brightness` | 19778 | 19778 |

- 9 条全部 `asked=19778`（7 条 key2、1 条 key1、1 条 key3 按设计拒绝）；无 65536，无任何高于 19778 的写入；覆盖约 3.85 s（ms 17741294→17745145），与 3bnd-jf 同款“切换后重新同步当前值”的形态一致。
- 新旧条目在 ring 中连续（基线末条 n=972，切换后第一条 n=973），没有被环覆盖而丢失的写入。
- `HistFirst`（ring 第 14 行，前 8 条，ms 12481–15630，启动期）：`key=1/2` 全部 `asked=applied=65536`（接受），`key=3` 全部 65536 且被拒绝。这说明**驱动的确能接受 65536 的写入**，只是本次切换期间从未收到这样的请求。

### 4.4 客户端（`IOUserClientCreator`）

- `System Settings`：持有 `IOFramebufferSharedUserClient`（id 0x100000799，creator `pid 82834, System Settings`，基线行 6158–6163；early/after 同样存在），全程保持打开。
- `WindowServer`：持有多个 `IOFramebufferUserClient`（id 0x100000611 / 5d6 / 5ec / 5f7 / 602）与 `IOFramebufferUserClient` 等，全部由 pid 207 持有，前后无变化。
- `corebrightnessd`（pid 168）：只看到其 `RootDomainUserClient`（IOPMrootDomain 子节点，行 367–371）；**没有**直接挂在 `AppleBacklightDisplay`/`RBAMDFramebuffer` 下的可见 `IOUserClient`。切换前后客户端列表无变化，也没有新的 `IOFramebufferSharedUserClient`。
- 因此：从 IORegistry 这一层看，**驱动、AppleBacklightDisplay 字典、现有 IOUserClient 客户端均未出现与 30% 不一致的状态**；异常只存在于用户报告的控制中心/菜单栏显示和快捷键行为。

## 5. 是否出现 100% / 拒绝 / 失败增量（文件实测读数）

| 检查项 | 结果 | 证据 |
|---|---|---|
| 字典中 `brightness=65536` | **否**（只有 min/max=65536，value 恒为 19778） | 6 份字典（6139/21460/36883/52414/68124/83793） |
| 字典中 `linear-brightness=65536` | **否**（value 恒为 19778） | 同上 |
| 字典中 `usable-linear-brightness=65536` | **否**（value 恒为 19778；`min`/`max` 为 0/65536） | 同上 |
| 切换后 HistRing 的 `asked=65536` 或 >19778 | **否**（n=973..981 全部 asked=19778） | ring 61764 行解码 |
| `applied=0xFFFFFFFF` 条目 | **有**，但只有 `key=3 usable-linear-brightness`、`asked=19778`（每次切换固定一条，按设计拒绝） | n=975；`RBFBBlParmSetsUsable` 9→10 |
| `RBFBBlParmSetFails` / `RBFBBlRefuse` / `RBFBBlDeadReads` / `RBFBBlFloorRefused` 增量 | **全 0，无增量** | 基线 10–15/24 行 vs after 61752–61766 行 |
| `RBFBBlParmPublishFails` 增量 | **0** | 10 行 vs 61752 行 |
| 驱动是否接受过 100%（65536）写入 | **在启动期接受过**（HistFirst 8 条中 key1/key2 65536/65536），本次切换前后**没有** | HistFirst 14 行、61756 行 |
| `LastLevel`/`LastCount`/`Readback` 是否变化 | **否**（19778/19314/19314 全程恒定） | 各快照 |

**结论**：没有发现驱动在切换时被要求写入 100%、也没有发现驱动拒绝/失败过一次 100% 写入。控制中心/菜单栏的 100% 没有经过当前驱动的 `doIntegerSet`/`blSetLevel` 路径。

## 6. C1–C6 候选判定（分析判读）

| 编号 | 候选 | 判定 | 依据 |
|---|---|---|---|
| C1 | CoreBrightness 切换后回写偏大（100%）值 | **排除（本次切换）** | n=973..981 连续覆盖切换后全部写入，`asked` 全为 19778，无 >19778/65536；`LastLevel` 不变；`ParmSetFails=0` |
| C2 | 切换瞬间字典被整体替换、全名键短暂缺失，消费者按默认 100% 缓存 | **未证实，不能完全排除（低证据）** | 最接近瞬时的 early 快照已是切换后 ≥0.09 s，此时三键均为 19778 且完整；没有抓到缺失或 65536 窗口。`displayModeChange`→`doUpdate()` 之间的理论窗口仍可能存在，但本次无直接证据 |
| C3 | 消费者把 `usable-linear-brightness`（旧构建固定 65536）当当前亮度 | **排除** | 6 份字典中该键 value 均为 19778；只有 min/max=65536。运行构建已含 3bnd-ek 修复（否则该键会是 65536） |
| C4 | 菜单栏/控制中心读取的是驱动外缓存（CoreBrightness/ControlCenter 自己的显示状态），与驱动字典不同步 | **最受支持（间接）** | 驱动侧全部读数（计数器、字典、HistRing、LastLevel/Count/Readback）一致在 19778（30.18%）；切换期间系统写回的 9 条也全是 19778；唯一不一致的是用户观测的菜单栏/控制中心与快捷键起点。这条只能说明“不一致发生在驱动之外”，不能直接证明是 C4a 还是 C4b（见第 7 节） |
| C5 | `blSetLevel` 门控拒绝，实际保持 30%，但客户端按请求显示 100% | **排除** | `ParmSetFails=0`、`Refuse=0`、`DeadReads=0`、`FloorRefused=0`；唯一 `applied=0xFFFFFFFF` 是按设计拒绝的 `usable`（asked=19778），与 100% 无关 |
| C6 | scale/单位假设不一致导致显示失真 | **排除作为本次阶跃的原因** | 切换前后同一键值都是 19778，未发生跳变；切换前滑块在 30% 显示正确。补充：历史上 UI 百分比与原始值并非简单比例（3bnd-jf 用户称 100% 时 raw=24576；本次 30% 时 raw=19778；启动期 raw=65536），所以不能假设 100%≡65536，但这不解释本次只在切换后出现的 30%→100% 阶跃 |

**需要区分的两种 C4 子情形**（当前数据无法区分）：

- **C4a（UI 显示缓存/刷新问题）**：CoreBrightness 内部当前值其实仍是 19778/30%，只是控制中心/菜单栏的控件在显示重配置后没有刷新或绑定到旧值（默认 1.0）；快捷键 HUD 也读取了同一 UI 状态。此时第一次按“亮度减”时，实际写入仍应从 ~19778 往下降。
- **C4b（CoreBrightness 每显示状态在重配置时被重置为 1.0）**：控制中心与快捷键读取的是同一个被重置的内部值（1.0），而系统设置滑块走另一条实时读取路径（`IOFramebufferSharedUserClient`/`IODisplayParameters`）所以仍显示 30%。此时第一次按“亮度减”会真正写入一个高值（可能令面板突然变亮）。注意：这与“切换后 9 条写回都是 19778”存在张力——除非这 9 条来自另一条重同步路径/早于缓存重置，因此 C4b 的证据弱于 C4a。

第 7 节给出能区分两者的只读实验。

## 7. “菜单栏 100% + 热键从 100% 开始”与“滑块 30% + 字典 19778”共存的可能机制（分析判读）

基于本仓库已有测量（`docs/JOURNAL.md` 2y2）与本次数据，存在两条不同的读取/写入路径：

1. **驱动 → AppleBacklightDisplay → `IODisplayParameters`**：本驱动发布 `brightness` / `linear-brightness` / `usable-linear-brightness`。本次所有字典与直方图都稳定在 19778。系统设置滑块（持有 `IOFramebufferSharedUserClient`）看起来读取的是这条实时路径，所以显示 30%。
2. **CoreBrightness / 控制中心 UI 自己的状态**：2y1/2y2 已证明系统亮度 UI 写 `linear-brightness` 经 CoreBrightness；但 CoreBrightness 还维护自己的显示状态/缓存，控制中心/菜单栏和亮度快捷键 HUD 可能读这个缓存而不是每次重读 `IODisplayParameters`。

两种可能机制（均为待验证，不是结论）：

- **A. UI 缓存/刷新不同步（C4a）**：切换时模式重配置改变了显示参数或显示对象，控制中心的亮度控件没有刷新到当前值（保留或回落到默认 1.0），而系统设置滑块与驱动仍同步在 30%。快捷键 HUD 读取同一缓存，因此“从 100% 开始”。若真实写入值仍从 30% 起步，这只是 UI 显示层问题。
- **B. 重配置后消费者重新读取失败/读到默认最大值（C2+C4b）**：`IOFramebufferParameterHandler::displayModeChange` 会整体替换 `IODisplayParameters`（先 FourCC，后由本驱动 `doUpdate()` 补回全名键，见 JOURNAL 2y1）。在这段极短窗口内，若某消费者读到缺失的 `brightness`/`linear-brightness` 并用默认最大值（1.0）缓存，之后即使驱动字典已是 19778，消费者仍保留 1.0；系统设置滑块走实时参数读取则看到 30%。本次 earliest 快照已晚于窗口（≥0.09 s），无法证实或排除这个窗口；但 9 条写回全是 19778 说明至少存在一条知道真实值的路径在重同步。

两个可检验差异点：
- 如果按下一次“亮度减”后，HistRing 新增的 `asked` 是 **19778 附近并按正常步长下降**，则内部值从 30% 起步 → 支持 A（仅 UI 显示错误）。
- 如果新增 `asked` 是 **高值（例如约 65536 或 24576，明显高于 19778）**，且面板突然变亮，则内部缓存确为 1.0 → 支持 B/C4b。

## 8. 下一步只读采集建议（用户执行；不需要 sudo、不改 boot-args、不改代码）

> 前提：保持当前构建；只做系统设置/控制中心里的正常亮度操作与 ioreg/日志读取，写入 `/tmp`。切换后先不要动亮度滑块，按下面顺序做。

### 8.1 关键实验：切换后先按一次“亮度减”

在 1600x1000 复现“菜单栏 100%、系统设置 30%”状态后：

1. 记录当前菜单栏、系统设置滑块、面板视感。
2. **只按一次亮度减键**（不要先拖滑块）。
3. 立刻抓取：
   ```sh
   ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBBl(HistCount|HistRing|LastLevel|LastCount|Readback|ParmSets|ParmSetFails|Refuse)' | tee /tmp/rb-bright-keypress.txt
   ```
   并用 3bnd-jg 报告 4.3 的 Python 脚本解码 `HistRing`，看新增条目的 `ms/key/asked/applied`。
4. 再记录一次菜单栏/系统设置/面板视感（面板是否突然变亮）。

判读：新 `asked≈19778` 或更低 → C4a；新 `asked` 明显更高（如 ~24576/65536）→ C4b。

### 8.2 恢复实验：拖动系统设置滑块

- 在异常状态下把系统设置滑块拖动 1–2 格，观察菜单栏是否立刻回到 30% 附近、再抓一次 8.1 的命令。若菜单栏随拖动恢复 → UI/缓存刷新问题；若菜单栏仍停在 100% 而面板随拖动变化 → 两条读取路径彻底分离，更支持控制中心缓存。

### 8.3 切换瞬间密集抓字典（覆盖 C2 窗口）

切换前开始（在另一终端或脚本里）以约 0.1 s 间隔连续采样 3 s（时间戳写文件）：

```sh
( for i in $(seq 1 30); do
    echo "=== $(date +%s.%N) ==="
    ioreg -l -w0 -c AppleBacklightDisplay | grep -E '"IODisplayParameters" = \{"'
    sleep 0.1
  done ) > /tmp/rb-bright-dict-dense.txt
```

切换后检查是否有采样点缺失三个全名键，或出现 `value=65536`。注意：`ioreg` 本身耗时可能大于 0.1 s，实际间隔以文件时间戳为准；这仍比本次 ≥0.09 s 的单点更能覆盖窗口。

### 8.4 统一日志（切换前开始抓；过滤可能静默丢行）

```sh
/usr/bin/log stream --style compact \
  --predicate '(process == "corebrightnessd" OR process == "ControlCenter" OR process == "WindowServer" OR process == "System Settings" OR process == "SystemUIServer")' \
  > /tmp/rb-bright-stream.log
```

切换一次并等待 10 s 后停止，再用 `grep -iE 'brightness|display|mode|reconfig|slider'` 查看是否有缺失/读取失败/重配置日志。若无命中不等于未发生。

### 8.5 其他核对项

- 记录构建身份（避免混判）：`kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i RBAMDFramebuffer`；同时抓 `RBFBBlParmSetDisplays`/`RBFBBlBuiltIn`/`RBFBBlParmArmed`/`RBFBBlReady` 与 `RBFBBlParmAdds`。
- 是否自动恢复：保持不动 30 s 后看菜单栏是否自己回落；再从 1600 切回 1440 看是否恢复（判断是“模式重配置后 UI 未刷新”还是“一旦进入就持久缓存”）。
- `System Settings` 若不重新拖动，仅关闭/重开一次“显示器”面板，看菜单栏是否变化（区分面板自身读取与系统 UI 缓存）。
- 本次数据没有保存独立的 `AppleDisplay` 实例；若未来有第二显示节点/外接屏，另抓 `ioreg -l -w0 -c AppleBacklightDisplay -c AppleDisplay` 全量并确认节点数量。

## 9. 最小安全修复方向（仅建议，未实施；不得写硬件/背光/睡眠路径）

1. **先做第 8.1 节实验再谈修复**：当前数据的全部驱动侧证据都指向“驱动/字典正确在 30%，异常在用户态显示/缓存层”。因此**不建议**现在修改任何驱动代码。
2. **若实验支持 C4a（仅 UI 显示缓存）**：驱动无法修复；记录为 macOS 控制中心/菜单栏的刷新行为（可能的用户态规避：重新拖动滑块或关闭重开控制中心；不写任何驱动伪装值）。不要为了“让菜单栏看起来对”去写 `usable-linear-brightness=65536` 或伪造其他键。
3. **若实验支持 C2（字典短暂缺失导致消费者回落 1.0）**：最小方向是确保模式重配置后全名键尽早/同步保持存在（现有 `doUpdate()` 已做 `publish()`，只是时序在 `displayModeChange` 之后；能否进一步缩短窗口需先查 `IOGraphicsFamily` 通知顺序）。该方向只重发当前芯片值，**不新增寄存器写**，但仍属于驱动改动，需要单独阶段与总指挥批准后再实现。
4. **若实验支持 C4b（CoreBrightness 缓存确实为 1.0）**：驱动无法修复；不要争写背光或依赖睡眠/唤醒路径（本项目不支持睡眠）。需要用户态重新同步（重新拖动滑块）观察，并记录为外部组件行为。
5. **明确不做**：不改 `blSetLevel()`/`RB_BL_LEVEL_FLOOR`、不增加切换路径的背光写、不打开 `usable-linear-brightness` 写入口、不改 min/max 尺度、不新增/修改 boot-arg、不宣称已修复。即便后续需要任何 PWM 写（`BL_PWM_CNTL`/`BL_PWM_LOCK`），也超出当前 B3 写集（`docs/local/README.md` 167–168 行“不写背光”），需总指挥明确批准。

## 10. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | 未运行（本阶段无源码/测试改动） | N/A |
| break-it | N/A | N/A |
| fbkext 构建 | 未构建（只读分析） | N/A |
| 文件解析 | Python 逐行解析 `亮度调整.txt`：8 份驱动快照对比、6 份字典提取、4 份 HistRing 解码、HistFirst 解码、客户端列表比对 | 已完成；解码结果自校验（旧 ramp 数值平滑、ms 单调） |
| 静态核对 | 对照 `src/common/rb_blhist.h`、`src/common/rb_backlight.h`、`src/fbkext/RBAMDFramebufferBacklight.cpp`、`src/fbkext/RBAMDFramebuffer.cpp`、`src/fbkext/RBAMDFramebufferVBL.cpp`、`docs/JOURNAL.md` 2y1/2y2/3bnd-ek 与 3bnd-jg | 已核对；`19778/65536≈30.18%`，`19314` 为 19778 对应的 PWM count（与基线 `LastCount`/`Readback` 一致） |

未做任何实机读取；本阶段不声称任何新读数或修复效果。

## 11. 实机/用户验证

- 用户提供读数（转述）：1440x900 约 30% 时菜单栏/系统设置/面板一致；切 1600x1000 后面板约 30%、系统设置滑块约 30%、菜单栏控制中心 100%；按亮度快捷键从 100% 开始调整。
- 文件读数（本报告实测）：基线/early/after 三段的驱动状态、字典、HistRing 都一致在 19778；无 65536 写入、无 >19778 写入、无失败/拒绝增量（除按设计的 usable）；`LastLevel/LastCount/Readback` 恒定；客户端列表无变化。
- 未验证项：C4a vs C4b 未区分；C2 的瞬态窗口未捕获；菜单栏/控制中心内部读取路径不在仓库内，无法静态确认；未抓取构建 UUID。

## 12. 风险与遗留

- **未闭合问题**：
  1. 菜单栏/控制中心与系统设置滑块是否读同一来源、为何一错一对，仅能从行为反推，仓库内无其源码；C4 只能定性为“驱动外消费者”。
  2. earliest 快照晚于切换 0.09 s，未覆盖 `displayModeChange`→`doUpdate()` 的极短窗口，C2 不能完全排除。
  3. `100%` 在驱动尺度上不等于 65536（启动期有 65536 写入被接受，3bnd-jf 用户称 100% 时 raw 为 24576，本次 30% 为 19778）；百分比与 raw 的换算不是简单线性，需以 raw 与行为判读。
  4. 本次没有记录运行构建 UUID。
- **回滚路径**：无代码/硬件改动，无需回滚。用户如需恢复显示，按 8.1/8.2 正常操作亮度键或滑块即可。
- **需要总指挥/用户决定的事项**：
  1. 是否让用户执行第 8.1 节（按一次亮度减并采集 HistRing）——这是区分 C4a/C4b 的最小实验。
  2. 是否需要按 8.3/8.4 补做瞬态窗口与统一日志采集。
  3. 若后续数据证明 C2，是否另开阶段批准“模式重配置后重新/提前发布三键（只读芯片值、不新增硬件写）”的驱动改动；在此之前不申请任何写集扩展。

## 13. 子代理结论

- 是否达成阶段目标：是。已独立复核 `亮度调整.txt` 三段数据（驱动键、显示字典、HistRing、客户端），确认切换前后驱动/字典均在 19778（约 30%），未见 65536 写入或失败拒绝，完成 C1–C6 判定并给出区分 C4a/C4b 的只读实验与最小安全方向；未改源码/测试/硬件。
- 是否可进入下一阶段：可进入“用户执行 8.1–8.3 只读实验”的下一步；在拿到“按一次亮度减”的 HistRing 增量前，不申请修复实现，也不宣称问题已修复。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
