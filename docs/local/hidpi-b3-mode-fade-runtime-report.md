# 子代理执行报告 — 切换分辨率“变暗过渡”只读实验运行时分析（3bnd-jf）

## 1. 任务与阶段

- 阶段：3bnd-jf（阶段 3 B3：分析用户按 3bnd-je 报告 6.2 完成的切换分辨率“变暗过渡”只读实验数据，并落盘 JOURNAL）
- 基线提交：`3f13c34`
- 分支：`wujie14-680m`
- 对应文档：
  - `docs/local/hidpi-b3-mode-fade-analysis-report.md`（3bnd-je 假设与只读实验步骤/判读表）
  - `docs/local/README.md`（写集约束，本次未改动）
- 运行构建（总指挥给定）：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（3bnd-ja，`-rbgpufb3defer` 默认开启）
- 性质：**只读分析与文档**。未改源码/测试/硬件，未 sudo、未安装/加载 kext、未改 boot-args、未重启、未 push、未改 main、未改 `docs/local/README.md`。

> 证据分类约定：本文明确区分「用户实机观测」「文件实测读数」「分析判读」；未做新的硬件读取，不把推测写成实测。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/hidpi-b3-mode-fade-runtime-report.md` | 新增本报告（按要求不提交） | 否 |
| `docs/JOURNAL.md` | 末尾追加 3bnd-jf 条目（提交） | 否 |

未改动源码/测试；未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 实验文件与复核

- 用户实机观测（由总指挥转述）：同一 boot 内按“基线 → 空闲 15s → 切换 1600 后 → 空闲 15s → 切回 1440 后 → 空闲 15s”完成 6 次只读采集；用户自述切换时看不到真 Mac 式“先变暗再变亮”。
- 文件清单（脚本逐行解析并重新核对，6 份键集合完全一致）：

| 文件 | 时间 | 角色 |
|---|---|---|
| `/tmp/rb-fade-before.txt` | 17:28 | 1440 基线 |
| `/tmp/rb-fade-idle.txt` | 17:29 | 空闲对照 |
| `/tmp/rb-fade-after-1600.txt` | 17:30 | 切到 1600 后 |
| `/tmp/rb-fade-idle-1600.txt` | 17:31 | 1600 空闲对照 |
| `/tmp/rb-fade-after-1440.txt` | 17:32 | 切回 1440 后 |
| `/tmp/rb-fade-idle-1440.txt` | 17:33 | 1440 空闲对照 |

- 对照复核（文件实测读数）：`before == idle`、`after-1600 == idle-1600`、`after-1440 == idle-1440` **逐字节全等**（含 `RBFBBlHistRing` blob），空闲对照干净。

### 3.1 全键值增量（文件实测读数）

| 键 | before | idle | after-1600 | idle-1600 | after-1440 | idle-1440 | Δ空闲 | Δ切1600 | Δ切1440 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `RBFBGammaCalls` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | **0** | **0** |
| `RBFB3DeferPrepares` | 1 | 1 | 2 | 2 | 3 | 3 | 0 | +1 | +1 |
| `RBFB3DeferCommits` | 1 | 1 | 2 | 2 | 3 | 3 | 0 | +1 | +1 |
| `RBFB3DeferRestores` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `RBFBBlParmUpdates` | 5 | 5 | 6 | 6 | 7 | 7 | 0 | +1 | +1 |
| `RBFBBlParmSets` | 213 | 213 | 221 | 221 | 229 | 229 | 0 | +8 | +8 |
| `RBFBBlParmSetsLin` | 210 | 210 | 217 | 217 | 224 | 224 | 0 | +7 | +7 |
| `RBFBBlParmSetsPerc` | 3 | 3 | 4 | 4 | 5 | 5 | 0 | +1 | +1 |
| `RBFBBlParmSetsUsable` | 3 | 3 | 4 | 4 | 5 | 5 | 0 | +1 | +1 |
| `RBFBBlSets` | 215 | 215 | 224 | 224 | 233 | 233 | 0 | +9 | +9 |
| `RBFBBlHistCount` | 216 | 216 | 225 | 225 | 234 | 234 | 0 | +9 | +9 |
| `RBFBBlGets` | 224 | 224 | 235 | 235 | 246 | 246 | 0 | +11 | +11 |
| `RBFBBlLastLevel` | 24576 | 24576 | 24576 | 24576 | 24576 | 24576 | 0 | 0 | 0 |
| `RBFBBlLastCount` | 24000 | 24000 | 24000 | 24000 | 24000 | 24000 | 0 | 0 | 0 |
| `RBFBBlReadback` | 24000 | 24000 | 24000 | 24000 | 24000 | 24000 | 0 | 0 | 0 |
| `RBFBModeLastAsked` | 200 | 200 | 201 | 201 | 200 | 200 | 0 | +1 | -1 |
| `RBFBSwitchSeq` | 3 | 3 | 4 | 4 | 5 | 5 | 0 | +1 | +1 |

- 总指挥列出的增量全部复现：`GammaCalls` 始终 0；空闲全键无变化；每次切换 `BlParmSets +8`、`BlParmUpdates +1`、`BlSets +9`、`HistCount +9`；`LastLevel` 恒为 24576。
- 补充观测：每次切换 `BlParmSetsUsable +1`（被拒绝的 `usable-linear-brightness` 写入）、`BlParmSetsPerc +1` / `BlParmSetsLin +7`、`BlGets +11`、`ModeLastAsked`/`SwitchSeq` 随之翻转/递增；`LastCount`/`Readback` 始终 24000 不变，说明 PWM 输出未离开当前亮度。
- 快照读取本身有 VBL 发布延迟（背光计数在 `publishVBLState` 周期发布，约每 288 vblank），但 `RBFBGammaCalls` 是调用时立即 `setProperty`；且 `HistRing`/`HistCount` 保存的是历史累计，不受快照时机影响。

## 4. `RBFBBlHistRing` 格式与解码

### 4.1 格式（代码实读）

- 结构：`src/common/rb_blhist.h:36-41`，16 字节条目，字段为 4 个小端 `uint32_t`：`ms`（uptime 毫秒）、`key`（1=`brightness`，2=`linear-brightness`，3=`usable-linear-brightness`）、`asked`（客户端原始写入值）、`applied`（实际写入/chip 得到的限幅值；`0xFFFFFFFF`=被拒绝/未生效）。
- 索引：第 n 条写入 `ring[n % 32]`（`rb_blhist.h:74`）；`RBFBBlHistCount` 是总条数，可据此定位各槽的新旧（`rb_blhist.h:78`）。
- 发布：`RBAMDFramebufferVBL.cpp:974-980`，`RBFBBlHistRing` 为 32×16=512 字节的原始 blob，旁附 `RBFBBlHistCount`。
- 解码自校验：旧条目能解出合理的启动期 ramp（见下），证明字段与字节序解读正确，不是把二进制误读成数字。

### 4.2 解码结果（文件实测读数 + 分析判读）

`before` 时 `HistCount=216`，ring 内最后一条（slot `215%32=23`）是毫秒 43914、`asked/applied=24576` 的启动 ramp 末条；其余旧条目为毫秒约 42555–43914 的 `key=2` 连续下降序列 28832 → 24576（约 50ms 一步、共约 1.4s），是明确的“启动期真实 ramp”样本。

**切到 1600 后（count 216→225，新增 9 条，slots 24..31、0）**：

| slot | ms | key | asked | applied |
|---:|---:|---:|---:|---:|
| 24 | 5750856 | 1 | 24576 | 24576 |
| 25 | 5750857 | 2 | 24576 | 24576 |
| 26 | 5750857 | 3 | 24576 | 0xFFFFFFFF（拒绝） |
| 27 | 5750952 | 2 | 24576 | 24576 |
| 28 | 5751018 | 2 | 24576 | 24576 |
| 29 | 5751925 | 2 | 24576 | 24576 |
| 30 | 5752889 | 2 | 24576 | 24576 |
| 31 | 5753713 | 2 | 24576 | 24576 |
| 0 | 5754724 | 2 | 24576 | 24576 |

**切回 1440 后（count 225→234，新增 9 条，slots 1..9）**：

| slot | ms | key | asked | applied |
|---:|---:|---:|---:|---:|
| 1 | 5859830 | 1 | 24576 | 24576 |
| 2 | 5859831 | 2 | 24576 | 24576 |
| 3 | 5859831 | 3 | 24576 | 0xFFFFFFFF（拒绝） |
| 4 | 5859870 | 2 | 24576 | 24576 |
| 5 | 5859985 | 2 | 24576 | 24576 |
| 6 | 5860897 | 2 | 24576 | 24576 |
| 7 | 5861878 | 2 | 24576 | 24576 |
| 8 | 5862658 | 2 | 24576 | 24576 |
| 9 | 5863659 | 2 | 24576 | 24576 |

### 4.3 判读

- 每次切换的 9 条记录**全部是 `asked=applied=24576`**，即当前亮度值原样重写；没有出现 `asked` 下降后再回到 24576 的渐变序列，也没有任何条目低于 24576。
- 两组记录的时间跨度约 3.87s / 3.83s，起止时间与两次切换的采集间隔吻合（两次切换簇起点相差约 105s，与 17:30→17:32 采集节奏一致）。
- 形态解释（分析判读）：`key=1`（`brightness`）、`key=2`（`linear-brightness`）、`key=3`（`usable-linear-brightness`，被本驱动按设计拒绝）在同一毫秒附近各来一次，随后 `key=2` 在约 4 秒内被重复重写 6 次——这是显示重配置后**显示参数/背光亮度的重新应用/同步**（与 `RBFBBlParmUpdates +1` 的 `doUpdate()`、`BlGets +11` 的重新读取一致，`RBAMDBacklightParams.cpp:124-130,286-342`），不是 fade。由于每次 asked 与当前值相同，`blSetLevel()` 限幅后的 `blLastLevel` 恒为 24576、PWM count 恒为 24000（`RBAMDFramebufferBacklight.cpp:448-461,525-529`），面板不会变暗。
- 历史 ring 只保留最近 32 条；两次切换各只新增 9 条，且 1600 簇结束后 old boot 条目仍在 ring 中、1440 簇前 1600 簇 9 条也完整保留，因此**不存在被覆盖而漏掉的更多写入**（每次切换期间总写入数就是 9，没有夹在快照间的隐藏调暗）。

## 5. H1/H2 判定

| 假设 | 本次实验判据 | 结果 |
|---|---|---|
| H1：CoreDisplay 切换时调 `setGammaTable`（gamma fade） | `RBFBGammaCalls` 在切换前后是否增长（该键调用即发布，无 VBL 延迟） | **不支持**。6 份读数全为 0，切换后与空闲对照均无增量。 |
| H2：切换时背光/亮度参数路径被调用并做 fade | `RBFBBlParmSets*`/`BlSets`/`HistCount` 增长且 `HistRing` 出现亮度下降再恢复 | **仅证实“路径被调用”，不证实“fade”**。计数与 9 条历史确实在每次切换增长，但 `asked/applied` 全部恒等 24576，没有任何调暗；这是重配置后的参数重新应用/同步。 |

- 结论：本次实验对 H1 无支持；对 H2 的“亮度 fade”无支持（只看到背光参数在切换后被原值重写）。现有驱动接口没有收到 gamma fade 或背光调暗请求。
- 为什么仍看不到变暗：
  1. 我们现有 API 上没有消费者发起 fade：`setGammaTable` 0 次；背光历史全是 24576 的同值重写。
  2. 本驱动无 fade 实现，`fade-time*` 仅被整字典复制、无代码消费（3bnd-je 已核实）。
  3. deferred B3 只在首帧提交 HUBP0/DPP0 DSCL 与主面地址，没有 blank、没有 gamma LUT 写（`RBAMDFramebufferB3.cpp:359-418`）。
  4. 真 Mac 上的“先暗再亮”更可能来自未见过的驱动 blank（H3）或完整 modeset/链路重训（H4），而 B3 档位不改 OTG/PHY/link，本机本身没有这层天然黑场。

## 6. 下一步最小可行建议

### 6.1 不改写集的只读实验（可继续）

1. **换一个亮度值重跑一次切换 A/B（仍只读）**：先把系统亮度降到例如 50%（用户态正常操作），记录基线→空闲→切换→空闲；预期 `HistRing` 的新增条目反映的是那个新亮度且仍为同值重写。若如此，就进一步确认“切换后只是 CoreBrightness/AppleBacklightDisplay 把当前值重新灌一遍”，并排除“切换时偷偷来了一个低值但恰好被同值覆盖”的假象。
2. **围绕切换抓统一日志（只读）**：`/usr/bin/log show --last 2m --style compact --predicate 'process == "WindowServer" OR process == "corebrightnessd" OR process == "loginwindow"' | grep -iE 'reconfig|fade|gamma|brightness|display'`，看是否出现 CoreDisplay/WindowServer 的 fade/gamma 调用痕迹（注意统一日志过滤可能静默丢行，无命中不等于未发生）。
3. **高频轮询 `RBFBBlHistRing`/`RBFBGammaCalls`（只读）**：在切换前后以 0.2–0.5s 间隔抓 `ioreg`，确认没有快照之间的瞬时写入（本次 ring 已证明 9 条全部保留，但更密采样可覆盖 `HistFirst` 以及与 `SwitchSeq` 对齐的时间戳）。
4. **对比 `-rbgpufb3defer` 关闭时的切换**（需改 boot-args 并重启，仅只读对比时作为可选）：可判断“切换后参数被重写”是否与我们的 deferred 提交路径有关；如果不改 boot-args，则不做。此项属于环境变更，需用户同意，不是本阶段默认动作。

### 6.2 若下一步要产生可见过渡（需总指挥/用户批准；扩写集）

- **方案 B（HUBP0 `HUBP_BLANK_EN` opt-in）**：仍是当前最接近“暗场→新帧亮场”的最小写扩展，但会新增 `HUBP0_DCHUBP_CNTL` (BAR5 0x3ab3) 写，HUBP0 未验证，必须有独立于 flip 的 fail-safe unblank（超时/失败/cancel 分支）与 opt-in 回滚 token。**需明确批准后才可进入实现阶段**。
- **方案 A（gamma LUT）**：本次 `RBFBGammaCalls=0`，没有消费者调用证据；不建议在没有 H1 证据前做 gamma LUT 写。若未来在别的路径（如睡眠/唤醒，但本项目不支持睡眠）观察到调用，再单独申请。
- **方案 C（背光 fan-out）**：仍不推荐；`blSetLevel` 受 floor=5120 限制不能真黑，且与 CoreBrightness 有所有权竞争；本次 ring 显示 CoreBrightness 在切换后仍在持续重写 key 2，进一步说明争写风险真实存在。

## 7. 风险与遗留

- **未闭合问题**：
  1. 本次只覆盖一个 boot、一个方向（1440↔1600）的切换；不排除其它模式/其它系统状态（如开关 HDR、色彩配置）下有不同调用。
  2. 统一日志未采集，无法从用户态确认真 Mac 过渡是否由 CoreDisplay/WindowServer 的私有 API 触发（H5）。
  3. H3/H4（驱动 blank、完整 modeset）仍只是机制推断，本机只读数据无法证实。
  4. `RBFBBlHistFirst`（前 8 条）本次采集命令未包含，虽不影响结论，但留作后续对齐 boot 起点的参考。
- **回滚路径**：本阶段无代码/硬件改动，无需回滚。
- **需要总指挥/用户决定的事项**：
  1. 是否批准第 6.1 节的只读补充实验（尤其是不同亮度值复测与统一日志采集）。
  2. 是否批准另开阶段评估/实现方案 B（HUBP0 blank opt-in + fail-safe），或暂缓。
  3. 是否保持“不实现背光 fade（方案 C）”“无 gamma 调用证据前不实现 gamma LUT（方案 A）”的结论。

## 8. 子代理结论

- 是否达成阶段目标：是。已复核全部 6 份文件、解码 `RBFBBlHistRing` 并判定 H1/H2，给出只读补充实验与需批准事项，未改源码/测试/硬件。
- 是否可进入下一阶段：本次数据不支持 H1/H2 fade；在总指挥/用户批准前不申请写集扩展、不写任何驱动代码。下一步优先完成第 6.1 节的只读补充验证；若仍需实现过渡效果，需先批准方案 B 的写集与 fail-safe 设计。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
