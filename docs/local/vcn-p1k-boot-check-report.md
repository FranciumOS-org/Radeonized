# VCN Phase 1k 只读检查报告（`-rbgpupspstat` 首个实机读数）（vcn-p1k）

> 分支 `wujie14-680m`，基线 HEAD `d010dea`（`git rev-parse HEAD` 确认；
> `docs(local): vcn-p1j report and static acceptance`），探针实现提交 `9076087`。
> 本报告分为子代理静态分析（25G429 `build/re/AMDRadeonX6000HWLibs` 反汇编）与用户
> 实机读数（任务给定、逐字引用）。**不改源码/测试/Makefile，不做任何硬件访问**；
> 子代理未 sudo、未装/卸 kext、未改 boot-args、未重启、未 push、未改 main，
> 未读 NootedRed/NootRX，未提交用户文件与 `docs/local`。

## 1. 任务与阶段

- 阶段：VCN Phase 1k（`-rbgpupspstat` 首个实机 boot 读数判读 + 下一步只读判定方案）
- 基线提交：`d010dea6aa5dacc45b2e6008dd884e80a39c9e23`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p1i-report.md`、
  `docs/local/vcn-p1j-report.md`、`docs/local/vcn-p1j-acceptance.md`、
  `docs/local/vcn-p1c-boot-check-report.md`、`docs/JOURNAL.md`（tag `vcn-p1i`/`vcn-p1j`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1k-boot-check-report.md` | 新建本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1k` 条目（单独提交，仅此文件） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、`vcn-plan.md`；
未提交 `docs/local` 报告、`tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、
`tools/re/__pycache__/`；未运行任何 `tools/*.sh`、`efi.sh`、`kmutil` 安装命令。
所有静态地址均来自 `build/re/hwlibs.dis`（25G429，与运行机 `sw_vers` = macOS 26.7.4
`25G429` 一致，已核对）。

## 3. 用户实机读数（逐字，任务给定）

```
"pspstat_calls"=1
"pspstat_count"=0
"pspstat_entry_ok"=0
"pspstat_entry_ptr"=0
"pspstat_entry_size"=0
"pspstat_id"=14
"pspstat_loaded"=0
"pspstat_obj"=1
"pspstat_on"=1
"pspstat_refusal"=0
"pspstat_ret"=0
"pspstat_samples"=46
"pspstat_slot"=4294967295
"pspstat_status"=0
"pspstat_vcn1_entry_ok"=0
"pspstat_vcn1_entry_ptr"=0
"pspstat_vcn1_entry_size"=0
"pspstat_vcn1_loaded"=0
"pspstat_vcn1_ret"=0
"pspstat_vcn1_slot"=242176
"pspstat_vcn1_status"=0
"pspstat_vcn1_verdict"=4
"pspstat_verdict"=4
"pspstat_wait"=0
"pspstat_waitflag"=0
"vcnfw_hits"=1 vcnfw_hooked=1 vcnfw_obj=0 vcnfw_on=1 vcnfw_refusal=0 vcnfw_size=574800
RBFBScaledActive=Yes RBFBAmtFlipPitchBad=0 RBFBReadbackOk=1
```

用户尚未移除 token、尚未重启；采样 `samples=46`（2 s 周期，约 92 s）表示门限满足后
连续采样稳定（诊断键只在变化时打印日志，未提供日志内容）。

## 4. 静态分析（回答 Q1/Q2/Q3）

### 4.1 Q1：`psp+0x34a0` 列表不是"加载期临时"的，没有任何释放/清零

**结论：不是临时的；`psp_np_fw_init`/`psp_np_fw_load` 路径没有释放或清零该列表。**
因此 `entry_ok=0`（`count=0`）不是"加载后被 Apple 清掉"的仪器伪影，它表示**采样时**
该 PSP 对象的 NP 固件列表为空。

证据（`build/re/hwlibs.dis`）：

