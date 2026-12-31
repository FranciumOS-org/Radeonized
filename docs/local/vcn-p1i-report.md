# VCN Phase 1i 静态分析报告（vcn-p1i）

> 纯静态分析。分支 `wujie14-680m`，基线 HEAD `c1ab7aa`（`git rev-parse --short HEAD`
> 确认）。本报告只用 25G429 提取物（`build/re/AMDRadeonX6000HWLibs` 等）与仓库内
> Linux 参考/固件文件；不包含新的实机读数，也不把静态推断写成实机结论。
> 子代理未改源码/测试/Makefile，未 sudo、未装/卸 kext、未改 boot-args、未重启、
> 未 push、未改 main，未做任何硬件访问或写入。

## 1. 任务与阶段

- 阶段：VCN Phase 1i（Apple PSP `psp_np_fw_load` 的固件条目来源与 VCN 固件去向的
  纯静态确认；Linux `AMDGPU_UCODE_ID_VCN`/TOC 对照）
- 基线提交：`c1ab7aa`（`docs(local): vcn-p1h boot check report and acceptance`）
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p1h-boot-check-report.md`、
  `docs/local/vcn-p1h-acceptance.md`、`docs/local/vcn-p0-hardware-report.md`、
  `docs/local/vcn-p1-report.md`、`docs/JOURNAL.md`（`psp_np_fw_load`/`2jb`/`2je` 等条目）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1i-report.md` | 新建本报告（不提交） | 否（只读静态分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1i` 条目（仅提交该文件） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、默认行为、2cc、`-rbgpuhevc`、显示路径；
未运行 `tools/efi.sh`/`tools/load.sh`；未读 NootedRed/NootRX；未提交 `docs/local` 报告、
`tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`。

## 3. 分析（实现说明）

### 3.1 `psp_np_fw_load`（0xc2c1404）是通用列表提交器，不按 IP 名取固件

关键指令与偏移（`build/re/AMDRadeonX6000HWLibs`，`build/re/hwlibs.dis:88562` 起）：

- 入口检查 `psp+0x34a0` 的条目计数（`0xc2c1483`）；为 0 直接返回 0。
- 条目区起始 `psp+0x2c08`（`psp_np_fw_init` 在 `0xc2c0ad6` 用 `memcpy` 把调用者
  的 `count*0x28` 字节复制进来；`0xc2c0a98`）。`psp_np_fw_load` 以 `psp+0x2c20`
  （= 条目 +0x18）为游标、步长 `0x28`：
  - 固件 ID：`movl -0x14(%r12), %r15d`（`0xc2c14e7`，即条目 **+0x04**）
  - 标志：条目 **+0x08**
  - 源缓冲区指针：`movq -0x8(%r12), %rsi`（`0xc2c15d9`，即条目 **+0x10**）
  - 大小：`movl (%r12), %edx`（`0xc2c15d5`，即条目 **+0x18**）
  - 句柄/附加字段：条目 **+0x1c/+0x20**
- 对每个条目：先调用 `_psp_np_fw_load_capability_check`（`0xc2c152a`）；ID 为 0x37
  时跳过；再检查 `psp+0x34a4[index] == 1`（`0xc2c1537`；该数组由 `psp_np_fw_init`
  对 `i < count` 初始化为 1，`0xc2c0b84`）。
- 按 `psp+0x28` 的 bit0 选择 PSP 缓冲区组：置位时目的指针为 `psp+0x20f8` 指向的
  缓冲区、GPU 地址为 `psp+0x20e8` 的值；否则为 `psp+0xb48`/`psp+0xb38`
  （`0xc2c1550-0xc2c1595`）。`memcpy(dest, entry.buf, entry.size)` 在 `0xc2c15e5`。
- 在栈上 (`rbp-0x400`) 组 PSP **cmd 6** 命令（`0xc2c160a`：`movl $6`）：
  - `+0x04/+0x08` = 目的 GPU 地址低/高 32 位（`0xc2c1625-0xc2c1636`）
  - `+0x0c` = size（`0xc2c161f`）
  - `+0x10` = fw ID（`0xc2c1614`）
  - `_psp_cmd_km_buf_prep`（`0xc2bff3d`）在 `0xc2c003d` 调 `_psp_cmd_km_fw_id_map`
    （`0xc2c05dc`，表 `0xc637614`，按 `id-1` 索引）把 ID 换成 `GFX_FW_TYPE`
- `_psp_cmd_km_submit`（`0xc2bfdd2`）调用点在 `0xc2c1679`；非 0 → 失败打印并返回 2。
  submit 成功后设置每 ID 状态 `psp+0xb58+0x64*(id-1)` = 2（`0xc2c165e`），并把目的
  缓冲区首 dword 存入该结构 `+0x60`（`0xc2c1645-0xc2c1653`）。
- 全部成功后返回 0（`0xc2c1744`）。

因此 `psp_np_fw_load` 自己**没有 VCN/按名字的硬编码表**；它遍历的是 PSP 对象中由
`psp_np_fw_init` 复制进来的 0x28 字节记录表。VCN 是否在表内，取决于该表的上游
（§3.2）。

### 3.2 列表上游：`_IpiSetFwEntry` → `psp_hw_init` → `psp_np_fw_init`

- TTL 设置项数组：`ttl+0xa8`，步长 0x28，计数 `ttl+0x7b0`。`_IpiSetFwEntry`
  （`0xc30d6cf`）校验 `id <= 0x2c`（`0xc30d6d5`）后把 5 个 qword 拷入
  `ttl+0xa8+count*0x28`（`0xc30d6f7-0xc30d717`）并自增计数（`0xc30d71f`）。
- `_ipi_psp_hw_init`（`0xc315f5b`）读取 `ttl+0x7b0` 与 `ttl+0xa8` 条目，经
  `_ipiPspCgsFwToPspFw`（`0xc3163d9`；表 `0xc77c5ec`，默认 `0x37`）转换，并用
  `_IpiPspSetFwFlags`（`0xc3163f6`）算标志，组装新的 0x28 字节 PSP 表（字段：
  `+0x10`=buffer ptr 来自 TTL `+0x8`；`+0x18`=size 来自 TTL `+0x10`；`+0x1c`=
  TTL `+0x14`；`+0x20`=TTL `+0x18`）。调用 `_psp_hw_init` 的位置在 `0xc316358`。
- `_psp_hw_init`（`0xc2bbfe2`）在 `0xc2bc3c7` 调 `_psp_np_fw_init`（`0xc2c0a98`），
  入参取调用者结构的 `+0x4`（count）与 `+0x8`（ptr）（`0xc2bc3ba-0xc2bc3c7`）。
  随后 `_psp_hw_init` 走硬件初始化，再在 `0xc2bc13a` 调 `_psp_np_fw_load`；
  成功后把 `psp_get_firmware_load_status` 写入服务表 `+0x10`（`0xc2bc150-0xc2bc157`）。
- **VCN 条目的注册点**：`_ipi_vcn_sw_init_instance`（`0xc318a31`）在 VCN SWIP
  回调（`vcn_sw_init`，`0xc2f2c8b`）成功后（`0xc318d3a` 检查回调输出 `+0x28`
  非 0），用回调输出组 TTL 记录并调用 `_IpiSetFwEntry`（`0xc318daf`）：
  - 记录 `+0x00` = `0x14`（VCN 实例 0）或 `0x15`（实例 >0）：`0xc318d8c-0xc318d96`
    （`xorl $0x15, %ecx`；`testl %eax,%eax` 为 0 时得到 0x14，否则 0x15）
  - 记录 `+0x08` = 回调输出 `+0x30`（= engine buffer 指针）
  - 记录 `+0x10` = 回调输出 `+0x38`（= size）
  - 记录 `+0x18` = 回调输出 `+0x40`（= memory handle）
  - 该调用还要求门铃范围分配成功（`_ttlDevGetDoorbellRange` 返回值
    `%r12b != 0`，`0xc318d9f`），正常裸机路径满足。
- ID 转换证据（数值由表直接读出）：
  - `_ipiPspCgsFwToPspFw` 表 `0xc77c5ec`：CGS **20 → PSP 14**，CGS **21 → PSP 42**。
  - `_psp_cmd_km_fw_id_map` 表 `0xc637614`（按 id-1）：PSP **14 → GFX 13**
    （`GFX_FW_TYPE_VCN`；Linux `psp_gfx_if.h`），PSP **42 → GFX 58**。
  - `_psp_print_fw_load_failure_msg` 的 switch（表 `0xc2c132c`）：id 14 →
    `"VCN0 FW failed to load"`；id 42 → `"VCN1 FW failed to load"`
    （字符串交叉引用已验证）。
- 能力检查 `_psp_np_fw_load_capability_check`（`0xc2c0bca`）：在 `psp+0x7d94`
  属于 {3,4} 且 `psp+0x3920` 落在 0x27..0x2f 时只放行 id 0x2a/0x0e；否则放行。
  即 VCN 的 14/42 正是该白名单里的 ID（静态）。
- **顺序**：`_ttl_sw_init`（`0xc30384e`）在 `0xc303b44` 调 `_TlsSwInit`
  （`0xc30aefb`），SW-init 序列经 `_IpiExecuteSwipEntryPoint`（`0xc30ca90`）的
  分派执行 `_ipi_vcn_sw_init`（`0xc318e0b`）→ `_ipi_vcn_sw_init_instance`；
  `_ttl_hw_init`（`0xc303b62`）在 `0xc303b9a/0xc303bcc` 调 `_TlsHwInit`
  （`0xc30b446`），HW-init 序列再执行 `_ipi_psp_hw_init`。因此 VCN 的 SW 注册在
  PSP 的 HW 加载之前完成。

**结论 Q1**：`psp_np_fw_load` 没有硬编码 VCN 条目；它的条目表由 TTL 设置项构建，
而 `_ipi_vcn_sw_init_instance` 在 VCN SW init 成功时通过 `_IpiSetFwEntry` 注册
CGS 20/21（→ PSP 14/42），所以 **VCN 固件条目会进入 `psp_np_fw_load` 的列表**，
并在 `_psp_hw_init` 走到 `0xc2bc13a` 时以 PSP cmd 6 提交（提交时 GFX 类型为
13/58）。静态证据链完整，确定度：**确证（路径与 ID 映射）**；“该次注入 boot 是否
确实执行到注册”（见 §3.5）为 **倾向（高）**。

### 3.3 `engine_3_0_set_fw_entry_info`（0xc301008）把固件字节放哪、谁读

`engine_3_0_set_fw_entry_info`（`0xc301008`，`hwlibs.dis:159869`）：

- 取 `engine_impl = *(engine + 0x10)`；`internal_cos_read_fw` 调用在 `0xc301080`：
  - 输入缓冲指针 = `engine_impl+0x270`（`0xc30106c`；只读目标 1 MiB，
    `0xc301076` 写入 `0x100000`），名字来自 `_vcn_hwip_to_fw_name_mapping`
    （`0xc7c0660`，VCN 3.1 → `ativvaxy_vcn3_1.dat`）
  - 返回值为写入的 size（放到 `%r15d`）；0 视为失败
- 成功后（`0xc30108c-0xc3010d3`）：
  - `engine_impl+0x278` = 1（有效字节，`0xc3010a8`）
  - `engine_impl+0x290` = `_vce_cos_get_mem_handle(engine_impl+0x270)` 返回的 handle
    （`0xc30109a`、`0xc3010af`）
  - `engine_impl+0x280` = `engine_impl+0x270`（buffer 指针，`0xc3010b6-0xc3010bd`）
  - `engine_impl+0x288` = size（`0xc3010c4`）
  - `engine_impl+0x298` 由 `_set_fw_version`（`0xc2f354b`）填写
- **AMDFirmware 对象本身不被保存**：`cosReadFirmware` → `getFirmware` 把对象数据
  拷入 `engine_impl+0x270` 的 1 MiB 缓冲（`engine_sw_init` 在 `0xc2f3a84` 通过
  `internal_cos_alloc_memory` 分配，`0xc2f3a64-0xc2f3a84`）。之后只使用这个拷贝。

后续读取者：

1. `engine_sw_init`（`0xc2f3778`）在 `0xc2f3a9e-0xc2f3adf` 把 `engine_impl`
   的 `+0x278/+0x280/+0x288/+0x290/+0x298` 拷到回调输出 `out+0x28/+0x30/+0x38/
   +0x40/+0x48`（`0xc2f3aac-0xc2f3adf`）。该拷贝要求 `engine_impl+0x2e0 == 0`
   （`0xc2f3aa3`；`0x2e0` 来自 `_internal_read_config_setting(engine, 3)`，
   `0xc2f391c`；若为 1 则不带出固件字段，VCN 注册不会发生）。
2. 如 §3.2，`_ipi_vcn_sw_init_instance` 把 `out+0x30`（ptr）与 `out+0x38`
   （size）放进 TTL 记录，进而进入 PSP cmd 6 的源缓冲区/大小。
3. `engine_hw_init`（`0xc2f3e28`，由 VCN 的 `initHardware`/`engine_initialize`
   路径使用）也读同一组字段：`check_fw_header` 在 `0xc2f3f03` 以前述 5 个字段
   （`+0x278..+0x298`）作参数；随后用 `+0x280`/`+0x288` 计算 ucode 偏移，把固件
   内容拷到 VCPU cache 缓冲（`+0x2d0` 分配于 `0xc2f3f89`，拷贝在 `0xc2f3fd1`）。
   `engine_hw_init` 的 SR-IOV/PSP 分支还在 `0xc2f400b` 调
   `internal_cgs_query_fw_load_status(..., engine_impl+0x2a0)` 查状态。
4. `engine_initialize`（`0xc2f4521`）在 `0xc2f4538` 按 `+0x2e0` 决定是否进入
   PSP 加载等待分支（`engine_vcn_fw_loaded` `0xc2f4653` → `internal_cgs_query_
   fw_load_status` → CGS → PSP 查询）。
5. `engine_vcn_query_fw_load_status`（`0xc2f436f`）等同路径，查
   `engine_impl+0x2a0` 的 fw 状态。

**结论 Q2**：`cosReadFirmware` 得到的 `AMDFirmware` 对象只用于把字节拷入
`engine_impl+0x270` 的 1 MiB 缓冲区；`engine_3_0_set_fw_entry_info` 把
valid/ptr/size/handle 存在 `+0x278/+0x280/+0x288/+0x290`（版本在 `+0x298`）。
这些字段既被 `engine_sw_init`/`_ipi_vcn_sw_init_instance` 转成 PSP NP 固件条目
（同一 buffer/size 交给 PSP），也被后续 VCN `engine_hw_init` 用于 VCPU cache
初始化。不是“只存表、不交 PSP”的单一路径。

### 3.4 Linux 对照

- `amdgpu_vcn_setup_ucode`（`drivers/gpu/drm/amd/amdgpu/amdgpu_vcn.c`，master）在
  `AMDGPU_FW_LOAD_PSP` 下把每实例镜像登记为
  `adev->firmware.ucode[AMDGPU_UCODE_ID_VCN + i].fw = ...`（`i<2`）。
- `amdgpu_psp_get_fw_type`（`amdgpu_psp.c`）把 `AMDGPU_UCODE_ID_VCN` 映射到
  `GFX_FW_TYPE_VCN`，`AMDGPU_UCODE_ID_VCN1` 映射到 `GFX_FW_TYPE_VCN1`。
- `psp_load_non_psp_fw` 按 `adev->firmware.ucode[]` 逐项调
  `psp_execute_ip_fw_load`（`GFX_CMD_ID_LOAD_IP_FW`）；错误处理里 VCN 加载失败
  会使初始化返回 `-EINVAL`。这与 Apple 的“通用条目列表 + cmd 6”结构对应：
  每个 IP 的固件数据/ID 登记到公共列表，PSP 前端加载器按 ID 提交。
- Linux 的 TOC（`yellow_carp_toc.bin`，`psp_init_toc_microcode` → `psp_load_toc`，
  `GFX_CMD_ID_LOAD_TOC`）是另一条路径，PSP 用于解析并计算 TMR 大小，属于 RLC
  autoload 内容。对仓库内 `third_party/amd-fw/yellow_carp_toc.bin` 的静态解码：
  - 头：size 0x700，header_size 0x44，ver 1.0，ip 13，ucode_size 0x600，
    payload offset 0x100。
  - payload 中的 TOC 表按 `RLC_TABLE_OF_CONTENT`（Linux 旧头：DW0 id:7|offset:25，
    DW1 size:18|...）解析，0x200 起共 36 条有效记录，ID 为 1..36
    （RLC_G_UCODE…RLCP_CAM；含 13=SE1_TAP_DELAYS、14=GLOBAL_SE0_SE1_SKEW_DELAYS，
    **不是 VCN**）。该 ID 枚举没有 VCN 项；文件内也没有 PSP `GFX_FW_TYPE_VCN=13`
    作为类型字段出现。故 Rembrandt 的 TOC 不负责 VCN；VCN 走显式的
    `AMDGPU_UCODE_ID_VCN`/`GFX_FW_TYPE_VCN` IP 固件加载，与 Apple 的
    `_IpiSetFwEntry`→cmd 6 结构同类。

### 3.5 结论与确定度

1. **Q1（PSP 列表是否含 VCN 条目）**：静态路径**确证**——`_IpiSetFwEntry` 的
   设置项数组由 VCN SW init 注册 CGS 20/21，经 `_ipiPspCgsFwToPspFw` 转为 PSP
   14/42，最后成为 `psp_np_fw_load` 遍历并提交的 0x28 字节记录。该文件没有一张
   静态的“固定 ID 表”；条目是运行时由各 IP SW init 注册的。
2. **Q2（`AMDFirmware` 去向）**：**确证**——对象字节被拷入 `engine_impl+0x270`
   的缓冲；`+0x278..+0x290` 保存元数据；同一缓冲/大小进入 PSP cmd 6，且也在
   VCN 引擎 HW init 时用于 VCPU cache 初始化（`engine_hw_init`）。
3. **Q4（boot 期 `vcnfw_hits=1` 是否代表交给 PSP）**：`vcnfw_hits=1` 本身只证明
   `getFirmware` 命中并返回了注入对象（既往 p1c/p1g 读数）。本次静态分析证明：
   该命中处于 VCN SW init 内，**同一次 SW init 在成功后还会把 VCN 条目注册进
   PSP 列表**，随后 boot 的 PSP HW init 会调用 `psp_np_fw_load` 提交 cmd 6。
   因此它**不只是“引擎本地登记”**；在 `vcn_sw_init` 返回成功且 `engine_impl+0x2e0
   == 0` 的正常前提下，该 boot 确实把 VCN 固件提交给了 PSP。确定度：**倾向（高）**
   （静态链路确证；`vcn_sw_init` 的返回值和 `engine_impl+0x2e0` 的实际值未在用户
   读数中直接记录）。**“PSP 已接受/报告 loaded”仍是未知**：`psp_np_fw_load`
   返回 0 只表示所有 cmd 6 的 `_psp_cmd_km_submit` 调用成功，最终完成状态需要
   `psp_np_fw_load_wait_and_get_status`/`queryFwLoadingStatus` 的每 ID 结果。
4. 对 2jb 的旁证：当时 `_psp_np_fw_load` 返回 0；在 VCN 镜像不存在的 boot 中，
   `vcn_sw_init` 的 `engine_3_0_set_fw_entry_info` 会在读固件处失败，随后
   `_ipi_vcn_sw_init_instance` 不调 `_IpiSetFwEntry`，因此 VCN 条目根本不在列表，
   `psp_np_fw_load` 返回 0 与“未提交 VCN”一致；这不与本次结论矛盾。

### 3.6 下一步只读手段（不改代码；供总指挥决定）

1. **已有诊断键（无新代码/无重启）**：读取 `RBGPUDiag` 中的
   `psp_np_fw_load_ret`（已有 hook 在 `kern_start.cpp:1575-1583` 记录
   `_psp_np_fw_load` 返回值）与 `psp_np_fw_load_calls`。若注入 boot 中该值为 2，
   说明 cmd 6 提交路径出现失败（打印的失败信息会给出具体 ID 名称，如 VCN0/VCN1）；
   若为 0，只能说明提交调用未失败，仍不是最终接受证明。风险：无（读已有键）。
2. **每 ID 状态（只读、需新 opt-in 代码/用户批准）**：调用/挂钩
   `_psp_get_firmware_load_status`（`0xc2bcb84` → `_psp_np_fw_load_wait_and_get_
   status` `0xc2c18ba`）查 id 14（VCN0）和 42（VCN1）。该函数读
   `psp+0xb58+0x64*(id-1)` 的每 ID 状态（0 = 加载完成）、在需要时对已提交的
   cmd 6 的完成槽 `psp+0x2b28+id*4` 做 completion wait；不提交新的 mailbox 命令。
   `_ipi_psp_query_fw_loading_status`（`0xc316901`）的 `*0x50(%r14)` 调用与此
   一致。需要有效 PSP 对象/ID（现有 `_psp_np_fw_load` hook 已能拿到 `psp_buf`），
   并设置超时防止阻塞；风险低（只读/等待，无新命令）。`AmdTtlServices::
   queryFwLoadingStatus`（`0xc323900`）把 TTL fw id 转 CGS 后走同一链路。
3. **不要用 VCN MMIO 推断 PSP**：`vcnst_*` 寄存器（base[1] 0x7e00 的
   `mmUVD_STATUS`/`POWER_STATUS` 等）在 VCN 尚未上电时全 1，只能证明块未上电；
   既不能证明也不能否定 PSP 接受。没有已知的 PSP MMIO 寄存器暴露“VCN 已加载”；
   PSP `C2PMSG`/mailbox 写入不在只读范畴，不建议。
4. 若需要纯静态再收敛：确认 `engine_impl+0x2e0`（config setting 3）在该机器的
   默认配置表取值，以及 VCN 实例数（决定使用 id 14 还是 42）；这些只能从运行态
   或配置表提取物得到。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` / `git branch --show-current` | `c1ab7aa` / `wujie14-680m` |
