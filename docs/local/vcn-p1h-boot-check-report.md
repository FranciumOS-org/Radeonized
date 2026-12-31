# VCN Phase 1h Boot Check Report（vcn-p1h）

> 只读分析。分支 `wujie14-680m`，基线 HEAD `9fbc0ad`（`git rev-parse --short HEAD` 确认；
> 工作区仅有用户未提交文件 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、
> `tools/re/__pycache__/`）。本报告的数据来源区分：
> - **用户回报（任务给定，逐字）**：同一 armed boot 内“打开 Infuse 前/后”的 `vcnst_*` 值；
>   任务背景说明该 boot 采集后已由用户删除 `-rbgpuvcnstat` 与 `-rbgpuvcnfw` 并重启，
>   子代理**没有**在该 boot 内做实时采集。
> - **子代理静态证据**：25G429 的 `build/re/AMDRadeonX6000`、`build/re/AMDRadeonX6000HWLibs`
>   反汇编/符号交叉引用（地址为主要证据；反汇编地址均来自当前 `build/re/` 提取物）。
>
> 子代理未改源码/测试/Makefile，未 sudo、未装/卸 kext、未改 boot-args、未重启、未 push、
> 未改 `main`，未做任何硬件访问或写入。

## 1. 任务与阶段

- 阶段：VCN Phase 1h（“采样器保持运行下打开 Infuse 播放器”的懒上电对照分析；Apple
  VCN 固件消费路径与 VCN 上电/初始化触发点的静态追踪；下一步方案排序）
- 基线提交：`9fbc0ad`（`docs(local): vcn-p1g boot check report and acceptance`）
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p1g-boot-check-report.md`、
  `docs/local/vcn-p1g-acceptance.md`、`docs/local/vcn-p1f-report.md`、
  `docs/local/vcn-p1c-boot-check-report.md`、`docs/JOURNAL.md`（`vcn-p0`/`vcn-p1`/
  `vcn-p1c`/`vcn-p1f`/`vcn-p1g` 条目）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1h-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1h` 条目（单独提交） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、默认行为、2cc stub、`-rbgpuhevc`、显示路径；
未做任何硬件写/读；未运行 `tools/load.sh`/`efi.sh`；未提交 `docs/local` 报告、
`tools/modeset.m`、`.vscode/`、缓存目录。

## 3. 分析

### 3.1 打开 Infuse 前后的同 boot 对照说明了什么

用户回报（逐字要点）转换为十六进制：

| 键 | 打开 Infuse 前 | 打开 Infuse 后 | 判读 |
|---|---|---|---|
| `vcnst_ctl_gbaddr` | 578 = **0x242** | 578 = **0x242** | 同采样 GC `GB_ADDR_CONFIG` 阳性对照正常且不变 |
| `vcnst_base` | 32256 = **0x7e00** | 同值 | base[1] 未变 |
| `vcnst_addrconfig/status/power/vcpucntl/mastint/softrst` | 全 **0xFFFFFFFF** | 全 **0xFFFFFFFF** | base[1] 六个 VCN 寄存器仍全 1 |
| `vcnst_b0_status` / `vcnst_b0_power` | **0xFFFFFFFF** | **0xFFFFFFFF** | base[0] 两个交叉探针仍全 1 |
| `vcnst_on` / `vcnst_verdict` / `vcnst_refusal` / `vcnst_wait` | 1 / 1 / 0 / 0 | 1 / 1 / 0 / 0 | 采样器正常、无拒绝、UNREADABLE 判定未变 |
| `vcnst_samples` | 560 | 584 | 采样器持续运行（+24） |

能得出的结论只有两条：
1. 采样器、读通道和同采样阳性对照在整个“打开 Infuse”窗口内保持有效（`0x242` 未变、
   `refusal=0`、`samples` 递增）。
2. 该窗口内 VCN base[1] 六个寄存器与 base[0] 两个探针**没有任何可观察变化**，仍全 1。