- 列表是 PSP 对象内的**内联固定数组**：基址 `psp+0x2c08`，容量 `0x37` 条 × `0x28`
  字节 = `0x898`，`0x2c08 + 0x898 = 0x34a0` —— 计数字段正好紧跟在数组之后
  （`_psp_np_fw_init` 0xc2c0ad6 用 `memcpy(dst=psp+0x2c08, src, count*0x28)`，
  `count` 来自 `0xc2c0ac4 movl %r14d, 0x34a0(%rbx)`）。
- **全 binary 中只有一处写 `0x34a0`**：`0xc2c0ac4`（`_psp_np_fw_init`）。其余命中
  （`c2bccd6`、`c2bd20f`、`c2c0ae5`、`c2c1483`、`c2c1725`、`c2c19fc`、`c2c1bbc`…）全是读。
- `_psp_np_fw_init` 只在入口对 `psp+0x20d8` 长 `0xa50` 做一次 zero
  （`0xc2c0abf`，区间 `[0x20d8, 0x2b28)`）——**不覆盖**列表 `0x2c08..0x34a0`
  与计数 `0x34a0`。
- 全 binary 的 `_psp_cos_zero_memory` 调用点（`c2bba59`、`c2bf413`、`c2bf9a6`、
  `c2bf9d1`、`c2bfb43`、`c2c0abf`、`c2c2ef5`、`c2c867e`、`c2c8693`、`c2c97b4`、
  `c2c97c9`）与 `memcpy/memset`（`0x100e4`/`0x100de`/`0x100b4`）调用点都没有把
  `0x2c08..0x34a4` 或 `0x34a0` 作为目的区间。
- 列表在 load 之后仍被多条路径复用（说明它生命周期 = PSP 对象生命周期）：
  `_psp_np_fw_save` 0xc2c19c6（读 `0xc2c19fc`）、`_psp_np_fw_restore` 0xc2c1b94
  （读 `0xc2c1bbc`）、`_psp_np_fw_load_service` 0xc2c1e65、`_psp_np_fw_update_vcn_sram`
  0xc2c1d03、`_psp_power_up_event` 0xc2bd1ba（再调 load `0xc2bd249`、restore
  `0xc2bd28f`）、`_psp_event_notification` 0xc2bccd6（按条目 +0x08 重算 `0x34a4`
  标志并尾跳 `0xc2c1404`）。
- `_psp_np_fw_load` 本身在 `count==0` 时立即返回 0：`0xc2c1483 cmpl $0,0x34a0(%rbx)`
  → `je 0xc2c17eb`（`xorl %eax,%eax`）。它从不写 `0x34a0`，也不写列表条目。

**因此 `calls=1` + `count=0` 的联合解读：** 观察到的唯一一次 `_psp_np_fw_load` 调用
极可能走了 `count==0` 的早退路径（无任何提交），而不是"提交后列表被释放"。
`entry_ok=0` 不是"VCN 曾经在列表、后来被清掉"；在这个对象/这条调用上，它说明
**PSP 没有收到 VCN 条目**。但 `calls=1` 本身只证明 hook 拦截到一次调用并返回，
不证明该调用做过任何提交。

### 4.2 Q2：`status=0` 的语义、`slot` 的含义、能否说明 PSP 已加载 VCN

**`psp_get_firmware_load_status` 的语义（`_psp_np_fw_load_wait_and_get_status`
0xc2c18ba）：**

- `0xc2c1901` 读 `psp+0xb58+0x64*(id-1)` 首 dword：值为 4 → 打印并返回 4
  （`0xc2c1929`）；否则在 `0xc2c1941` 判断 `psp+0x28 bit0` 且 status≠0 时进入
  完成等待，之后 `0xc2c1980 testl %eax,%eax; je` → 成功分支 `0xc2c19a7`
  （调用者 `+4` 写 1、返回 0）；非 0 → 记录并返回 2。
