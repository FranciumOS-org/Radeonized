# VCN Phase 1m 只读检查报告（`-rbgpupspstat` 入口/出口快照读数判读）（vcn-p1m）

> 分支 `wujie14-680m`，基线 HEAD `5c61195a069eac045d56f535d6055cf220d9846e`
> （`git rev-parse HEAD` 确认），探针实现提交 `84e7956`（UUID
> `579DB68F-C281-3259-82B3-BFBF55E42043`，用户已安装并重启）。
> 本报告只用子代理静态反汇编（`build/re/AMDRadeonX6000HWLibs` / `build/re/hwlibs.dis`）
> 与任务给定的用户逐字实机读数。**不改源码/测试/Makefile，不做任何硬件访问**；
> 子代理未 sudo、未装/卸 kext、未改 boot-args、未重启、未 push、未改 main，
> 未读 NootedRed/NootRX，未提交用户文件与 `docs/local`。

## 1. 任务与阶段

- 阶段：VCN Phase 1m（vcn-p1l 实机 `pspnp_*` 读数判读；回答入口列表为空、init/load
  时序、status=0 语义、VCN 是否曾被 PSP 提交为追查方向）
- 基线提交：`5c61195`（`docs(local): vcn-p1l report and static acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、
  `docs/local/vcn-p1i-report.md`、`docs/local/vcn-p1j-report.md`、
  `docs/local/vcn-p1k-boot-check-report.md`、`docs/local/vcn-p1l-report.md`、
  `docs/local/vcn-p1l-acceptance.md`、`docs/JOURNAL.md`（tag `vcn-p1i`…`vcn-p1l`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1m-boot-check-report.md` | 新建本报告（不提交） | 否（只读静态分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1m` 条目（仅提交该文件） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、`vcn-plan.md`；
未运行 `tools/*.sh`、`efi.sh`、`kmutil`；未提交 `docs/local` 报告、`tools/modeset.m`、
`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`。静态地址均来自
`build/re/hwlibs.dis`（25G429 提取物）。

## 3. 用户实机读数（逐字，任务给定）

```
"pspnp_in_count"=0
"pspnp_in_ok14"=0
"pspnp_in_ok42"=0
"pspnp_in_refusal"=0
"pspnp_in_size14"=0
"pspnp_in_size42"=0
"pspnp_in_status14"=0
"pspnp_in_status42"=0
"pspnp_out_count"=0
"pspnp_out_ok14"=0
"pspnp_out_ok42"=0
"pspnp_out_refusal"=0
"pspnp_out_size14"=0
"pspnp_out_size42"=0
"pspnp_out_status14"=0
"pspnp_out_status42"=0
"pspstat_calls"=1 "pspstat_count"=0 "pspstat_entry_ok"=0 "pspstat_id"=14 "pspstat_loaded"=0 "pspstat_obj"=1 "pspstat_on"=1 "pspstat_refusal"=0 "pspstat_ret"=0 "pspstat_samples"=50 "pspstat_slot"=4294967295 "pspstat_status"=0 "pspstat_verdict"=4 "pspstat_wait"=0 "pspstat_waitflag"=0
RBFBScaledActive=Yes RBFBAmtrFlipPitchBad=0 RBFBReadbackOk=1
```

用户尚未移除 token/重启：这些键可在同一 boot 内继续零重启只读（见 §5）。

## 4. 静态分析（回答 Q1–Q5）

### 4.1 Q1：`pspnp_in_count=0` 在 `_psp_np_fw_load` 入口的含义；谁/何时调 `_psp_np_fw_init`

**结论：** 入口 `psp+0x34a0 == 0` 表示 NP 固件列表为空；`_psp_np_fw_load` 在
`0xc2c1483 cmpl $0x0,0x34a0(%rbx)` 处直接跳到 `0xc2c17eb`（`xorl %eax,%eax` 返回 0），
**该次调用没有任何条目可提交，不会发出 PSP cmd 6**。这不是“加载后被清空”（p1k 已证
列表无清除路径），而是该 PSP 对象在本次 load 调用时列表就是空的。

列表填充者唯一是 `_psp_np_fw_init`（0xc2c0a98）：

- **全 binary 唯一调用点**：`0xc2bc3c7 callq 0xc2c0a98 <_psp_np_fw_init>`，在
  `_psp_hw_init`（0xc2bbfe2）内；不存在第二个 xref（`grep` 全反汇编，见
  `hwlibs.dis:82733`）。
- 调用参数：`0xc2bc3ba movq 0x8(%r12),%rsi`（条目指针）与 `0xc2bc3bf movl
  0x4(%r12),%edx`（count），`r12` 是 `_psp_hw_init` 的第二个参数结构（`arg2`）。
- `_psp_np_fw_init` 在 `0xc2c0ac4 movl %r14d,0x34a0(%rbx)` 写 count，在 `0xc2c0ad6`
  `memcpy(psp+0x2c08, src, count*0x28)`；随后在 `0xc2c0b6d..0xc2c0b96` 的
  `0x37` 次循环里**无条件**把全部状态记录首 dword 写为 2（与 count 是否为 0 无关）。
- `_psp_hw_init` 的计数/指针来自 `_ipi_psp_hw_init`（0xc315f5b）：
  - `0xc3160bf movl 0x7b0(%r12),%ecx`（TTL 设置项计数，r12 来自 `(%rbx)` 的 TTL
    设备对象）；`0xc3160cc cmpl $0x2d,%ecx; ja` 上限 0x2d（45）；
  - `0xc316101 movl 0xa8(%r12,%r13),%r15d` 逐项读 `ttl+0xa8`（步长 0x28），
    经 `_ipiPspCgsFwToPspFw`（0xc316156）转成 PSP ID（默认 0x37 = 跳过），组装到
    栈表 `-0x740`，计数在 `-0x744`（`0xc3161db incl`）；
  - `0xc31625a movq %rax,-0x790(%rbp)`（表指针）与 `0xc316261 movl %r14d,-0x794(%rbp)`
    （count）填入传给 `_psp_hw_init` 的 arg2；`0xc316358 callq *%r15` 调用
    `_psp_hw_init`（`r15` 来自 PSP 上下文的 `0x18(%rbx)` 槽，即 SWIP 的 hw_init
    入口；该槽由 `_ipi_psp_create_context` 0xc315cdf 的栈表 `-0x20` = `_psp_hw_init`
    设置）。
- TTL 列表写入者是 `_IpiSetFwEntry`（0xc30d6cf）：`0xc30d71f incl 0x7b0(%rdi)` 自增
  计数，把记录拷到 `ttl+0xa8+count*0x28`。VCN 的注册调用点在
  `_ipi_vcn_sw_init_instance`（0xc318a31）内 `0xc318daf callq _IpiSetFwEntry`；前置
  条件是 SW init 回调成功（`0xc318d3a` 判回调输出字节）且门铃范围分配字节
  `%r12b` 非 0（`0xc318d9f`）。记录 ID 为 CGS 20/21（VCN 实例 0/1），转换后为 PSP
  14/42（p1i §3.2 表 `0xc77c5ec`）。
- **时序**：`_ttl_initialize` 在 `0xc30375e` 先调 `_ttl_sw_init`（→ `_TlsSwInit`
  → SWIP 序列，含 VCN SW init 注册），随后 `0xc303775` 才调 `_ttl_hw_init`
  （→ `_TlsHwInit` → `_ipi_psp_hw_init` → `_psp_hw_init` → `_psp_np_fw_init`）。
  所以按设计，VCN 的 `_IpiSetFwEntry` 发生在 `_psp_np_fw_init` **之前**；若 SW init
  成功且 TTL 列表非空，`_psp_np_fw_init` 的 count 应 ≥1（含 14/42）。

**推论：** 本 boot `in_count=0` 说明本次 `_psp_np_fw_load` 看到的 PSP 对象列表为空。
这与 p1i 的“列表应含 VCN 条目”静态预期冲突，冲突点只能在此次 load 之前的链条：
TTL 计数为 0（VCN/SW init 未注册或未跑）或这次 load 不是 `_psp_hw_init` 那条路径
（见 4.2/4.3）。

### 4.2 Q2：快照是否可能发生在 `_psp_np_fw_init` 之前；为何 count=0 且 status=0

**在 `_psp_hw_init` 路径上不可能。** 控制流（`_psp_hw_init`）：

1. 入口顺序：`_psp_allocate_private_mem` → `_psp_ring_init` → `_psp_cmd_km_init` →
   `_validate_command_type` → `_psp_dtm_init`（0xc2bbfe2 起）。
2. `_psp_dtm_init` 返回 0 → `0xc2bc10b je 0xc2bc3a2` → XGMI/RAP 检查 →
   `0xc2bc3ba..0xc2bc3c7` 调 `_psp_np_fw_init`。
3. `_psp_np_fw_init` 返回 0 → `0xc2bc3da` 检查 `_psp_bootloader_is_sos_running` →
   两分支都经 `_psp_hardware_initialization`（0xc2bc3e6 或 0xc2bc3e3）回到
   `0xc2bc111`；`0xc2bc12b testl %r15d,%r15d; je 0xc2bc137` → `0xc2bc13a callq
   _psp_np_fw_load`。也就是说 **`_psp_np_fw_init` 成功必然先于该 load**；
   init 失败则 `0xc2bc3d1 jne 0xc2bc111` 带着非 0 返回，不会走 load。

**但读数的状态字段反证 init 未跑：** `_psp_np_fw_init` 的 `0xc2c0b6d..0xc2c0b96`
循环（0x37 次）无条件把 `psp+0xb58+0x64*i` 写 2。若 init 在本对象上执行过，哪怕
count=0，id14 的记录（`psp+0x106c`，与 `_psp_np_fw_load_wait_and_get_status`
`0xc2c18f9/0xc2c1901` 的公式一致）在 `_psp_np_fw_load` 入口也应是 **2**，不是 0。
用户读数 `pspnp_in_status14=0`（且 `pspnp_out_status14=0`、采样器 `pspstat_status=0`）
说明：**该 PSP 对象的 `_psp_np_fw_init` 没有执行过**；`count=0` 与 `status=0` 都是
零初始化内存的默认值，彼此一致，p1k 的“自相矛盾”由此消解为“同一原因的两个零”。

那么这一次被 hook 到的 `_psp_np_fw_load` 来自哪里？全 binary 对 `_psp_np_fw_load`
只有三个 xref（`grep`）：

| 位置 | 所属函数 | 是否先调 `_psp_np_fw_init` |
|---|---|---|
| `0xc2bc13a callq` | `_psp_hw_init` | 是（0xc2bc3c7 必在其前） |
| `0xc2bcd24 jmp`（尾跳） | `_psp_event_notification`（0xc2bcb9a） | 否 |
| `0xc2bd249 callq` | `_psp_power_up_event`（0xc2bd199） | 否 |

后两者只在 `0x34a0` 非 0 时预处理 0x34a4 标志，然后（count=0 时）直接落到
`_psp_np_fw_load`；它们不调用 `_psp_np_fw_init`。**最可能的解释：** 本次观察到
唯一一次 load 来自 event/power-up 路径（或 `_psp_hw_init` 从未在该对象上成功跑过），
对象尚未被 init，列表/状态都还是零。另一可能是 `_psp_hw_init` 在另一个 PSP 对象/
上下文上跑过（对象身份问题），或 hw_init 在 `_psp_dtm_init` 之前/之中返回失败而
未走到 init；需要用现有诊断键区分（§5 方案 1）。

### 4.3 Q3：`pspstat_status=0` 在这个 boot 的含义

- 真正的“成功 0”来源只有一条：`_psp_np_fw_load` 对已注册条目以同步 submit
  （本 boot `pspstat_waitflag=0`，`psp+0x28 bit0=0`）→ `_psp_cmd_km_submit` →
  `_psp_cmd_km_resp_check` 在 `0xc2c02bb movl %ecx,(%rdx)` 把响应状态 0 写入记录；
  这要求列表 count>0 且条目存在。本 boot count=0、无条目，该路径没有执行。
- `_psp_np_fw_init` 若执行过会把 0x37 条记录全写 2（0xc2c0b74）。观察到 0，说明
  init 未执行；0 是对象初值/未被触碰，不是加载结果。
- 因此 **本 boot 的 `pspstat_status=0` 不能作为“PSP 已加载 VCN”的证据**，也不是
  “PSP 拒绝”（status 4）的证据；它与 `pspnp_in_status14=0` 一起只说明状态记录从未
  初始化。`pspstat_verdict=4 (NO_ENTRY)` 与 `loaded=0` 与此一致；`pspstat_slot=
  0xFFFFFFFF` 只是未初始化/残留（本 boot bit0=0，slot 数组不被本路径写，p1k §4.2）。

### 4.4 Q4：VCN 固件是否真的从未被 PSP 提交？是否有另一条路径

**本 boot 没有 PSP 提交的证据，且唯一的 PSP 提交路径因列表为空而未执行：**
`_psp_np_fw_load` 是 NP 固件进入 PSP 的唯一一扇门（cmd 6 由它组装，见 p1i §3.1），
本次调用在 `0xc2c1483` 早退。`vcnfw_hits=1` **只证明** VCN SW init 时
`cosReadFirmware`/`getFirmware` 命中了注入对象并拿到字节大小（574800），不等于
PSP 接受或提交。

静态上的其他 VCN 固件使用路径（均非 PSP 提交）：

- `engine_3_0_set_fw_entry_info`（0xc301008）：`internal_cos_read_fw` 把注入镜像拷入
  `engine_impl+0x270` 的 1 MiB 缓冲（0xc301076 写 0x100000），设
  `+0x278=1`、`+0x280=ptr`、`+0x288=size`、`+0x290=handle`、`+0x298=version`。
- `engine_sw_init`（0xc2f3778）：把上述字段拷到 SW init 回调输出 `+0x28..+0x48`
  （0xc2f3aac-0xc2f3adf），前提 `engine_impl+0x2e0 == 0`（`_internal_read_config_setting
  (engine,3)`，0xc2f391c）；随后 `_ipi_vcn_sw_init_instance` 才可能把 ptr/size 登记
  进 TTL（0xc318daf）。若 `+0x2e0 != 0`，VCN 不注册（静态门，p1i §3.3）。
- `engine_hw_init`（0xc2f3e28）：按 `+0x280/+0x288` 计算 ucode 偏移，把固件拷到 VCPU
  cache 缓冲 `+0x2d0`（0xc2f3f89 分配，0xc2f3fd1 拷贝），并查
  `internal_cgs_query_fw_load_status`（0xc2f400b）。该路径由 VCN 的
  `initHardware`/`engine_initialize`（0xc2f4521）在队列/引擎启动时走，**不向 PSP
  提交**；p1h 已记录本机 boot 期未见 VCN 上电（`vcnst_*` 全 1），是否在后续队列
  启动进入本次 boot 未验证。
- `engine_initialize` 的 PSP 等待分支仅以 `engine_impl+0x2e0 != 0` 为前提
  （0xc2f4538），走 `engine_vcn_fw_loaded` → `query_fw_load_status`，是查询不是提交。

**结论：** 本 boot 的 VCN 固件字节在 VCN SW init 阶段被读入引擎缓冲（`vcnfw_hits=1`），
但 PSP 列表为空、无 cmd 6，**没有证据显示 VCN 固件被 PSP 提交过**；PSP 是否最终
接受 VCN 仍为 UNKNOWN。若后续 VCN 队列启动，`engine_hw_init` 的 VCPU cache 路径
可能独立运行，但它与 PSP 加载状态无关（除非 `+0x2e0` 不为 0，需运行值）。

### 4.5 Q5：下一步只读/静态方案（按推荐排序）

**方案 1（首选，零新代码、零重启，同一 boot 立即读）：读已存在的 PSP 诊断键与日志**

本 boot 的探针仍在；以下键由现有插件发布（`src/plugin/kern_start.cpp`）：

```sh
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(psp_[a-z0-9_]+|pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" = [0-9]+' | sort -u
# 关键：psp_hw_init_calls/psp_hw_init_ret, psp_hw_sub_calls/psp_hw_sub_ret,
#       psp_sw_init_calls/psp_sw_init_ret, psp_sw_init_sub_calls/psp_sw_init_sub_ret,
#       psp_np_fw_load_calls/psp_np_fw_load_ret, psp_dtm_init_ret, psp_hw_a2_18
/usr/bin/log show --last 30m --style compact 2>/dev/null | grep -E '_psp_hw_init entered|_psp_hw_init returned|_psp_np_fw_load entered|_psp_np_fw_load returned'
# 或 dmesg / 既有 capture；比较两处日志里的 psp_buf=%p 是否同一指针
```

判据：

| 读数 | 判读 |
|---|---|
| `psp_hw_sub_calls=0`（或 `psp_hw_init_calls=0`） | `_psp_hw_init` 从未执行 → `_psp_np_fw_init` 从未执行 → `count=0,status=0` 是零初值；本次 load 来自 event/power-up 路径。继续查为何 PSP hw init 未跑（`psp_sw_init_*`、`ttl_hw_init_ret`、hook 日志）。 |
| `psp_hw_sub_calls>0` 且 `psp_hw_sub_ret=0`，两次日志 `psp_buf` 相同 | hw_init 成功且 init 必已执行 → 状态记录应为 2 → 与 `in_status14=0` 冲突；按规则 16 先怀疑仪器：核对采样/快照 offset（0x106c）或对象身份（日志指针）或快照时机。 |
| `psp_hw_sub_calls>0` 且 `psp_hw_sub_ret≠0` | hw_init 在中途失败（先查 `psp_dtm_init_ret`/`psp_km_init_ret`/ring init）；未走到 init，load 来自 event 路径。 |
| `psp_np_fw_load_calls` 与快照 `pspnp_*` 同步 | 观察到的 load 计数=1；结合日志归属判断是哪个调用点。 |

风险：无（纯读已有键/日志）；无需新代码；无需重启。

**方案 2（若方案 1 不能定论）：hook `_psp_np_fw_init`（0xc2c0a98）记录入参**

新代码（只读，需用户安装新插件并重启一次）：

- 在 `_psp_np_fw_init` 入口记录 `rdx`（count，来自 `-0x744` 的 TTL 组装计数）与 `rsi`
  （源表指针），扫描源表前 min(count,0x2d) 条记录，发布是否存在 id 14/42 及 size；
  可选发布 TTL 列表 `ttl+0x7b0`（在 `_ipi_psp_hw_init` 钩子/`_IpiSetFwEntry` 钩子中）。
- 判据：若 `count=0` → VCN（以及所有 IP）未注册进 TTL 列表，追
  `_ipi_vcn_sw_init_instance` 的前置门（SW init 回调成功、`engine_impl+0x2e0==0`、
  门铃分配）以及 SW init 是否运行；若 `count>0` 且无 14 → VCN 注册未发生/被跳过；
  若含 14 → PSP 列表本应含 VCN，回到 load 入口 `in_count` 应 >0 的预期。
- 风险：新增 RouteRequest（符号存在；遵守 RULES 2/3/4：首五字节、符号长度）；
  仅只读 dword；不做 mailbox/寄存器写。需重启（安装 dev 插件 + 一次 boot）。

**方案 3（备选，最小新增面）：在现有 `hooked_ipi_psp_hw_init` 内记录 TTL 计数**

- `_ipi_psp_hw_init` 的 `dev` 实参链可读 TTL 计数（静态：`0xc3160bf movl 0x7b0(%r12)`，
  `r12 = *(%rbx)`），但当前 hook 只接收 `dev`，需要按 p1i 的字段链路核实指针；
  或 hook `_IpiSetFwEntry` 计数每次注册（CGS id 20/21）。判据同上；改动面小于方案 2
  但依赖 TTL 指针布局，需谨慎的越界守卫。风险中低，需新代码/重启。

**不建议：** 调用 `_psp_get_firmware_load_status`/`_psp_np_fw_load_wait_and_get_status`
（等待分支会写记录/槽，p1j）；用 VCN MMIO 推断 PSP；任何 C2PMSG/mailbox 写。

## 5. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` / `git branch --show-current` | `5c61195` / `wujie14-680m` |
| 工作区 | `git status --short` | 仅用户原有 `M tools/modeset.m`、`.vscode/`、`__pycache__`；本报告未跟踪 |
| 静态读 | `build/re/hwlibs.dis`：`_psp_np_fw_init` 0xc2c0a98 xref、`_psp_hw_init` 0xc2bbfe2 控制流、`_ipi_psp_hw_init` 0xc315f5b、`_psp_np_fw_load` 0xc2c1404 入口/早退、`_psp_event_notification`/`_psp_power_up_event` xref、`_IpiSetFwEntry` 0xc30d6cf、`_ipi_vcn_sw_init_instance` 0xc318a31、`_ttl_initialize` 0xc3036c3 | 见 §4 地址/行号 |
| 反汇编 xref 计数 | `grep -n '_psp_np_fw_init>'`, `grep -n '_psp_np_fw_load>'` | init 仅 1 个调用点；load 3 个 xref（见 §4.2 表） |
| OS vs 提取物 | `sw_vers`（p1k 记录） | 25G429 与 `build/re/hwlibs.dis` 一致 |
| hosttest/构建 | 无源码改动 | 不需要（未运行） |
| 硬件读写 | 无 | 本子代理未做任何硬件访问 |

## 6. 实机/用户验证

- 用户读数见 §3；判读见 §4/§7。
- 对照/回归指标（同 boot 用户提供）：`RBFBScaledActive=Yes`、
  `RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1`（显示合同保持）。
- 未验证项：本 boot 的 `psp_hw_*`/`psp_sw_*`/`psp_np_fw_load_*` 现有键值；hook 日志中
  `psp_buf` 指针是否一致；`_psp_np_fw_init` 是否曾以 count=0 执行；TTL 注册是否发生。

## 7. 子代理结论

- **Q1：** `pspnp_in_count=0` = NP 固件列表在本次 `_psp_np_fw_load` 入口为空，原函数
  `0xc2c1483` 早退、无 cmd 6 提交；列表唯一填充者 `_psp_np_fw_init` 唯一调用点是
  `_psp_hw_init` 的 `0xc2bc3c7`，其 count/ptr 由 `_ipi_psp_hw_init` 从 TTL
  `ttl+0xa8`/`ttl+0x7b0` 组装（`0xc3160bf`/`0xc316358`）；VCN 的注册在
  `_ipi_vcn_sw_init_instance` `0xc318daf`，而 `_ttl_initialize` 先 SW init
  （0xc30375e）后 HW init（0xc303775），设计上注册应早于 PSP HW init。
- **Q2：** 在 `_psp_hw_init` 路径上快照不可能早于 `_psp_np_fw_init`（控制流固定：
  init 成功后经 0xc2bc3d1→0xc2bc3e6→0xc2bc111→0xc2bc137 才 load）；但 init 无条件
  把全部状态记录写 2，而 `pspnp_in_status14=0`，说明该对象根本没跑过
  `_psp_np_fw_init`，因此本次 load 极可能来自不初始化列表的另两个 xref
  （`_psp_event_notification` 0xc2bcd24 尾跳、`_psp_power_up_event` 0xc2bd249），
  或 `_psp_hw_init` 未在此对象上成功执行。`count=0/status=0` 是同一零初值的表现。
- **Q3：** `pspstat_status=0` 在本 boot 不是成功证据：成功 0 只能由 cmd 6 同步响应
  （0xc2c02bb）写入，而列表为空未提交；init 若跑过会写 2。故 0 = 未初始化默认值，
  不能用于“PSP 已加载 VCN”。
- **Q4：** 本 boot 没有 VCN 被 PSP 提交的证据（唯一提交路径空列表早退）；
  `vcnfw_hits=1` 只说明注入镜像在 VCN SW init 被读入 `engine_impl+0x270` 缓冲。
  `engine_hw_init` 的 VCPU cache 路径（0xc2f3fd1）独立于 PSP，是否在后续队列启动
  运行未验证（本机 boot 期 VCN 未上电，p1h）。
- **Q5：** 先做零代码/零重启的现有键与日志判读（`psp_hw_sub_calls/ret` 等，区分
  hw_init 是否跑过、对象指针是否一致），不决再做新 hook `_psp_np_fw_init`（记录
  count/源表）或 TTL 注册钩子（新代码+重启，只读）；不调用写状态的 Apple 状态函数，
  不用 VCN MMIO 推断 PSP。
- **是否达成阶段目标：** 是（完成读数判读与静态证据链；给出排序方案与判据）。
- **是否可进入下一阶段：** 否；VCN 是否有 PSP 接受证据仍为 UNKNOWN，先按 §4.5 方案 1
  在同一 boot 补读现有键。
- **子代理签名/日期：** vcn-p1m，2026-12-31