| 工作区 | `git status --porcelain=v1` | 仅用户未提交文件（`tools/modeset.m`、`.vscode/`、`__pycache__/`）；本报告未跟踪 |
| 静态读 | 反汇编/记录表读 `build/re/AMDRadeonX6000HWLibs`、`build/re/hwlibs.dis` | 见 §3.1-§3.3（地址/行号） |
| TOC 静态解码 | Python 解析 `third_party/amd-fw/yellow_carp_toc.bin` | 0x200 起 36 条 `RLC_TABLE_OF_CONTENT`，ID 1..36，无 VCN |
| Linux 对照 | webfetch/search `amdgpu_vcn.c`、`amdgpu_psp.c`、`psp_v13_0.c`、`amdgpu_ucode.h` | §3.4 引用的函数/枚举 |
| hosttest/构建 | 不需要（无源码改动） | 基线（未运行） |
| 硬件读写 | 无 | 本子代理未做任何硬件访问 |

## 5. 实机/用户验证

- 本任务**没有新的用户读数**；不写新的实机结论。
- 引用的既往读数仅为上下文（来自 p1c/p1f/p1g 已记录值）：`vcnfw_hits=1`、
  `vcnfw_size=574800`、`vcnfw_refusal=0`；VCN base[1] 六个寄存器与 base[0] 两个
  探针全 `0xFFFFFFFF`，同采样 GC 对照 `0x242`。这些读数不改变本次静态结论，
  也不能替代 §3.6 的每 ID PSP 状态读取。