- 所以 **status=0 = "完成响应被接受/成功"**；**4 = 能力/不支持**；**2 = 已初始化/已提交
  （未完成）**。status=0 **不是** `_psp_np_fw_init` 的默认值：init 在
  `0xc2c0b74..0xc2c0b96` 的循环（0x37 次）**无条件**把全部 0x37 条记录首 dword
  写为 **2**。

**status 0 是怎么产生的（本 boot 配置相关，关键）：**

- `_psp_np_fw_load` 提交前把记录写 2（`0xc2c165e`），随后
  `_psp_cmd_km_submit(psp, cmd, record, slotptr)`（`0xc2c1672`/`0xc2c1679`）。
- `_psp_cmd_km_submit` 0xc2bfdd2：`rcx` 存为 `r13`（0xc2bfde3），`rdx`（状态记录）
  存为 `-0x38(%rbp)`（0xc2bfe07）。当 `slotptr == NULL`（`0xc2bfebc je 0xc2bfecc`）
  时走**同步完成**路径：`_psp_cmd_km_fence_wait` 0xc2c0170 → `_psp_cmd_km_resp_check`
  0xc2c021b（0xc2bfef8）→ `_psp_cmd_km_release_buf` 0xc2bfd06。`resp_check`
  在 `0xc2c02bb movl %ecx,(%rdx)` 把**命令响应的状态字**写进状态记录；响应状态 0
  = 成功、函数返回 0。`slotptr != NULL` 时只在 `0xc2bfec1` 把本地缓冲索引写进槽后
  立即返回（status 保持 2，等调用者来 wait）。
- `_psp_np_fw_load` 选择 slotptr 取决于 `psp+0x28 bit0`：`0xc2c1562 testb $0x1,
  0x28(%rdi)`，为 0 时 `cmoveq` 取 `psp+0xb38/0xb48` 且 **slotptr=0**
  （`0xc2c14d9` 初值、`0xc2c1576..0xc2c1581`、`0xc2c1672 movq -0xa8(%rbp),%rcx`）。
- 本 boot `pspstat_waitflag=0`（`psp+0x28 bit0` 为 0）。该 bit 的来源：
  `_psp_read_config` 0xc2bb97e 在 config dword 0 == 1 时 `0xc2bb99c orb $0x1,
  0x28(%rbx)`；`psp_hw_init` 的 `0xc2bc039..0xc2bc047` 把 `arg2+0x1c` 左移 1 写
  bit[1:0]（bit1 = IsSriovVf，`_ipi_psp_hw_init` 0xc31622b），bit0 置 0。
- **因此在这个非 VF 配置下，一次成功的 `psp_np_fw_load` 会把该 ID 的状态记录写成 0**
  （同步 submit 的 `resp_check` 返回 0 → `movl %ecx,(%rdx)` 写 0）。**status=0 就是
  "非 VF 同步提交成功"的常态结果，不是未初始化默认值。**

**slot 字段：**

- 槽数组 `psp+0x2b28+id*4` **不在** init 清零区间（清零止于 0x2b28）；只有
  `slotptr != NULL` 的路径才写它（submit 写缓冲索引 0xc2bfec1；`release_buf`
  写 -1，p1j 已证 0xc2bfd1b/0xc2bfd26）。本 boot `bit0=0`，`psp_np_fw_load`
  传的 slotptr 是 NULL，**该数组不会被本路径写**。
- 所以 `slot(id14)=0xFFFFFFFF` 恰好像"已释放标记"，但该标记只在 wait/完成路径
  （需要 bit0=1）才出现；本 boot bit0=0，所以 **0xFFFFFFFF 只是未初始化的陈旧值，
  不能当作"已提交并释放"**。`vcn1_slot=0x3b200`（242176）同样只是未初始化值
  （submit 写入的索引范围是 0..15），无意义。**三个 slot 读数都不构成证据。**

**能否说明 PSP 已加载 VCN？**

读数之间**存在自相矛盾**：