**Infuse 是否真的触发了 VideoToolbox/硬件解码请求：没有证据。** 已知基线（3gva，沿用
`docs/local/vcn-plan.md` §1 与 p1f/p1g 记录）表明：本机 VideoToolbox 的 15 个 encoder 都
没有 `IsHardwareAccelerated`，hardware-required 的 `VTCompressionSessionCreate` 返回
`-12908`，系统没有注册任何硬件解码器。因此仅“打开播放器”不能推断它创建了硬件
VideoToolbox 会话；即使 Infuse 走 AVFoundation/VideoToolbox，没有硬件解码器可选时
也会回退软件解码。本次仪表也没有记录 VT/`VTDecompressionSessionCreate` 或 Apple
VCN 会话计数，无法证明硬件解码路径被进入。

**这个实验是否有效测试了“Apple 懒上电”：不是有效测试。** 代码静态显示 VCN 只在
VCN 队列/上下文启动时才会走 `startQueue` → `initHardware` → VCN power/VCPU 寄存器
写入（见 3.3）；打开一个没有硬件解码器可用的播放器没有理由走到该路径。全 1 不变
与“Apple 从未尝试 VCN init”完全一致，**不能**用来否定懒上电，也不能用来证明 PSP
接受/拒绝固件。

### 3.2 静态追踪：Apple 25G429 如何消费 `ativvaxy_vcn3_1.dat`

#### 3.2.1 `getFirmware` 的调用链（`AMDRadeonX6000HWLibs`）

已确认的调用路径（`build/re/AMDRadeonX6000HWLibs` 反汇编）：

```
AMDFirmwareDirectory::getFirmware           0xc31cab0
  ← AmdTtlServices::getFirmware             0xc31efb0  (call at 0xc31eff3)
      ← AmdTtlServices::cosReadFirmware     0xc320440  (call at 0xc320485)
          ← internal_cos_read_fw            0xc2f30f9  (indirect cos callback *0xa0(%rcx))
              ← engine_3_0_set_fw_entry_info 0xc301008  (call at 0xc301080)
                  ← engine_sw_init          0xc2f3778  (call *0x3e8 at 0xc2f3a94)
                      ← vcn_sw_init         0xc2f2c8b  (call at 0xc2f2d37)
```

- `AMDFirmwareDirectory::getFirmware` 只有一个直接调用者：`AmdTtlServices::getFirmware`
  （`0xc31eff3`）；后者只有一个直接调用者：`cosReadFirmware`（`0xc320485`）。
- `cosReadFirmware` 由 `AmdTtlServices::initializeCos`（`0xc320bb0`）注册到对象
  `+0xf0`（`leaq ... cosReadFirmware` 在 `0xc320c92`，存入 `0xc320c99`）。
  `internal_cos_read_fw`（`0xc2f30f9`）经 `cos` 表 `+0xa0` 回调调用它（`callq *0xa0(%rcx)`
  在 `0xc2f3143`）；由于 `cos` 表基准在 `AmdTtlServices+0x50`，`+0xa0` 即对象 `+0xf0`。
- VCN 的 fw 入口函数是 `engine_3_0_set_fw_entry_info`（`0xc301008`）：它从
  `_vcn_hwip_to_fw_name_mapping`（`0xc7c0660`）取 3.1 的固件名并调用
  `internal_cos_read_fw`（`0xc301080`），随后把返回的缓冲区/句柄保存到引擎对象
  （`0xc3010a4-0xc3010d3`）。`engine_3_0_set_fw_entry_info` 由 `engine_init_pfn_ptr`
  （`0xc2f3aec`，安装到引擎对象 `+0x3e8`，见 `0xc2f3beb`）登记，由 `engine_sw_init`
  在 `0xc2f3a94` 通过 `callq *0x3e8` 调用；`vcn_sw_init`（`0xc2f2c8b`）在 `0xc2f2d37`
  调用 `engine_sw_init`。
