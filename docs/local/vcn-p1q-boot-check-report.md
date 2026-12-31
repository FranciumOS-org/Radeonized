# VCN Phase 1q 只读检查报告：vcn-p1p 实机 PSP 读数判读与 Phase 1 验收建议（vcn-p1q）

> 分支 `wujie14-680m`，基线 HEAD `a277729`（`git rev-parse HEAD` 确认）。
> 本报告只读分析用户提供的 vcn-p1p 实机读数，并静态复核 loaded
> `AMDRadeonX6800HWLibs` 的 `_psp_np_fw_load` / `_psp_cmd_km_submit` /
> `_psp_cmd_km_resp_check` 指令；**未改源码/测试/Makefile**，未 sudo、未安装/
> 卸载 kext、未改 boot-args、未重启、未 push、未改 main、未读 NootedRed/NootRX、
> 未做任何硬件寄存器读写；未提交用户文件与 `docs/local`（JOURNAL 除外）。
> 静态解压物只放在
> `/var/folders/jc/9stbb68d7tb62hpsclxsx_pw0000gn/T/kilo/x6800-p1q`（仓库外，未提交）。

## 1. 任务与阶段

- 阶段：VCN Phase 1q（判读 vcn-p1p 实机读数，确认 PSP 是否已加载 VCN0 固件，
  给出 Phase 1 验收建议与 Phase 2/3 Apple 栈路线下一步）。
- 基线提交：`a277729`（`docs(local): vcn-p1p report and static acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、
  `docs/local/vcn-p1p-report.md`、`docs/local/vcn-p1p-acceptance.md`、
  `docs/local/vcn-p1j-report.md`、`docs/local/vcn-p1o-boot-check-report.md`、
  `docs/local/vcn-p1i-report.md`、`docs/local/vcn-p0-hardware-report.md`、
  `docs/JOURNAL.md`（tag `vcn-p1o`、`vcn-p1p`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1q-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1q` 条目（仅提交该文件） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、