| 观测 | 静态模型下的含义 |
|---|---|
| `count=0` / `entry_ok=0` | 列表为空；且列表不被清 → 说明 load 早退、没提交 |
| `status(id14)=0`、`status(id42)=0` | 非 VF 下 = 该 ID 的 cmd 6 响应成功（要求列表里有该条目并提交过） |
| `waitflag=0` | 本 boot 走同步 submit；`psp_np_fw_load` 若执行过提交，count 应仍 >0 |

同一对象上这三点不能同时由正常流程产生：若 `psp_np_fw_init` 跑过，所有记录会被置 2，
且 count 不会被清；若 init 没跑过，则 count=0 且 status=0 是**零内存默认值**。
所以两种可能：

1. **采样对象从未被 `_psp_np_fw_init` 初始化**（或 hook 捕获到的不是 boot 初始化过的
   那个对象 / 对象被回收复用）：`count=0`、`status=0` 都是零值，slot 是残留内存。
   此时读数不指向任何 PSP 结论。
2. **对象初始化并提交成功过**，之后 `count` 被某个 HWLibs 之外的写者清零（静态在
   `AMDRadeonX6000HWLibs` 内找不到任何写 `0x34a0` 的代码）——不可信/未证。

**结论：`status=0` 单独来看是"成功"语义，但它与 `entry_ok=0`/`count=0` 不相容；
按静态模型二者最多只能有一个为真。因此本 boot 的 `status=0` 不能当作"PSP 已加载
VCN"的证据，也不能当作"PSP 拒绝 VCN"（status 4）的证据。**

### 4.3 Q3：`pspstat_calls=1` 的含义与来源

- 来源：`hooked_psp_np_fw_load`（`src/plugin/kern_start.cpp:1584`）在调用
  `orig_psp_np_fw_load(psp_buf)` **返回之后** `g_pspstat_load_seen++`
  （`kern_start.cpp:1595`）；采样器把该计数发布为 `pspstat_calls`
  （`kern_start.cpp:12557`）。
- 它证明：hook 已安装、被抓到**一次** `_psp_np_fw_load` 调用且原函数返回过；
  同一次调用把 PSP 对象指针写入 `g_pspstat_obj`（因此 `pspstat_obj=1`）；
  采样门限（hwlibs patched + 对象非 0 + load_seen>0 + 1 s settle）之后连续
  采样 46 次（`samples=46`）。
- 它**不证明**任何条目被提交：`count=0` 时 `_psp_np_fw_load` 在 `0xc2c1483`
  早退并返回 0（0xc2c17eb），调用照样计数。
- 能否用更直接证据确认 VCN 条目在那个时刻进入过列表？**当前数据不能**。需要
  在 `psp_np_fw_load` 入口（原函数执行前）做一次快照（见 §5 方案 2），或先读
  本 boot 已有的其他诊断键/日志（§5 方案 1）。

## 5. 下一步只读判定方案（不改 mailbox/寄存器；按推荐排序）

### 方案 1（首选，零新代码、零重启、立即只读）：读本 boot 已有的其余诊断键与 hook 日志

同一 boot（用户尚未重启），只读命令：

```sh
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(psp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" = [0-9]+' | sort -u
# 或完整转储 RBGPUDiag：ioreg -l -w0 -c RembrandtGPUPeer
# hook 日志（插件 rbgpu_log）：
/usr/bin/log show --last 30m --style compact 2>/dev/null | grep -E '_psp_hw_init entered|_psp_hw_init returned|_psp_np_fw_load entered|_psp_np_fw_load returned|pspstat:'
```

（若系统把 `rbgpu_log` 落到 kernel log，可改用 `dmesg | grep -E ...` 或既有 capture 流程。）

判据：