- `vcn_sw_init` 本身是 VCN SWIP 入口：`_ipi_vcn_create_context`（`0xc318892`/`0xc31889d`）
  把 `vcn_sw_init`（`0xc2f2c8b`）和 `vcn_hw_init`（`0xc2f2e0f`）放进 SWIP 入口表并
  经 `_IpiSetSwipEntryPoints`（`0xc31890e`）注册。
- 对应到 X6000 启动路径：`AMDHardware::init`（`0xbe2ebb2`）在 `0xbe2f044` 调用
  `AMDHardware` vtable 槽 `0x600` = `AMDHardware::initializeHWEngines`（`0xbe2fcb8`）；
  后者循环 `hw+0x3b0` 的引擎并在 `0xbe2fcde` 调用引擎 vtable `+0x118` =
  `AMDVCN3HWEngine::init`（`0xbe4a65a`；VCN3 vtable `0xbf413a8` 的 `+0x118` 项
  `0xbf414d0` 指向它）。`init` 又把引擎登记到 HW 接口（`call *0x58`，`0xbe4a6c8`）。
  因此 `vcnfw_hits=1` 对应的是 **boot 阶段 VCN 引擎 SW init 的固件入口准备**。

#### 3.2.2 `vcnfw_hits=1` 的阶段与含义；是否等于“固件交给 PSP”

- `engine_3_0_set_fw_entry_info` 做的是“**读取固件并建立引擎固件入口/拷贝到引擎缓冲区**”
  （`internal_cos_read_fw` 成功后保存 `+0x278/+0x280/+0x288` 等字段），属于 HWLIB/引擎
  **SW init 的固件登记阶段**，不是 PSP 的硬件固件加载动作本身。它在一次 boot 中只会
  随一次 `vcn_sw_init` 走一次，VCN 两个引擎实例共享同一入口，因此 `vcnfw_hits=1`
  与“每 boot 一次 SW init 只读一次”一致，不能据此证明硬件接受。
- 注意：该 boot 只回报了 `vcnst_*`，未给出 `vcnfw_*` 的新读数；`vcnfw_hits=1`
  来自 p1c/p1f/p1g 同路径记录。
- PSP 侧的加载在另一个函数链：
  - `psp_hw_init`（`0xc2bbfe2`）调用 `psp_np_fw_load`（`0xc2c1404`）于 `0xc2bc13a`；
    `psp_power_up_event`（`0xc2bd1ba`）也在 `0xc2bd249` 调用 `psp_np_fw_load`（随后
    `psp_np_fw_restore`，`0xc2bd28f`）。
  - `psp_np_fw_load` 遍历 `psp+0x34a0` 的条目计数（`0xc2c1483`），逐条做能力检查并
    `psp_cmd_km_submit`（`0xc2c1679`，命令 6），之后由 `psp_np_fw_init`（`0xc2c0a98`）
    初始化条目表（`psp_hw_init` 中在 `0xc2bc3c7` 调用，入参来自调用者提供的列表）。
  - **该 PSP 路径不会直接调用 `getFirmware`**；`vcnfw_hits` 也不覆盖 PSP 的响应/状态。
- 因此：`vcnfw_hits=1` 已证“Apple 在 boot 的 VCN SW init 中向 `AMDFirmwareDirectory`
  查询过一次 `ativvaxy_vcn3_1.dat` 并取得 574800 字节对象（`vcnfw_size` 由 p1f/p1g
  记录）”，**不能**证明 PSP 接受了镜像；也不能证明它被写入了 VCN 硬件；更不能从
  该计数判断 PSP 的加载列表是否包含 VCN 条目（这需要确认传给 `psp_np_fw_init` 的
  列表，见下一步 A）。

### 3.3 VCN 上电/初始化的触发点