`vcn-plan.md`；未运行 `tools/*.sh`、`efi.sh`、安装/加载命令；未提交
`docs/local` 报告、`tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、
`tools/re/__pycache__/`。

## 3. 用户实机读数（vcn-p1p，任务给定，逐字摘录）

用户已安装 UUID `466C88CF-157F-31F3-B6A9-37C8BBE0E239`（vcn-p1p），boot-args
含 `-rbgpupspstat -rbgpuvcnfw` 并重启。关键读数：

```
"pspinit_arg_count"=16
"pspinit_calls"=1
"pspinit_post_count"=16
"pspinit_post_ok14"=1
"pspinit_post_ok42"=0
"pspinit_post_status14"=2
"pspinit_post_status42"=2
"pspinit_refusal"=0
"pspinit_ret"=0
"pspinit_same_obj"=1
"pspinit_verdict"=1
"pspnp_in_count"=16
"pspnp_in_ok14"=1
"pspnp_in_ok42"=0
"pspnp_in_refusal"=0
"pspnp_in_size14"=574800
"pspnp_in_size42"=0
"pspnp_in_status14"=2
"pspnp_in_status42"=2
"pspnp_out_count"=16
"pspnp_out_ok14"=1
"pspnp_out_ok42"=0
"pspnp_out_refusal"=0
"pspnp_out_size14"=574800
"pspnp_out_size42"=0
"pspnp_out_status14"=0
"pspnp_out_status42"=2
"pspstat_calls"=1
"pspstat_count"=16
"pspstat_entry_ok"=1
"pspstat_entry_ptr"=1
"pspstat_entry_size"=574800
"pspstat_id"=14
"pspstat_loaded"=1
"pspstat_obj"=1
"pspstat_old_count"=0
"pspstat_old_status14"=0
"pspstat_old_status42"=0
"pspstat_on"=1
"pspstat_refusal"=0
"pspstat_ret"=0
"pspstat_samples"=37
"pspstat_slot"=4294967295
"pspstat_status"=0
"pspstat_vcn1_entry_ok"=0
"pspstat_vcn1_entry_ptr"=0
"pspstat_vcn1_entry_size"=0
"pspstat_vcn1_loaded"=0
"pspstat_vcn1_ret"=2
"pspstat_vcn1_slot"=4294967295
"pspstat_vcn1_status"=2
"pspstat_vcn1_verdict"=4
"pspstat_verdict"=1
"pspstat_wait"=0
"pspstat_waitflag"=0
RBFBScaledActive=Yes RBFBAmtFlipPitchBad=0 RBFBReadbackOk=1
```

## 4. 实现说明（只读判读与静态复核）

### 4.1 为什么 `pspnp_in_status14=2 → out_status14=0` 是“PSP 响应成功”的硬证据

对当前加载的 `AMDRadeonX6800HWLibs`（UUID `C3C1D191-…`）只读反汇编复核：

- `_psp_np_fw_load`（`0x125a6578`）入口检查 `psp+0x3450` 的 count
  （`0x125a65f7`）；对每个条目先查能力、再查 `psp+0x3454[index] == 1`
  （`0x125a66ab`）。
- 它在提交前把对应 ID 的状态记录 `psp+0xb08+0x64*(id-1)` 写为 **2**
  （`0x125a67d2 movl $0x2,(%rdx)`），随后调 `_psp_cmd_km_submit`
  （`0x125a67ed`）。能力检查失败分支写 **4**（`0x125a682a`）。
- `_psp_cmd_km_submit`（`0x125a4f46`）在完成槽参数（`rcx`）为空时走同步路径
  （`0x125a5030 testq %r13,%r13` → `0x125a5040`）：`_psp_cmd_km_fence_wait`
  （`0x125a5047`）→ `_psp_cmd_km_resp_check`（`0x125a506c`，第三参数是同一
  状态记录地址）→ `_psp_cmd_km_release_buf`（`0x125a507a`）。
- `_psp_cmd_km_resp_check`（`0x125a538f`）从 PSP 响应结构 `+0x360` 读出响应
  状态（`0x125a53ce`），并写到 `(%rdx)`（`0x125a542f`）；0 是成功。
- `pspstat_waitflag=0`（`psp+0x28 & 1`）决定 `_psp_np_fw_load` 不传完成槽，
  即走上述同步响应检查路径，与 `pspnp_out_status14=0`、`pspstat_status=0`
  完全一致。
- `pspnp_in_status14=2` 是 `psp_np_fw_load` 提交前写下的初态；
  `pspnp_out_status14=0` 是 PSP 响应被实际取回并写回同一记录后的值。
  因此不是“只提交未确认”，而是 **cmd 6 的同步完成响应为成功**。
- `pspstat_status=0` 在 37 次成功采样中保持，`pspstat_wait=0`、
  `pspstat_refusal=0`、`pspstat_loaded=1`、`pspstat_verdict=1`（LOADED）；
  `pspstat_entry_ok=1`、`pspstat_entry_size=574800` 与注入镜像大小
  （0x8c550）一致，`pspnp_in_size14` / `out_size14` 同样为 574800。
- `pspstat_slot=4294967295`（`-1`）与“无待处理请求槽”一致。
- 旧 X6000 偏移对照 `pspstat_old_count/old_status14/old_status42` 全为 0，
  证明本次读数来自 X6800 布局而不是旧位置的偶然值。

**结论（Q1）：** 这组读数足以证明 **PSP 已接受 VCN0（id 14）固件镜像并成功
完成加载命令**（PSP 侧接受/加载成功）。需要限定的是：`status=0` 证明的是
PSP cmd 6 的完成响应成功与加载状态记录；它**不证明 VCN 微码已在 VCPU 上执行、
VCN 引擎已上电或能解码**。`pspnp_out_count=16` 是 PSP NP 列表的注册项计数，
`_psp_np_fw_load` 不改变该计数器（它只遍历），**不是列表未清/加载未完成的
证据**。另外这是单个 armed boot 的读数，但 37 次周期采样与旧偏移对照在同一
boot 内给出了稳定的正面结果。

### 4.2 VCN1（id 42）不存在的原因与影响

- `pspinit_post_status42=2` / `pspnp_in_status42=2` / `pspnp_out_status42=2`
  只是 `_psp_np_fw_init` 对整个 0x37 条状态记录无条件写 2 的初态
  （X6800 `0x125a5ce1..0x125a5d0a`），不代表该 ID 被提交。
- `pspnp_in_ok42=0`、`pspnp_out_ok42=0`、`pspstat_vcn1_entry_ok=0`、
  `pspstat_vcn1_entry_size=0` 表明 NP 列表中没有 id 42 条目；
  `_psp_np_fw_load` 只遍历列表，当然不会给不存在的条目写响应状态，所以
  out 仍为 2。`pspstat_vcn1_verdict=4` 是 `NO_ENTRY`，不是失败。
- 原因：本芯片 VCN 3.1.1 只有一个 VCN 实例，Linux 的
  `amdgpu_vcn_setup_ucode` 只登记一个 VCN 固件（`yellow_carp_vcn.bin`）；
  Apple 侧只有 VCN 实例 0 的 `_ipi_vcn_sw_init_instance` 注册到 TTL（CGS 20 →
  PSP 14），没有第二个实例注册 CGS 21 → PSP 42。列表里的 16 条（含 VCN0）
  与此一致。
- 这不影响 VCN0 的结论。仍需注意：单靠静态不能完全排除“第二实例注册失败”
  这一替代解释，但没有第二实例的硬件/固件需求，且 VCN0 验收不依赖 id 42。

### 4.3 Phase 1 验收证据与尚缺项

**已完成证据（硬件侧）：**

1. `pspinit_*`：`calls=1`、`arg_count=16`、`same_obj=1`、`ret=0`、
   `post_count=16`、`post_ok14=1`、`post_status14=2`、`verdict=1` ——
   PSP NP init 在真实 X6800 对象上成功执行。
2. `pspnp_*`：`in_count=16`、`in_ok14=1`、`in_size14=574800`、
   `in_status14=2`；`out_ok14=1`、`out_size14=574800`、`out_status14=0`、
   `refusal=0` —— cmd 6 条目在入口存在、PSP 同步响应成功。
3. `pspstat_*`：`count=16`、`entry_ok=1`、`entry_size=574800`、`status=0`、
   `loaded=1`、`verdict=1`、`samples=37`、`wait=0`、`refusal=0`；旧偏移
   对照全 0 —— 加载状态稳定并跨采样保持。
4. 回显的显示合同保持：`RBFBScaledActive=Yes`、`RBFBAmtFlipPitchBad=0`、
   `RBFBReadbackOk=1`。
5. 既往 p1c/p1g 注入读数：`vcnfw_hits=1`、`vcnfw_size=574800`、
   `vcnfw_refusal=0`（同一固件注入路径），与本次 574800 的列表大小互相印证。

**尚缺 / 不属于 Phase 1 的项：**

- VCN 寄存器在 p1e/p1g/p1h 仍全 `0xFFFFFFFF`，说明 VCN 引擎尚未上电；这属于
  **Phase 3 的引擎初始化/上电与真实解码验证**（Apple 栈下由
  `initHardware`/会话路径触发），不是“固件是否加载”的 Phase 1 判据。
- 尚无证据证明 VCN VCPU 实际执行固件、产生解码输出帧、或 HEVC 会话可创建；
  这些属于 Phase 3/4/5。
- 2cc stub 的真实 `AMDVCN2EncChannel::allocateMemoryResources` 尚未在新固件
  条件下重测；`-rbgpuhevc` 的 HEVC 能力与会话尚未在新条件下重测。
- 旧 X6000HWLibs 静态结论尚未按 X6800 全面复核（见 §6）。

**验收建议（Q3）：** **可以判定 Phase 1（固件加载）硬件侧验收通过**，但
“VCN 真正工作”仍未通过；阶段门只放开到 Phase 2/3 的 Apple 栈验证，不应把
`pspstat_loaded=1` 当成解码/引擎可用或 Phase 3 完成。总指挥可在 vcn-p1q 验收
记录中补签该结论，并要求后续实机验证保持 opt-in 与回滚。

## 5. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --abbrev-ref HEAD` / `git rev-parse HEAD` | `wujie14-680m` / `a277729` |
| 工作区 | `git status --short` | 仅用户原有 `tools/modeset.m` 与未跟踪缓存；未改源码 |
| X6800 提取 | `tools/re/kc_extract.py SystemKernelExtensions.kc com.apple.kext.AMDRadeonX6800HWLibs <tmp>` | 只读提取成功；用于本次静态复核（临时目录） |
| 符号复核 | `nm -m` | `_psp_np_fw_init` 0x125a5c0c、`_psp_np_fw_load` 0x125a6578、`_psp_np_fw_load_wait_and_get_status` 0x125a6a2e、`_psp_get_firmware_load_status` 0x125a1cfa |
| 指令复核 | `objdump -d`（见 §4.1） | 确认 status 2 初态、同步 submit/resp_check 写回 0、能力失败写 4 |
| hosttest/构建 | 无源码改动 | 未运行（沿用 vcn-p1p 结果） |
| 硬件访问 | 无 | 本子代理未做任何硬件访问 |