- `psp_hw_sub_calls`（`hooked_psp_hw_init` 的 `rbgpu_diag_inc`，`kern_start.cpp:1386`）：
  - `0` → `_psp_hw_init` 在本 boot 没跑到/没被 hook 到 → `_psp_np_fw_init` 也
    没跑 → 采样对象的 `count=0`/`status=0` 是零初始化值 → **本 boot 的 PSP 列表
    从未被 `psp_np_fw_init` 建立**（仍不直接给出 vcn 注册结论，但解释了矛盾）。
  - `>0` 且 `psp_hw_sub_ret`（`kern_start.cpp:1405`）非 0 → `_psp_hw_init` 走了但
    失败返回；`0` → hw init 成功（那 `psp_np_fw_init` 必已执行 → 对象应被 init 过，
    说明采样对象/时机有问题）。
- `psp_np_fw_load_ret`（`kern_start.cpp:1594`）：`0` = 返回成功（count=0 早退也是 0）；
  `2` = 某条提交失败（dmesg 里 `_psp_print_fw_load_failure_msg` 会给出 "VCN0/VCN1 FW
  failed to load"）。
- `psp_sw_init_sub_ret`（`kern_start.cpp:1375`）、`psp_dtm_init_ret`：正常应为 0
  （可作 boot 健康对照）。
- 日志里两个 hook 的 `psp_buf=%p` 值是否相同、`_psp_hw_init entered` 是否存在：
  - 存在且指针相同 → 对象一致 → `count=0` + `status=0` 的矛盾成立，倾向
    "init 被跳过/对象未初始化"或"对象被重建"；
  - 不存在 `_psp_hw_init entered` 只有 `_psp_np_fw_load entered` → 说明这次 load
    来自 `_psp_power_up_event`（0xc2bd249）等路径，不是 boot 的 hw init 路径。

风险：无（纯读已有键/日志）。是否需要新代码：否。是否需要重启：否。

### 方案 2（下一步若方案 1 仍不决）：在现有 `hooked_psp_np_fw_load` 内做入口/出口快照

新代码（只读，仍需用户安装新插件并重启一次）：

- 在 `hooked_psp_np_fw_load` 调用 `orig_psp_np_fw_load` **之前**读
  `psp+0x34a0`、扫描列表找 14/42（记录 id、size、ptr 存在位）和 `status(id14)`，
  发布到独立键（例如 `pspstat_in_count`、`pspstat_in_ok14`、`pspstat_in_status14`、
  `pspstat_in_ok42`）；调用返回后再快照一次（`pspstat_out_*`）。
- 另外（可选）把 `_psp_hw_init` 入口时的 `psp` 指针与 `psp_np_fw_load` 入口的
  `psp` 指针比较的标志发布（避免 %p 只能看日志）。
- 判据：
  - `in_count>0 && in_ok14=1` → 列表在 load 入口确实含 VCN0（推翻 `entry_ok=0`
    样本的"从未进入列表"解读，指向对象/时机问题）；结合 `in_status14`（若 =2）
    与 `out_status14`（成功提交应=0）可判 PSP 是否接受。
  - `in_count=0` → 这把 load 调用没有给 PSP 任何条目（PSP 未收到 VCN0；与静态
    "列表不被清"一致），需要回到 VCN SW init / `engine_impl+0x2e0` / TTL 注册。
- 风险：仍是只读 dword；在 hook 的早期上下文做 ≤0x37 条扫描，用现有 kalloc 范围
  校验 + count 上限（0x37）防护；不要调用 Apple 状态函数（会写记录/槽，见 p1j）。
- 需要新代码：是（小）；重启：是（安装 dev 插件 + 一次 boot）；无寄存器写。

### 方案 3（备选，更大改动）：hook `_psp_np_fw_init` 0xc2c0a98 记录入参 count/列表

- 在 `_psp_hw_init` 侧的 `psp_np_fw_init(psp, ptr, count)`（0xc2bc3c7 调用）入口
  记录 `count`（r14d）与源列表里是否有 id 14/42；直接回答"TTL→PSP 列表是否含 VCN"。