**boot 阶段（不写 VCN 电源/VCPU 寄存器）：**
- `AMDHardware::init` → `initializeHWEngines`（`0xbe2fcb8`）对 `hw+0x3b0` 的每个引擎
  调用 vtable `+0x118`；VCN3 解析为 `AMDVCN3HWEngine::init`（`0xbe4a65a`）。该函数只做
  引擎类型判定、`IAMDHWInterface` 登记（`*0x58`，`0xbe4a6c8`）、`AMDVCNHWEngine` 的
  `+0x128` 调用（分配通道/环，`0xbe4a6e0`），**函数内没有 VCN 寄存器写**。
- `AMDHardware::powerUp`（`0xbe300fc`）在 `0xbe3015c/0xbe3016c` 调 VCN 引擎的
  `powerUpHWEngines` / `startHWEngines`（vtable `+0x608/+0x618`）；这些经引擎
  `+0x138/+0x140/+0x148` 派发到 VCN3 的实现，而 VCN3 这几个槽是 `movb $1,%al; ret`
  的空桩（`0xbe4aa2e/0xbe4aa36/0xbe4aa3e`），**同样不写 VCN 寄存器**。
  即：boot 的引擎初始化/上电不会给 VCN 上电。

**运行期（VCN 队列启动才上电）：**
- `AMDAccelShared::CreateVcnContext`（`0xbde2090`）在 `0xbde2215-0xbde2220` 以
  channel 9 调用 VCN 引擎 vtable `+0x258` = `AMDVCNHWEngine::startQueue`（`0xbe48c4c`）；
  调用前还执行 `SetVCNClocks`（`0xbde21d9`）和 `SetVcnPMClientState`（`0xbde21ff`）。
- `AMDVCNHWEngine::startQueue` 在 `0xbe48cb8/0xbe48d64/0xbe48d7d/0xbe48dc7/0xbe48deb/`
  `0xbe48e04/0xbe48e6a/0xbe48e8a` 通过引擎 vtable `+0x2d0` 调用
  `AMDVCN3HWEngine::initHardware`（`0xbe4a976`；VCN3 vtable `0xbf41688` 对应
  `+0x2d0`）。`initHardware`（`0xbe4a976-0xbe4a9b6`）只是对接口 `+0x118` 的转发，
  `esi=0xc`（VCN 引擎 id），`ecx=0/1` 表示 init/release，并把 `eax==0` 作为 bool。
- HWLibs 的 VCN 电源/VCPU 写入都在 `engine_3_0_*`：
  - `engine_3_0_static_initialize`（`0xc2ff59b`）写 `mmUVD_STATUS`（0x80，`|4`，
    `0xc2ff60e`）、`mmUVD_VCPU_CNTL`（0x156，`|0x200`，`0xc2ff658`）、
    `mmUVD_MASTINT_EN`（0xa1，`&~2`，`0xc2ff681`）、`mmUVD_LMI_CTRL`（0x4a8，
    `|0x203100`，`0xc2ff702`）等；
  - `engine_3_0_disable_power_gating`（`0xc2ffa3c`）读/写 `mmUVD_POWER_STATUS`（0x4）；
    `engine_3_0_dpg_unsecure_initialize`（`0xc300364`）在 `0xc3003ea` 写
    `mmUVD_POWER_STATUS |= 0x104` 并做 SRAM 初始化。
  - 这些函数由 `engine_initialize`（`0xc2f4521`）调用；`engine_initialize` 的唯一
    直接调用点是 `vcn_start_queue`（`0xc2f4cf8`），而 `vcn_start_queue` 是
    `vcn_hw_init`（`0xc2f2e0f`）写入的 SWIP 队列入队入口之一（`0xc2f2e9a`/`0xc2f2f17`
    等表项）。