## 6. 风险与遗留（含 X6000→X6800 复核清单）

- **未闭合 1：** 本次只有一组用户读数（同一 armed boot），没有“去掉
  `-rbgpuvcnfw` + 同样 token”的同条件 A/B；但 37 次采样、旧偏移全 0、
  574800 大小与 p1c/p1g 注入记录共同支持强结论。
- **未闭合 2：** 需要按 X6800HWLibs 复核此前全部基于 X6000HWLibs 的静态结论。
  清单：
  - PSP：`_psp_np_fw_init`、`_psp_np_fw_load`、
    `_psp_np_fw_load_wait_and_get_status`、`_psp_get_firmware_load_status`、
    `_psp_hw_init`、`_psp_cmd_km_*` 的地址及 PSP 对象偏移（已由 p1p 验证
    count 0x3450、list 0x2bb8、rec 0xb08、slot 0x2ad8、flags 0x3454；
    另复核能力检查偏移 0x7d94/0x3920、PSP flags 0x28）。
  - SW/HW init：`_IpiSetFwEntry`（TTL `+0xa8`/`+0x7b0`）、
    `_ipi_psp_hw_init`、`_ipi_vcn_sw_init_instance`、`_vcn_sw_init`、
    `_IpiPspSetFwFlags`、`_ipiPspCgsFwToPspFw` 表、`_psp_cmd_km_fw_id_map` 表、
    `_psp_np_fw_load_capability_check`、`_ttl_sw_init`/`_TlsSwInit`/`_TlsHwInit`
    顺序。
  - VCN engine：`engine_3_0_set_fw_entry_info`、
    `engine_sw_init`/`engine_hw_init`/`engine_initialize`/
    `engine_vcn_query_fw_load_status`、`engine_impl` 的
    `+0x270/+0x278/+0x280/+0x288/+0x290/+0x2a0/+0x2e0` 字段，
    `_vcn_hwip_to_fw_name_mapping` 表。
  - Firmware 目录链：`populateFirmwareDirectory`、
    `AMDFirmwareDirectory::getFirmware`、`AmdTtlServices::getFirmware`、
    `cosReadFirmware`、`AMDFirmware::createFirmware`、`deviceTypeTable`。
  - 重新生成 `build/re/hwlibs.dis` 为 X6800 版本（当前是 X6000 版本）；
    注意 `AMDRadeonX6000` 主驱动是加载的，其类符号地址不需因 HWLibs 问题重算。