- 判据：入参 count=0 或列表无 14 → VCN 未注册（追 `_ipi_vcn_sw_init_instance`
  0xc318a31 / `engine_impl+0x2e0` 门）；有 14 且 count>0 → 说明 boot 已把 VCN 交给
  PSP，后续用 pspstat 等。
- 风险：需要新增 RouteRequest（新函数，符号存在；遵守 RULES 2/3/4）；改动面大于
  方案 2；仅在方案 1/2 不足以定位时做。
- 需要新代码：是；重启：是。

### 不建议

- 不要调用 `_psp_get_firmware_load_status`（0xc2bcb84 → `_psp_np_fw_load_wait_and_
  get_status` 0xc2c18ba）：等待分支会写状态记录/请求槽（p1j 已证）。
- 不要用 VCN MMIO（base[1] 0x7e00 等）推断 PSP 加载：p1e/p1g/p1h 已证块未上电时
  全 1，与 PSP 接受无关。
- 不建议任何 mailbox/C2PMSG 写。

## 6. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse HEAD` / `git branch --show-current` | `d010dea6aa5dacc45b2e6008dd884e80a39c9e23` / `wujie14-680m` |
| 运行 OS vs 提取物 | `sw_vers` + `build/re/hwlibs.dis` | 26.7.4 (25G429) / 25G429，一致 |
| 工作区 | `git status --short` | 仅用户原有 `M tools/modeset.m`、`.vscode/`、`__pycache__`；本报告未跟踪 |
| 静态读 | `build/re/hwlibs.dis`（0xc2c0a98/0xc2c1404/0xc2c18ba/0xc2bfdd2/0xc2bc…） | 见 §4（地址/行号引用） |
| hosttest/构建 | 无源码改动 | 不需要（未运行） |
| 硬件读写 | 无 | 本子代理未做任何硬件访问 |

## 7. 实机/用户验证

- 用户读数见 §3；本 boot 的关键判定见 §4.2/§4.3 与 §8。
- 对照/回归指标（用户同 boot 提供）：`RBFBScaledActive=Yes`、
  `RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1`（显示合同保持）。
- 未验证项：`psp_hw_sub_calls`/`psp_hw_sub_ret`/`psp_sw_init_sub_ret` 等本 boot 值；
  hook 日志中的 psp 指针；`psp_np_fw_load` 入口时刻的列表内容。

## 8. 子代理结论（Q5）

- **本 boot 既不是"PSP 已加载 VCN"的证据，也不是"未加载/失败"（PSP 拒绝）的证据。**
  - 不是"已加载"：`pspstat_loaded=0`、`entry_ok=0`、`count=0`（列表为空；`loaded`
    要求 status=0 且有条目，verdict 因此为 4 NO_ENTRY）。
  - 不是"失败/拒绝"：`verdict=4` 只反映"列表无条目"，不是 status=4（不支持）；
    `pspstat_refusal=0`，`status=0` 本身是成功语义值。
  - 数据自相矛盾（`count=0` + 无条目 vs `status=0` 成功语义，而列表不被清、
    init 会把记录置 2）：最可能是**采样对象未被 `psp_np_fw_init` 初始化**或
    object identity/lifetime 问题（采样对象 vs boot 初始化对象），而非 PSP 判定。
- **VCN 是否被 PSP 接受仍为未知（UNKNOWN）。** 下一步按 §5 排序：先做方案 1
  （零代码、零重启，读 `psp_hw_sub_calls` 等 + hook 日志），不决再做方案 2
  （hook 入口快照，需新代码+重启），最后才考虑方案 3。
- 是否达成阶段目标：是（完成读数判读；静态确认列表非临时、status 语义、calls 来源；
  给出只读方案与判据）。
- 是否可进入下一阶段：否；需先按方案 1 补读，PSP 接受与否仍未证。
- 子代理签名/日期：vcn-p1k，2026-12-31