- 结论：代码中**确实存在**“VCN 队列/上下文创建时才调用 `initHardware` 并写
  `mmUVD_POWER_STATUS`/`mmUVD_VCPU_CNTL` 等寄存器”的懒上电路径；boot 不触发它。
  只有创建 VCN 上下文/启动 VCN 队列（当前需要 VideoToolbox/硬件解码会话能建立）才
  会走到。打开 Infuse 没有证明创建了这种会话。

**“Apple 是否尝试初始化但失败”有无只读状态可判：**
- 现有插件只有 `vcnst_*` 六个 base[1] 寄存器 + 两个 base[0] 探针 + 阳性对照；全 1
  只能说明块在采样时刻不应答，不能区分“未尝试”和“尝试了但失败”。
- 代码里有可只读查询的候选：`AmdTtlServices::queryFwLoadingStatus`（`0xc323900`）、
  `internal_cgs_query_fw_load_status`（`0xc2f31d7`）、`engine_vcn_query_fw_load_status`
  （`0xc2f436f`）和 `engine_vcn_fw_loaded`（`0xc2f4653`）；但**现有诊断键未接线**，
  需要新的只读代码/批准。Apple 的 `initHardware` 返回值也只保存在调用方寄存器/局部，
  当前没有向 ioreg 暴露的计数器。

### 3.4 下一步候选方案（按风险从低到高）

**A. 静态确认 Apple PSP 的 boot autoload 是否包含 VCN，并补只读 PSP 状态（最低风险）**
- 静态部分（无需新代码/重启/实机）：继续追踪 `psp_hw_init` 传给 `psp_np_fw_init` 的
  条目列表（`0xc2bc3ba-0xc2bc3c7`，入参来自 PSP 初始化输入结构），确认 VCN（引擎 id
  0xc / 对应 fw id）是否在 NP fw 列表内，以及 `psp_np_fw_load`（`0xc2bc13a`）是否在
  本机 boot 路径被执行；同时确认 `psp_power_up_event`（`0xc2bd249`）与 boot 路径的
  关系。判据：若列表含 VCN 且 boot 执行到 `psp_np_fw_load`，则“Apple 在 boot 把 VCN
  固件随 autoload 交给 PSP”有静态依据；否则 PSP 侧仍是盲区。
- 只读运行态部分（需新代码 + 用户安装/重启）：用已有只读入口（`queryFwLoadingStatus`
  或 Linux `psp_v13_0` 只读状态寄存器，前提是无 mailbox 写/无副作用）增加 opt-in 只读
  键。现有 `vcnfw_*` 仅覆盖目录命中，Apple 插件日志/`log show` 已证明不可靠（p1c），
  `RBGPULog` 512 行环会被覆盖。判据：PSP 回报 VCN fw 已加载/已认证 → 问题在 Apple
  的懒上电路径；回报未加载/失败 → PSP/固件问题。**风险低（只读），需用户批准新代码。**

**B. 只读 MM_INDEX 直读交叉验证（低-中风险）**
- 通过既有 probe 规则（只写 `MM_INDEX`/`MM_INDEX_HI`，不写其他寄存器）直接读取同一
  字节地址：VCN base[1] `0x1fa00`（`mmUVD_STATUS`）、base[0] `0x1e200`，对照 GC
  `0x98f8`（期望 0x242）。需要新的只读 probe 代码/工具并重新安装，**需要重启/实机**。
- 判据：直读非全 1 而 CGS 全 1 → 访问路径/访问器限制；直读也全 1 且对照正常 →
  VCN 块确实无应答（更偏向未上电/未初始化）。风险中低（MM_INDEX 索引写是既有规则
  允许的只读 probe 路径）。

