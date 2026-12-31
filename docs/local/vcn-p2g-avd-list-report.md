# VCN Phase 2g 报告：AppleGVA 的 AVD GPU accelerator 列表为何为空（vcn-p2g）

> 分支 `wujie14-680m`，HEAD `903f975fa05651ae66b8db57a4ad95b6914778a6`（`git rev-parse HEAD` 确认）；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入。
> 本任务为**纯静态 + 只读日志分析**：未改源码/测试/Makefile；未 sudo；未安装/卸载 kext；未改 boot-args；未重启；未 push；未改 main；未运行 `vtdec`；未读 NootedRed/NootRX。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2g` 条目；本报告与 `docs/local` 不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2g（只读定位 AppleGVA `AVDCreateGPUAccelerators` 的 AVD 列表为空的原因）
- 基线提交：`903f975fa05651ae66b8db57a4ad95b6914778a6`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p2f-boot-check-report.md`、`docs/local/vcn-p2f-acceptance.md`、`docs/local/vcn-p2d-acceptance.md`、`docs/local/vcn-p2c-report.md`；`docs/JOURNAL.md` 的 `vcn-p2c/p2d/p2f` 条目。
- 回答的问题：`0x7ffa43422140` 的 AVD 列表由谁填充；`0x7ffa0c5ecbac` 的过滤条件；`AVDCreateGPUAccelerators` 看到空列表的直接原因；只读证据与下一步建议。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2g-avd-list-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p2g` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile；未改 boot-args；未安装/卸载 kext；未 sudo；未重启；未 push；未运行 `vtdec`；未跑任何 GPU/PSP/VCN 寄存器或 mailbox 写；未读 NootedRed/NootRX。

## 3. 静态分析结论

### 3.0 地址基线（本机 macOS 26.7.4 25G429 重新推导，规则 41）

`env -u DYLD_INSERT_LIBRARIES tools/re/dscbase.sh /System/Library/PrivateFrameworks/AppleGVA.framework/Versions/A/AppleGVA`

→ `7ffa0c5c9000 eac00`。与 p2f 的 macOS 26.7.2 地址锚点一致；以下地址均在本机 cache 重新核对：

- 错误串 `"GVA error: AVDCreateGPUAccelerators: Error loading GPU renderer"` = `0x7ffa0c699407`，唯一 `lea` 引用点 `0x7ffa0c5ed332`。
- 列表查询函数 `0x7ffa0c5ecbac`（下称 `AVDGetGPUAccelerators`，名字来自函数内错误串 `0x7ffa0c699814`）。
- 列表加载函数 `0x7ffa0c5ed50a`（下称 `AVDLoadAllGPUAccelerators`，名字来自函数内错误串 `0x7ffa0c699ad7`/`0x7ffa0c69950e`）。
- 调用者 `0x7ffa0c5ed01c`（`AVDCreateGPUAccelerators`，复数）与单数入口 `0x7ffa0c5ec7a6`（p2f 已定位；其内部也调 `0x7ffa0c5ec956` → 同一 `0x7ffa0c5ecbac`）。
- 副本确认：`0x7ffa0c5ed065` 调用 `0x7ffa0c5ecbac`；`0x7ffa0c5ed07b` 判空后跳到 `0x7ffa0c5ed32d`，打印错误并返回 `0xa`（`0x7ffa0c5ed374`）。

### 3.1 谁填充 `0x7ffa43422140`：`AVDLoadAllGPUAccelerators` 从 IORegistry 扫描

`0x7ffa43422140` 是一个**链表头**；节点在堆上分配，大小 `0x468`（`movl $0x468,%edi` + `calloc` 于 `0x7ffa0c5edb9c-0x7ffa0c5edbc7`）。写入该全局的指令只有两处（对 AppleGVA 执行区间做 RIP-relative 扫描，11 个引用）：

1. **`0x7ffa0c5ec475`**（函数 `0x7ffa0c5ec1d2`，离线/内置 codec 插件表路径）：`0x7ffa0c5ec46b` 取旧头，`0x7ffa0c5ec475` 写新头；新节点的 device id 由 `0x1080000 | 表项` 合成（`0x7ffa0c5ec487-0x7ffa0c5ec498`），名字写 `/MacOS/...`，并直接置 `0x463=1`（`0x7ffa0c5ec4c5`）。不是在线 GPU accelerator 路径。
2. **`0x7ffa0c5edbca`**（函数 `0x7ffa0c5ed50a` = `AVDLoadAllGPUAccelerators`）：在线 GPU accelerator 路径。`0x7ffa0c5edbc0` 取旧头，`0x7ffa0c5edbca` 写新头。

`AVDLoadAllGPUAccelerators` 的具体扫描/接受条件（全部来自反汇编）：

| 步骤 | 地址/指令 | 条件 |
|---|---|---|
| 枚举对象 | `0x7ffa0c5ed935` 字符串 `IOService`；`0x7ffa0c5ed948` `IOServiceGetMatchingServices` 风格调用 | 枚举全部 `IOService`（不是只匹配 `IOAccelerator` 类） |
| 属性筛选 1 | `0x7ffa0c5ed986-0x7ffa0c5ed999`：对每个服务查 `IOGVACodec`（CFString `0x7ffa413b1820`） | 必须有 `IOGVACodec` 属性（只判存在，**不比较值**） |
| 排除 eGPU | `0x7ffa0c5ed9a9-0x7ffa0c5ed9c4`：查 `IOPCITunnelled`（`0x7ffa413b1980`），有则打印 `skip eGPU in 32 bit mode` 并跳过 | 我们的节点无该属性，通过 |
| 属性筛选 2 | `0x7ffa0c5eda7f-0x7ffa0c5edb48`：查 `IODVDBundleName`（`0x7ffa413b1940`）并拼 bundle 路径 | 必须有 `IODVDBundleName`；我们的节点有 |
| 创建节点 | `0x7ffa0c5edbb0-0x7ffa0c5edc1c` | 节点 `+0x450` = IOService id；`+0x460=1`；名字 `+0x28` = bundle 名 |
| 设备 id | `0x7ffa0c5edc21-0x7ffa0c5edc68`：查 `IOVARendererID`（CFString `0x7ffa413b1960`）并转换 | 必须有整数 `IOVARendererID`，存入 `+0x428`；缺失则打印 `IOVARendererID property not found` |
| 插件加载 | `0x7ffa0c5edd5b` 调 `0x7ffa0c5ec533` | `0x7ffa0c5ec533` 按 `/System/Library/Extensions/<bundle>.bundle/Contents/MacOS/`（或 `/Library/GPUBundles/`，字符串 `0x7ffa0c6919f0`/`0x7ffa0c691a05`）dlopen，`dlsym` `AVD_CreateAVDAccelerator`（`0x7ffa4341ecc0`）和 `AVD_DestroyAVDAccelerator`（`0x7ffa4341ecf0`），存 `+0x438`/`+0x440`；失败则删节点（`0x7ffa0c5eddb1`） |
| 激活 | `0x7ffa0c5edd06-0x7ffa0c5edd3d`：再次查 `IOGVACodec` | 有则置 `+0x463=1` 并把值写入 `+0x8`（最多 `0x20` 字节） |

> 本机节点实况（见 §4）：`IOGVACodec=AMDVCN2`、`IODVDBundleName=AMDRadeonVADriver2`、`IOVARendererID=16908292 (0x1020004)`、无 `IOPCITunnelled`。四条属性条件全部满足；VA2 bundle 也实际被进程映射（p2f `vmmap`）。因此**“驱动被扫描但被拒绝”不是 LoadAll 阶段发生的**。

### 3.2 `0x7ffa0c5ecbac`（AVDGetGPUAccelerators）的过滤：board-id 门

`0x7ffa0c5ecbac` 遍历链表，把节点分成两组：

- 第一组（设备 id `0x1080001..0x1080020`，bitmask `0x8000808b`，另有 `0x1080080`）→ 存进单个寄存器 `%r14` / 局部 `-0x150`（`0x7ffa0c5eccdb`）。
- 第二组（AMD 组）→ 存进 `-0x130(%rbp,...)` 数组（`0x7ffa0c5ecce7-0x7ffa0c5ecd02`），掩码 `0x15`：
  - `0x1020000..0x1020004` 中 bit0/2/4（`0x1020000`、`0x1020002`、`0x1020004`）；
  - `0x1040002/0x1040004/0x1040008`（`0x45`）；
  - `0x1080001..` 的部分与 `0x1080080`（见 `0x7ffa0c5ed134-0x7ffa0c5ed18d` 的同一 device-id 判定）。
- 本机 `IOVARendererID = 0x1020004` 落在**第二组**（`0x7ffa0c5eccf2 btl %edi,%ecx`，ecx=0x15；bit4=1），所以进数组，不设置 `%r14`。

**空列表的直接逻辑（0x7ffa0c5ecdc8 起）：**

1. `0x7ffa0c5ecdd6` 调用 `0x7ffa0c5ee1bf` 取 `board-id`（该函数读取 `IOPlatformExpertDevice` 的 `"board-id"` 属性，字符串 `0x7ffa413b18c0` = `board-id`；返回值在 `-0x158(%rbp)`），`0x7ffa0c5ecddb` 载入 `%r12`；若为空则 `0x7ffa0c5ece77` 打印 `GVA error: AVDGetGPUAccelerators, invalid boardId`。
2. 依次与三个硬编码 board-id 比较（`CFEqual` 型调用 `0x7ffa0c68f234`）：
   - `0x7ffa0c699893` `Mac-F60DEB81FF30ACF6`（`0x7ffa0c5ecdeb`）→ 命中走 `0x7ffa0c5ecea3`；
   - `0x7ffa0c69987e` `Mac-7BA5B2D9E42DDD94`（`0x7ffa0c5ece02`）→ 命中走 `0x7ffa0c5ecf03`；
   - `0x7ffa0c6998a8` `Mac-27AD2F918AE68F61`（`0x7ffa0c5ece19`）→ 命中走 `0x7ffa0c5ecf25`。
3. **都不命中** → `0x7ffa0c5ece30`：`testq %r14,%r14`；`0x7ffa0c5ece33 je 0x7ffa0c5ecfe5`。我们的 `%r14` 为空（第二组不进 `%r14`），**第二组的 AMD 数组被丢弃**，函数返回空 vector。
4. 先于 board-id 的 force 旁路（`0x7ffa0c5ecd50-0x7ffa0c5ecdc2`）：从 `CFPreferences` 域 `com.apple.AppleGVA`（`0x7ffa413b1780`）读取四个 boolean：
   `gvaForceAMDAVCDecode`（`0x7ffa413b1840`）、`gvaForceAMDAVCEncode`（`0x7ffa413b1860`）、`gvaForceAMDHEVCDecode`（`0x7ffa413b1880`）、`gvaForceAMDKE`（`0x7ffa413b18a0`），按 flow_id 匹配：
   - flow_id == `2` && `gvaForceAMDAVCDecode` → force
   - flow_id == `0xb` (11) && `gvaForceAMDAVCEncode` → force
   - flow_id == `0xe` (14) && `gvaForceAMDHEVCDecode` → force
   - `gvaForceAMDKE` 单独任意 flow → force
   命中则跳到 `0x7ffa0c5ece4d`，打印 `AVDGetGPUAccelerators, force AMD for flow_id %d` 并追加第二组数组。
5. 本机实测：`ioreg -c IOPlatformExpertDevice -d 2` → `"board-id" = <"Mac-5F9802EFE386AA28">`（`model` = `MacBookPro16,2`）；**不在三个硬编码 board-id 中**。且 `defaults read com.apple.AppleGVA` → `Domain com.apple.AppleGVA does not exist`，四个 force 标志都不存在 → 走不到 force 旁路。

**为什么不是“全局链表本身为空”的更多证据：** 若遍历后 `%r14==NULL` 且第二组计数 `r8d==0`，函数会在 `0x7ffa0c5ecd27` 打印 `"GVA error: AVDGetGPUAccelerators, no plugin "`（字符串 `0x7ffa0c699814`）再返回空。本 boot 的日志中该行不存在（`eventMessage CONTAINS "AVDGetGPUAccelerators"` 只命中 `log` 命令自身的参数行），但同时 `AVDCreateGPUAccelerators: Error loading GPU renderer` 出现 6 次；即**列表非空/被扫描过**，但被 board-id 门丢弃。该门在 force 检查之后、返回之前，正好覆盖“有 AMD 节点但返回空”的路径。

### 3.3 调用者为什么报错：`0x7ffa0c5ed01c` 的判空

- `0x7ffa0c5ed062-0x7ffa0c5ed065` 把 `0x7ffa0c5ecbac` 的返回 vector 放进 `-0x190(%rbp)`。
- `0x7ffa0c5ed06a` 取 begin (`r15`) / end (`r12`)；`0x7ffa0c5ed07b` `cmpq %r12,%r15; je 0x7ffa0c5ed32d` —— **返回空即直接进错误**。
- `0x7ffa0c5ed32d` 置 `ebx=0xa`，`0x7ffa0c5ed332` 引用错误串 `0x7ffa0c699407`，调用日志后由 `0x7ffa0c5ed374` 返回 `0xa`。
- 即使 vector 非空，该函数在 `0x7ffa0c5ed125-0x7ffa0c5ed197` 还会再按 device id 过滤一遍（同样接受 `0x1020004`），并检查节点 `+0x438` 的回调非空；本机尚未到这一步。
- 所以 p2f 的结论“空列表 → Error loading GPU renderer”在指令级成立，**但“空”是 `AVDGetGPUAccelerators` 返回的过滤结果，而不是 IORegistry 里没有 AMD AVD 节点**。

### 3.4 单数入口 `0x7ffa0c5ec7a6`

`0x7ffa0c5ec7a6`（`AVDCreateGPUAccelerator`）经 `0x7ffa0c5ec956` → `0x7ffa0c5ecbac`，同样的 board-id 门；因为 `%r14` 为空且 AMD 数组被丢弃，`0x7ffa0c5ec7e3` 判空后走 `0x7ffa0c5ec87a` 的 `"GVA error: AVDCreateGPUAccelerator: Error loading GPU renderer"`。p2f 日志中的 `vtdec[...] AVDCreateGPUAccelerator` 行与此一致。

## 4. 证据汇总（只读命令/结果）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 版本/基线 | `sw_vers`; `uname -a`; `git rev-parse HEAD` | macOS 26.7.4 (25G429); Darwin 25.6.0; `903f975fa05651ae66b8db57a4ad95b6914778a6` |
| AppleGVA base | `env -u DYLD_INSERT_LIBRARIES tools/re/dscbase.sh /System/Library/PrivateFrameworks/AppleGVA.framework/Versions/A/AppleGVA` | `7ffa0c5c9000 eac00` |
| 错误串 xref | `dsc.py xref` / `dscdis.sh` | `0x7ffa0c699407` ← `lea` at `0x7ffa0c5ed332`（唯一） |
| 列表写入者 | 自写 RIP-relative 扫描 AppleGVA 文本（opcode 0x89/0x8b 等） | 写 `0x7ffa43422140`：`0x7ffa0c5ec475`（`0x7ffa0c5ec1d2`）与 `0x7ffa0c5edbca`（`0x7ffa0c5ed50a` `AVDLoadAllGPUAccelerators`） |
| 属性键名 | `dsc.py` 解 CFString + `strings` | `IOGVACodec`（`0x7ffa0c6992eb`）、`IODVDBundleName`（`0x7ffa0c699ac7`）、`IOVARendererID`（`0x7ffa0c699b8a`）、`IOPCITunnelled`（`0x7ffa0c699c23`）、`board-id`（`0x7ffa413b18c0`）、域 `com.apple.AppleGVA` |
| board-id 硬编码表 | 解引用 `0x7ffa413b...` + `strings` at `0x7ffa0c699840` | `Mac-7BA5B2D9E42DDD94`、`Mac-F60DEB81FF30ACF6`、`Mac-27AD2F918AE68F61` |
| 本机 board-id | `ioreg -c IOPlatformExpertDevice -d 2` | `"board-id" = <"Mac-5F9802EFE386AA28">`，`"model" = <"MacBookPro16,2">`（不在上表） |
| GVA force 偏好 | `defaults read com.apple.AppleGVA` | `Domain com.apple.AppleGVA does not exist`（四个 force 键均无） |
| 本 boot 日志（GVA） | `/usr/bin/log show --last boot --style compact --info --debug --predicate ...` | `AVDCreateGPUAccelerators: Error loading GPU renderer` 6 次（20:42 / 21:33 / 21:37 等）；`AVDGetGPUAccelerators`/`invalid boardId`/`LoadAllGPUAccelerators`/`force AMD` 无 AppleGVA 行（5 条命中均为 `log` 命令自身参数行）；`vtdec` 条目见 p2f 报告 |
| 本 boot 节点属性 | `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -w0` | `IODVDBundleName=AMDRadeonVADriver2`、`IOGVACodec=AMDVCN2`、`IOVARendererID=16908292`、`IOGVAHEVCDecode/Encode=1`、caps 2/2；无 `IOPCITunnelled` |
| 插件发布状态 | `ioreg -rc RembrandtGPUPeer`（截取 diag） | `vahw_on=1`、`vahw_refusal=0`、`vahw_set=63`、`vahw_readback_bundle/codec=3`、`vahw_dec/enc=3`、`vahw_caps_dec/enc=2`、`vcnst_on=1`、`vcnst_verdict=1`（vcnst 全 1 与 p2f 一致） |
| VA2 符号 | 无磁盘文件（cache-resident）；p2f `vmmap 585` 已证映射 | 未在本会话重跑 `vmmap`；bundle 存在性由 `0x7ffa0c5ec533` 的加载路径与 p2f vmmap 支撑 |
| 硬件/源码写 | 仅只读命令与本报告写入 | 无寄存器/mailbox 写；无源码/测试/Makefile 改动 |

## 5. 实机/用户验证

- 用户 p2f 已提供：`-rbgpuvcnfw -rbgpuvahw -rbgpuvcnstat` boot 上 H.264 `-12913`、HEVC `1`，日志 `AVDCreateGPUAccelerators: Error loading GPU renderer`，VCN 全 1。
- 本会话只读复核了同一 boot 的 `vahw`/`vcnst`、`ioreg` 属性、日志与 board-id；**未运行 `vtdec`**，未产生新的硬件轨迹。
- **已证（静态 + 只读）**：
  1. `0x7ffa43422140` 由 `AVDLoadAllGPUAccelerators`（`0x7ffa0c5ed50a`）+ 离线表路径（`0x7ffa0c5ec1d2`）填充；在线路径按 `IOGVACodec`/`IODVDBundleName`/`IOVARendererID` 枚举 IOService，`0x1020004` 属于其接受的 AMD device-id 集合。
  2. `AVDGetGPUAccelerators`（`0x7ffa0c5ecbac`）在把 AMD 数组返回前做 board-id 比较；本机 `Mac-5F9802EFE386AA28` 不命中三个硬编码值，且四个 `gvaForceAMD*` 偏好不存在 → 返回空 vector。
  3. `AVDCreateGPUAccelerators` 在 `0x7ffa0c5ed07b` 判空后打印 `0x7ffa0c699407` 并返回 `0xa`。
- **未验证（不得声称）**：
  1. 在 `defaults`/CFPreferences 中设置 `gvaForceAMDHEVCDecode`（或 `gvaForceAMDAVCDecode`）后，`AVDGetGPUAccelerators` 是否真的进入 force 分支并返回 VA2 节点；以及随后 `AVD_CreateAccelerator` 是否成功创建、是否进入 `CreateVcnContext`。
  2. 具体失败调用所用的 flow_id 是否正是 14（HEVC 解码）/2（AVC 解码）——这些是代码中的 flow 常量与偏好名的直接对应，未在本次运行中抓取。
  3. VA2 bundle 在本 boot 的 dlopen/dlsym 是否每一步成功（p2f 的 `vmmap` 只证映射，未证 dlsym）。
  4. 是否有其它系统组件（WindowServer 等）或硬件/固件侧限制在本路径之后继续阻断。

## 6. 下一步建议（按风险）

1. **只读复核（零风险，无需重启/新代码）**
   - 记录 `board-id`、`defaults read com.apple.AppleGVA`、`ioreg` 节点属性、本 boot GVA 日志（本报告已做）。
   - 如需一次定向日志：等用户下一次运行 `vtdec` 时用 `/usr/bin/log stream --level debug --predicate 'process == "VTDecoderXPCService" OR process == "vtdec"'` 抓取，观察是否出现 `AVDGetGPUAccelerators, force AMD for flow_id %d` 或 `no plugin`（当前 boot 未运行 `vtdec`，本会话不自行触发）。
2. **最低风险的功能性实验（用户执行；不改代码；可回滚）**
   - 在 `com.apple.AppleGVA` 偏好域中为当前用户设置对应的 force 键（例如 HEVC 解码：`defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true`；H.264 解码：`defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true`），然后运行现有 `vtdec` HEVC 用例并看日志/结果。
   - 预期：进入 `force AMD` 分支 → 返回 `0x1020004` 的 AMD 节点 → 尝试 `AVD_CreateAccelerator`；即使仍失败，也会把失败点推进到 VA2/VCN 侧。
   - 回滚：`defaults delete com.apple.AppleGVA`（或删单个键）。风险：这是系统级偏好，会影响该用户所有 AppleGVA 调用；**不是**源码修改，也不是 boot-arg；本任务不执行。
3. **不改属性的说明**：不需要补 `IOGVA*` 键/匹配；本机 `vahw_set=63`，`IOGVARendererID` 也在 `AVDGetGPUAccelerators` 的允许集合内；缺的是 board-id 门而非节点属性。不要凭猜测增加 `IOGVADeviceNodeName`/`IOGVACaps`/`IOGVAEngine`（官方 Navi21 personality 中不存在，p2f 已证）。
4. **更高风险（若 force 实验被否决或仍失败才考虑）**：需要新代码（例如通过 Lilu 对 AppleGVA 的 board-id 分支做条件补丁，或使用允许列表中的 SMBIOS board-id）；属新阶段，需总指挥批准与单独 boot 验证，本任务不实现。
5. **更远的下一步**：仅当 force 实验证明 `AVD_CreateAccelerator` 被调用后，才继续观察 VA2/VCN；2cc stub 仍只影响编码通道，不是解码的前置条件。

## 7. 子代理结论

- **AVD 列表为何为空（核心结论）**：不是 IORegistry 没有 AMD AVD 节点，也不是 VA2 驱动被 LoadAll 拒绝。`AVDLoadAllGPUAccelerators`（`0x7ffa0c5ed50a`，写 `0x7ffa43422140` 于 `0x7ffa0c5edbca`）用 `IOGVACodec`/`IODVDBundleName`/`IOVARendererID` 枚举出 AMD 节点（本机 `0x1020004` 属允许集合）。但 `AVDGetGPUAccelerators`（`0x7ffa0c5ecbac`）在返回前用硬编码 board-id 列表（`Mac-F60DEB81FF30ACF6` / `Mac-7BA5B2D9E42DDD94` / `Mac-27AD2F918AE68F61`）过滤第二组 AMD 设备；本机 board-id `Mac-5F9802EFE386AA28` 均不命中，且 `com.apple.AppleGVA` 域不存在、四个 `gvaForceAMD*` 均为 false → 不带 force 的第 4 步条件不满足 → 返回空 vector。`AVDCreateGPUAccelerators` 在 `0x7ffa0c5ed07b` 判空 → `0x7ffa0c5ed32d` 打印 `Error loading GPU renderer` 并返回 `0xa`。
- 这与本 boot 日志一致：有 6 次 `AVDCreateGPUAccelerators: Error loading GPU renderer`，没有 `AVDGetGPUAccelerators, no plugin`（说明原始链表并非完全没有条目，而是被 board-id 门丢弃），也没有 `invalid boardId`/`LoadAllGPUAccelerators` 行。
- 下一步按风险：先做只读确认；然后由用户做 `defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode`（及/或 `gvaForceAMDAVCDecode`）的 force 旁路实验，观察是否进入 `AVD_CreateAccelerator`；不改源码/不补属性；若 force 路线被否决才考虑新代码（需批准）。
- 是否达成阶段目标：是（静态 + 只读定位到直接逻辑与 board-id 证据）；是否可进入下一阶段：等待总指挥决定是否批准 force 偏好实验。
- 子代理签名/日期：vcn-p2g，2026-12-31