- **未闭合 3：** VCN1 条目不存在与单实例一致，但如需完全排除“实例 1 注册
  失败”，需在 X6800 静态确认 VCN 实例数量与 `_ipi_vcn_sw_init_instance` 分支。
- **回滚路径：** 本报告不改行为；用户当前 boot-args 的移除仍是
  `sudo tools/efi.sh bootarg remove -rbgpupspstat -rbgpuvcnfw`。
- **需要总指挥决定：** ① 是否按本报告建议判定 Phase 1 硬件侧通过；
  ② 是否批准下一阶段先做 X6800 静态复核，再批准 opt-in 的 2cc 条件关闭实验。

## 7. 后续路线建议（Phase 2/3，Apple 栈，按风险从低到高）

1. **静态、零硬件风险：** 以 X6800HWLibs 重新生成反汇编并完成 §6 清单复核；
   确认 `_psp_get_firmware_load_status` 的 `status=0` 与 Apple VCN
   `engine_initialize`/`engine_hw_init` 路径使用同一 PSP 状态，且
   `engine_impl+0x2e0` 分支、VCN 实例数为本机实际值。
2. **静态 + 低风险用户只读：** 在不改 2cc、不改 HEVC 的情况下，触发一次
   H.264 硬件解码会话（VideoToolbox/AVFoundation 测试或播放器），并观察
   VCN 引擎是否上电（VCN MMIO 是否离开 0xFFFFFFFF、`initHardware` 是否
   进入）。这是 Phase 3 的第一步；若引擎仍不上电，先补 opt-in 的
   `AMDVCN3HWEngine::initHardware` 入口/返回诊断，不直接改默认路径。