**D. 通过 Apple 现有接口触发 VCN init 并观察（中风险，需用户批准）**
- 思路：让真正的 VCN 上下文创建发生（`AMDAccelShared::CreateVcnContext` 0xbde2090，
  它会调 `SetVCNClocks`、`SetVcnPMClientState`、`startQueue` channel 9），而不是仅
  打开播放器；这等价于需要可用的硬件解码会话（当前系统无硬件解码器注册、
  `VTCompressionSessionCreate` 硬件路径 -12908，因此 F1 阶段还做不到）。可行路线
  是修 `configureDevice` 的 VideoToolbox 属性/注册（`-rbgpuhevc` 已有部分 gate）或
  编写 opt-in 调用路径。需要新代码/批准/重启。
- 判据：VCN 上下文建立成功 → `startQueue`→`initHardware` 应执行，VCN `mmUVD_POWER_STATUS`
  /`mmUVD_VCPU_CNTL` 等寄存器应离开全 1；若仍全 1，则记录是否返回失败/拒绝码。
  **风险中，需用户批准，不能在本任务做。**

**C. 直接写 VCN 控制寄存器/调用 `initHardware`（最高风险，本任务不做）**
- 若走直接写，最少写集必须来自 Linux/Apple 的 `engine_3_0_*` 顺序：`mmUVD_POWER_STATUS`
  0x4、`mmUVD_VCPU_CNTL` 0x156、`mmUVD_STATUS` 0x80、`mmUVD_MASTINT_EN` 0xa1、
  `mmUVD_LMI_CTRL` 0x4a8 等，另加对应 ring/缓冲区分配与 PSP 固件已加载前置条件；
  这远不是“几个寄存器”的安全写。或者直接调用 Apple 的 `initHardware`（需要有效的
  engine/interface 对象与前置状态）。必须新增 opt-in token、默认关闭、用户批准；
  回滚为移除 token 并重启；风险高（可能卡死 VCN/PM，睡眠不支持）。判据：寄存器离开
  全 1 且 `initHardware` 返回成功；**本任务不做，仅列出**。

> 说明：方案 A 的静态部分无风险、先做；B 只需只读探针；D 需要 VideoToolbox/硬件
> 会话可见性；C 是最后手段。

### 3.5 本 boot 是否改变 p1g 结论

- **不改变**。p1g 的结论仍成立：同采样 GC 阳性对照 `0x242` 正常，VCN base[1] 六个与
  base[0] 两个寄存器全 1；通用读通道/地址窗/地址算术已排除，剩余核心问题是整块无
  应答（未上电/未初始化最可能，PSP 是否接受固件未判）。
- 本 boot 只增加一条负面观察：**保持采样器运行并打开 Infuse 后 VCN 仍全 1、样本数
  继续增长、对照仍 0x242**。这与“未触发 VCN 会话”一致，但不能证明 Apple 尝试过
  VCN 上电；也不能据此否定 PSP 接受。