- 未验证项：PSP 是否报告 VCN 已加载；VCN 引擎 `initHardware`/`vcn_start_queue`
  是否在本机运行；`engine_impl+0x2e0` 的运行值；VCN 实例数（14 vs 42）。

## 6. 风险与遗留

- 未闭合问题：①`psp_np_fw_load_ret` 在注入 boot 的读值未记录（需用户从
  `RBGPUDiag` 读取）；②PSP 每 ID 加载完成状态未接线；③`engine_impl+0x2e0`
  （config setting 3）若为非 0，`engine_sw_init` 不带出固件字段，VCN 不会注册
  （静态分支，未测）；④VCN 实例数决定实际使用 14 或 42。
- 回滚路径：本任务只改 `docs/JOURNAL.md`；回滚即撤该提交/恢复 JOURNAL；无硬件
  影响。`docs/local/vcn-p1i-report.md` 不提交。
- 需要总指挥决定：是否批准新增只读 per-ID PSP 状态诊断（§3.6 第 2 项），以及
  是否把 `psp_np_fw_load_ret` 值纳入下一 boot 的验收读数。

## 7. 子代理结论

- 是否达成阶段目标：是（静态确认了 PSP 列表与 VCN 固件去向；给出 Linux 对照与
  TOC 静态解码；未改代码/未实机）。
- 是否可进入下一阶段：静态部分可；硬件接受（PSP loaded）仍待只读 per-ID 状态
  证据，阶段门不因此单独放开。
- 子代理签名/日期：vcn-p1i，2026-12-31