3. **静态 + 一次 opt-in 实机：** 增加“有条件关闭 2cc stub”的独立 token
   （默认仍 stub 为 true，保证显示/Metal 不回退），让真实的
   `AMDVCN2EncChannel::allocateMemoryResources` 执行一次；观察是否成功以及
   失败日志。风险是 encode 通道初始化失败可能阻塞相关初始化，故必须
   opt-in、默认关闭、随时可移除 token 重启。
4. **HEVC 能力与会话：** 在上述条件满足后再用 `-rbgpuhevc` 打开
   `MM_EnableHEVCDecode/Encode`（默认仍关闭；以往实测只有能力发布不够，
   需硬件 HEVC 会话真正创建）；验证 `VTIsHardwareDecodeSupported` 和
   hardware-required session 是否从旧失败码变为可创建。
5. **用户态链路补全：** 静态核对 `configureDevice` 的 IOGVA 属性、
   `AMDRadeonVADriver2` / `IODVDBundleName` 是否缺失，以及 VideoToolbox
   如何选择硬件 VCN 解码器；这部分多为静态研究，最后再用用户实机确认。

## 8. 子代理结论

- **Q1：** 证据足以证明 PSP 已接受并成功完成 VCN0（id 14）固件加载；`status=0`
  来自同步 cmd 6 的 PSP 响应写回，不只是提交成功；`pspnp_out_count=16` 是列表
  保留，不是未加载。
- **Q2：** id 42 不在列表中是单 VCN 实例的正常结果；`ok42=0`/`verdict=4`
  不影响 VCN0 结论，status42=2 只是 init 的全局初态。
- **Q3：** 建议判定 **Phase 1（固件加载）硬件侧验收通过**；VCN 引擎未上电
  （寄存器全 1）属于 Phase 3/引擎初始化，不影响本阶段结论。当前尚缺真实
  解码帧、HEVC 会话、2cc 复测与 X6800 静态全面复核。
- **是否可进入下一阶段：** 可进入 Phase 2/3 的 Apple 栈验证；先做 X6800
  静态复核与只读引擎上电验证，再做 opt-in 2cc/HEVC 实验。
- **子代理签名/日期：** vcn-p1q，2026-12-31