- 阶段 1 判定：**固件注入成功（目录命中 `vcnfw_hits=1`、`vcnfw_size=574800`）已证；
  硬件接受固件仍无正面证据**。阶段门不放开。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` / `git branch --show-current` | `9fbc0ad` / `wujie14-680m` |
| 工作区 | `git status --short` | 仅用户未提交文件，无源码改动 |
| 静态读 | `objdump`/`nm`/`machoread.py` 读 `build/re/AMDRadeonX6000`、`build/re/AMDRadeonX6000HWLibs` | 见 §3.2/§3.3 地址链 |
| hosttest | 不需要（无源码改动） | 基线（p1g 已记录） |
| 硬件写 | 无 | 本子代理未做任何读/写 |
| 报告/日志 | 本报告（未提交）、JOURNAL `vcn-p1h` 条目（单独提交） | 见交付 |

## 5. 实机/用户验证

- **用户提供读数**（任务给定，逐字；同一 boot 打开 Infuse 前后）：
  - 前：`vcnst_addrconfig=4294967295`、`vcnst_b0_power=4294967295`、
    `vcnst_b0_status=4294967295`、`vcnst_base=32256`、`vcnst_ctl_gbaddr=578`、
    `vcnst_mastint=4294967295`、`vcnst_on=1`、`vcnst_power=4294967295`、
    `vcnst_refusal=0`、`vcnst_samples=560`、`vcnst_softrst=4294967295`、
    `vcnst_status=4294967295`、`vcnst_vcpucntl=4294967295`、`vcnst_verdict=1`、
    `vcnst_wait=0`。
  - 后：同值，`vcnst_samples=584`，`vcnst_verdict=1`、`vcnst_ctl_gbaddr=578`。
- **对照/回归**：同采样 GC 对照仍 `0x242`（578）；VCN base[1] 六个与 base[0] 两个
  仍全 1；采样器存活（+24）。本 boot 未提供显示合同键的新读数，本报告不把它们写成
  本 boot 的新观测。
- **未验证项**：Infuse 是否发起过 VideoToolbox/硬件解码请求；Apple 是否调用过 VCN
  `startQueue`/`initHardware`；PSP 是否接受/加载 `ativvaxy_vcn3_1.dat`；PSP NP fw
  列表是否包含 VCN；MM_INDEX 直读结果。

## 6. 风险与遗留

- 未闭合问题：VCN 块整体无应答的根因；PSP 对 VCN 固件的接受/加载状态；Apple VCN
  初始化时机与“是否尝试过”；VCN 特有访问限制（尚待 MM_INDEX 直读交叉验证）。
- 回滚路径：用户已在任务背景说明本 boot 采集后删除 `-rbgpuvcnstat` 与
  `-rbgpuvcnfw` 并重启；若后续重新武装，回滚仍为
  `sudo tools/efi.sh bootarg remove -rbgpuvcnstat`（必要时再移除 `-rbgpuvcnfw`）后重启；
  由用户执行。
- 需总指挥决定：是否批准 A 的只读 PSP 状态键（新代码 + 用户安装/重启）与/或 B 的
  MM_INDEX 只读 probe（新代码）；D 需要 VideoToolbox 硬件会话可见性，暂不启动；
  C 需用户明确批准且本任务不做。

## 7. 子代理结论

- 是否达成阶段目标：是（完成 Infuse 前后对照分析、Apple 固件消费路径与 VCN
  上电/初始化触发点的静态追踪，并给出候选方案排序）。
- 结论：打开 Infuse 前后 VCN 全 1 未变、对照组 0x242 正常、样本 560→584；这**不是**
  懒上电的有效测试，也没有证据表明 Infuse 建立了 VideoToolbox 硬件解码请求。静态
  证据显示 `vcnfw_hits=1` 来自 boot 期 VCN SW init（`vcn_sw_init`→`engine_sw_init`→
  `engine_3_0_set_fw_entry_info`→`internal_cos_read_fw`→`cosReadFirmware`→
  `AmdTtlServices::getFirmware`→`AMDFirmwareDirectory::getFirmware`），不等于 PSP 接受；
  PSP 通过 `psp_hw_init`/`psp_power_up_event` 调用 `psp_np_fw_load`（命令 6），但
  VCN 条目是否在该列表及加载结果仍未读数。VCN 懒上电路径为 VCN 队列启动
  `startQueue`→`initHardware`→HWLibs `engine_initialize`/`engine_3_0_static_initialize`
  （写 `UVD_POWER_STATUS` 0x4、`UVD_VCPU_CNTL` 0x156 等），boot 的
  `initializeHWEngines`/`powerUpHWEngines` 不写这些寄存器。下一步按风险：A（静态
  PSP autoload 确认 + 只读 PSP 状态）→ B（MM_INDEX 直读交叉验证）→ D（通过 Apple
  接口触发 VCN context/queue）→ C（直接写/调 initHardware，需批准，本任务不做）。
- 是否可进入下一阶段：否，阶段 1 硬件接受仍无正面证据；等待总指挥决定批准 A/B 的
  只读后续与重新武装采集。
- 子代理签名/日期：vcn-p1h，2026-12-31。
