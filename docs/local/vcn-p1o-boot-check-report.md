# VCN Phase 1o 只读检查报告（`pspinit_*` 读数与静态反汇编矛盾根因：用错了 HWLibs kext）（vcn-p1o）

> 分支 `wujie14-680m`，基线 HEAD `6900debaea621137e395123dc41a7abffb975fed`
> （`git rev-parse HEAD` 确认），探针实现提交 `5be3fae`（UUID
> `74F859AC-639B-33C3-AABB-F7345A78B517`，用户已安装并重启）。
> 本报告只做静态/只读分析（含把 `SystemKernelExtensions.kc` 里的
> `AMDRadeonX6800HWLibs` 只读解压到临时目录比较）；**不改源码/测试/Makefile**，
> 未 sudo、未装/卸 kext、未改 boot-args、未重启、未 push、未改 main、未读
> NootedRed/NootRX、未提交用户文件与 `docs/local`；未做任何硬件寄存器访问。

## 1. 任务与阶段

- 阶段：VCN Phase 1o（解释 vcn-p1n 实机 `pspinit_*` 与静态反汇编的矛盾；
  原因排序 + 下一步只读/静态方案）。
- 基线提交：`6900deb`（`docs(local): vcn-p1n report and static acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、
  `docs/local/vcn-p1k-boot-check-report.md`、`docs/local/vcn-p1l-report.md`、
  `docs/local/vcn-p1m-boot-check-report.md`、`docs/local/vcn-p1n-report.md`、
  `docs/local/vcn-p1n-acceptance.md`、`docs/JOURNAL.md`（tag `vcn-p1k`…`vcn-p1n`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1o-boot-check-report.md` | 新建本报告（不提交） | 否（只读静态分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1o` 条目（仅提交该文件） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、`vcn-plan.md`；
未运行 `tools/*.sh`、`efi.sh`、安装/加载命令；未提交 `docs/local` 报告、
`tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`。
只读解压的 X6800 二进制放在
`/var/folders/jc/9stbb68d7tb62hpsclxsx_pw0000gn/T/kilo/AMDRadeonX6800HWLibs`
（临时目录，不在仓库内，未提交）。

## 3. 用户实机读数（逐字，任务给定）

```
"pspinit_arg_count"=16
"pspinit_calls"=1
"pspinit_post_count"=0
"pspinit_post_ok14"=0
"pspinit_post_ok42"=0
"pspinit_post_status14"=0
"pspinit_post_status42"=0
"pspinit_refusal"=0
"pspinit_ret"=0
"pspinit_same_obj"=1
"pspinit_verdict"=0
"pspnp_in_count"=0 ... (all pspnp in/out zeros)
"pspstat_calls"=1 "pspstat_count"=0 "pspstat_entry_ok"=0 "pspstat_status"=0 "pspstat_verdict"=4 "pspstat_samples"=74 ...
RBFBScaledActive=Yes RBFBAmtFlipPitchBad=0 RBFBReadbackOk=1
```

## 4. 根因（静态证据）

### 4.1 结论：`build/re/hwlibs.dis` 来自**没在运行的** `AMDRadeonX6000HWLibs`；本机实际加载的是 `AMDRadeonX6800HWLibs`（同一 OS 25G429 的两个兄弟 kext）

- 运行机 `sw_vers`：`ProductVersion 26.7.4`，`BuildVersion 25G429`。
- `kmutil showloaded` 实际加载的是 `com.apple.kext.AMDRadeonX6800HWLibs`
  （UUID `C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1`），**没有**加载
  `AMDRadeonX6000HWLibs`（`kmutil showloaded | grep -i AMDRadeon` 只有
  X6000HWServices / X6000Framebuffer / X6800HWLibs / X6000）。
- 插件本来就以 X6800HWLibs 为 HWLibs 目标：`src/plugin/kern_start.cpp:163`
  `kextPathHWLibs = ".../AMDRadeonX6800HWLibs.kext/.../AMDRadeonX6800HWLibs"`，
  `kern_start.cpp:199` `{ "com.apple.kext.AMDRadeonX6800HWLibs", ... }`；
  `routePSPRingTmr()` 在 `processHWLibs()`（`kern_start.cpp:21269`）里被调用。
- 但仓库里的反汇编是另一个 kext：`build/re/hwlibs.dis` 首行
  `build/re/AMDRadeonX6000HWLibs: file format mach-o 64-bit x86-64`；
  `dwarfdump --uuid build/re/AMDRadeonX6000HWLibs` =
  `F8070234-57B0-3107-AC79-F3AA1C816072`，`__TEXT` 起始 `0xc273000`，
  bundle id 字符串 `com.apple.kext.AMDRadeonX6000HWLibs`。
- 两者都在 `SystemKernelExtensions.kc` 里（`kc_extract.py --list | grep HWLibs`
  同时列出 `0xc273000 ... AMDRadeonX6000HWLibs` 与
  `0x123ee000 ... AMDRadeonX6800HWLibs`）。VCN p1/p1h…p1n 静读全部引用了
  X6000 这份（见 `docs/local/vcn-p1*.md` 与 `docs/JOURNAL.md` 81763/81824/
  81885 等行），**从 VCN 研究一开始就取错了同名函数所在的兄弟 kext**。
  `tools/re/ptrsym.py` 的 `"HWLibs": "AMDRadeonX6800HWLibs"` 也说明工具默认
  应当是 X6800。

### 4.2 只读解压真实加载的 X6800HWLibs 并对比

在临时目录只读解压（`python3 tools/re/kc_extract.py
/System/Library/KernelCollections/SystemKernelExtensions.kc
com.apple.kext.AMDRadeonX6800HWLibs <tmp>`），UUID 与 `kmutil showloaded`
一致（`C3C1D191-…`）。`nm -m`：
`_psp_np_fw_init = 0x125a5c0c`（X6000 是 `0xc2c0a98`），
`_psp_np_fw_load = 0x125a6578`，`_psp_np_fw_load_wait_and_get_status = 0x125a6a2e`。

**X6800 的 `_psp_np_fw_init`（0x125a5c0c）与 X6000 的指令序列几乎逐条相同，
但 PSP 对象字段整体偏移 −0x50：**

| PSP 对象字段 | X6000（`hwlibs.dis`，错） | X6800（实际加载） | 差值 |
|---|---|---|---|
| `_psp_np_fw_init` 清零起点 | `0x20d8` | `0x2088` | −0x50 |
| NP 列表基址（stride 0x28） | `0x2c08` | **`0x2bb8`** | −0x50 |
| NP 列表计数 | `0x34a0` | **`0x3450`** | −0x50 |
| 每项加载标志（`0x34a4+i*4`） | `0x34a4` | **`0x3454`** | −0x50 |
| 状态记录基址（stride 0x64） | `0xb58` | **`0xb08`** | −0x50 |
| id14 状态 | `0x106c` | **`0x101c`** | −0x50 |
| id42 状态 | `0x1b5c` | **`0x1b0c`** | −0x50 |
| 请求槽基址（`+id*4`） | `0x2b28` | **`0x2ad8`** | −0x50 |

X6800 指令证据（`objdump -d --no-show-raw-insn` 于临时提取物）：

- `125a5c27 leaq 0x2088(%rbx),%rsi` / `movl $0xa50,%edx`（清零）
- `125a5c38 movl %r14d,0x3450(%rbx)`（写 count）
- `125a5c4a leaq 0x2bb8(%rbx),%rdi`（memcpy 目标列表）
- `125a5c59 cmpl $0x0,0x3450(%rbx)`；`125a5cb8 movl 0x3450(%rbx),%ecx`
- `125a5ce1 movl $0xb08,%edx` … `125a5ce8 movl $0x2,(%rbx,%rdx)` …
  `125a5d02 addq $0x64,%rdx` … `125a5d0a cmpq $0x37,%rsi; jne`（0x37 个状态记录
  写 2，stride 0x64；`125a5cf8 movl %edi,0x3454(%rbx,%rsi,4)` 写 flags）
- `_psp_np_fw_load` `125a65f7 cmpl $0x0,0x3450(%rbx)`（count==0 早退）
- `_psp_np_fw_load_wait_and_get_status` `125a6a6d leal -0x1(%r15),%eax`；
  `125a6a71 imulq $0x64,%rax,%rcx`；`125a6a75 movl 0xb08(%rbx,%rcx),%eax`
- `_psp_hw_init` 内唯一调用点 `125a153d callq 0x125a5c0c <_psp_np_fw_init>`
- 槽基址 `125a6c16 leaq 0x2ad8(%rbx,%r13,4),%r13`

### 4.3 对本次读数的解释（完全自洽）

- `pspinit_calls=1`、`pspinit_arg_count=16`、`pspinit_ret=0`、`pspinit_same_obj=1`：
  hook 安装成功、原函数确实以 count=16 在同一个 PSP 对象上执行并返回 0。
  在 X6800 上它把 **16 写到了 `psp+0x3450`**，把 `psp+0x2bb8` 起 16×0x28
  列表拷入，并把 `psp+0xb08+0x64*i`（0x37 条）全部写 2。
- 探针 `rb_pspstat_snap_scan` 读的是 X6000 偏移：`0x34a0`（真实 count 后方
  0x50 字节处）、`0x106c`/`0x1b5c`（真实状态记录内 +0x50）、`0x2c08`
  （真实列表内 +0x50）。这些位置在当前对象里恰为 0，于是
  `pspinit_post_count=0`、`post_status14=0`、`post_ok14=0`、
  `pspinit_verdict=0`、`refusal=0`（读取本身合法，指针在区间内）。
- `pspnp_in/out_*` 与周期采样 `pspstat_*` 也读同一批错误偏移，因此全 0 且
  `pspstat_verdict=4 (NO_ENTRY)`。**这三个零不是 PSP 未初始化的证据**。
- 之前 p1k/p1m/p1n 的“列表为空”“init 未跑”“status 0=未初始化”等结论
  全部建立在 X6000 偏移上，**应视为被本报告撤回**；PSP 是否已接受 VCN
  仍未知，但“init 没跑”已被 p1n 的 `arg_count=16/ret=0` 排除。

## 5. 回答任务问题（原因排序与判据）

### 1) 最可能原因排序

1. **(d) 反汇编与实际运行版本不一致 —— 决定性，已证。**
   不是 OS build 不一致（运行机与提取物同为 25G429），而是提取错了 kext：
   `build/re/AMDRadeonX6000HWLibs`（未加载，UUID `F8070234-…`）≠ 实际加载的
   `AMDRadeonX6800HWLibs`（UUID `C3C1D191-…`）。两者 PSP 对象布局恰好整体
   相差 0x50，故所有读取偏移都差 0x50。判据：见 §4 的 UUID、`kmutil
   showloaded`、X6800 指令证据；预测换用 X6800 偏移后 `post_count` 应为 16、
   `post_status14` 应为 2。
2. **(b) 快照读取逻辑本身不是原因（错的是常量）。**
   `rb_pspstat_snap_scan`/`rb_pspstat_rd32_bounded` 的边界检查正确：
   `RB_PSPSTAT_SNAP_SPAN=0x34a4` 对 X6000 布局（count 0x34a0）够用；对 X6800
   正确偏移也够用（正确 count 0x3450，列表最末项 eoff+0x1c =
   `0x2bb8+0x36*0x28+0x1c = 0x3444 < 0x3454`）。`refusal=0` 说明读取没有
   被拒绝（`count` 读出来就是 0，进入 `snap_id` 时 count=0 不触发 E_SPAN）。
   它只是忠实地读了错误的 0x34a0。
3. **(a) hook 机制正常 —— 已由读数排除。**
   `pspinit_calls=1` 证明 RouteRequest 生效；`ret=0` 证明
   `orig_psp_np_fw_init` 非空且原函数执行返回成功；`arg_count=16` 是真实
   调用方（`_psp_hw_init` 0x125a153d 传入的 TTL 计数）；RULES 2 首五字节
   `55 48 89 e5 41` 无分支；`orig` 是 Lilu 的 trampoline，调用约定
   rdi=psp,rsi=entries,edx=count 正确（X6800 与 X6000 入口一致：
   `125a5c1a movl %edx,%r14d; 125a5c1d movq %rsi,%r15; 125a5c20 movq %rdi,%rbx`）。
   唯一问题是后续快照读了错误偏移。
4. **(c) 时序/线程/另一对象 —— 基本排除。**
   `same_obj=1` 说明 init 的 psp 就是 hook 记录的 `g_pspstat_obj`；wrapper 只被
   调一次且 `arg_count=16` 与 TTL 计数一致；调用位于 `_psp_hw_init` 的同步
   调用链（X6800 `125a153d`）。对象在 init 返回后立即被同一线程读取，
   不存在“采样对象不同”的解释。
5. **(e) 返回值/调用约定 —— 正确，不是原因。**
   X6800 `_psp_np_fw_init` 同样在结尾 `movl %r14d,%eax`（0=成功，非 0 为
   分配失败码）；wrapper 用 `int (*)(void*,void*,uint32_t)` 接收 rdi/rsi/edx，
   `pspinit_ret=0` 就是原函数成功。问题仍在偏移。

### 2) `hooked_psp_np_fw_init` 的 snapshot 是否用 `g_pspstat_obj`、键是否会被覆盖

- 代码 `src/plugin/kern_start.cpp:1689-1693`：post 快照用的是局部
  `psp_buf`（`const uint64_t psp = (uintptr_t)psp_buf`），**不是**
  `g_pspstat_obj`；`g_pspstat_obj` 只在 1677 行用于 `same_obj` 比较/其他 hook
  记录。逻辑正确。
- `rbgpu_pspinit_publish`（1656-1672）是这些 `pspinit_*` 键的**唯一**写入点
  （`grep -rn "pspinit_post_count\|pspinit_arg_count" src/` 只命中这里）；
  `rbgpu_diag_set_num` 是异步队列 + 键表覆盖写，不会被后续代码清零；
  表满会丢键（键会缺失而非变成 0）。所以 `=0` 不是发布覆盖，而是读取值
  本身为 0（错误偏移）。

### 3) 下一步只读/静态方案（预计一次新构建 + 重启）

**第 0 步（零重启、只读，已完成大半）：** 以
`SystemKernelExtensions.kc` 的 **AMDRadeonX6800HWLibs** 为唯一权威，重新提取/
反汇编并重导全部 PSP 偏移；`build/re/hwlibs.dis` 需要由 X6800 重新生成。
所有 p1/p1h…p1n 中引用的 X6000 静态地址与对象偏移（VCN 引擎结构、TTL 等）
都应逐条按 X6800 复核——至少 PSP 对象这里是统一 −0x50。

**第 1 步（最小改动、一次构建+重启）：** 把 `src/common/rb_pspstat.h` 的
常量改为 X6800 实测值：

| 常量 | 旧（X6000） | 新（X6800） |
|---|---|---|
| `RB_PSPSTAT_REC_BASE` | 0xb58 | 0xb08 |
| `RB_PSPSTAT_LIST_BASE` | 0x2c08 | 0x2bb8 |
| `RB_PSPSTAT_COUNT_OFF` | 0x34a0 | 0x3450 |
| `RB_PSPSTAT_SLOT_BASE` | 0x2b28 | 0x2ad8 |

（`RB_PSPSTAT_PSP_FLAGS_OFF` 0x28 两版相同；`RB_PSPSTAT_SNAP_SPAN` 随
`COUNT_OFF+4` 自动变为 0x3454，仍覆盖列表末项。）
若想一次 boot 内同时证明“旧偏移=0、新偏移=16/2”，可在
`hooked_psp_np_fw_init` 里增加一个极小直读对照（不经 snap scan）：
`*(uint32_t*)(psp+0x3450)`、`*(uint32_t*)(psp+0x101c)`、`*(uint32_t*)(psp+0x1b0c)`，
以及旧偏移 `0x34a0/0x106c` 作为对照，分别发布 `pspinit_x68_*` 键；
这样无需依赖 snap 扫描即可判定。注意仍只读、opt-in 门控、无硬件写。

**预测与判据（新 boot，`-rbgpupspstat -rbgpuvcnfw`）：**

| 键 | 期望值 | 判读 |
|---|---|---|
| `pspinit_arg_count` | 16（同本次） | TTL 组装计数 |
| `pspinit_ret` | 0 | 原函数成功 |
| `pspinit_post_count` | **16** = arg_count | init 已把列表写对 |
| `pspinit_post_status14` / `42` | **2** | init 无条件写状态 |
| `pspinit_post_ok14` / `ok42` | **1** | 列表含 VCN0/VCN1 |
| `pspinit_verdict` | **1 (RAN)** | init 已跑 |
| `pspnp_in_count` | **16** | load 入口列表非空 |
| `pspnp_in_status14` | **2** | load 前处于已提交初态 |
| `pspnp_out_status14` | **0**（同步提交成功）或 2/4 | 0 = PSP 已接受，2 = 非 0 返回/仍待，4 = 不支持 |
| `pspstat_count` / `entry_ok` | 16 / 1 | 采样器看到条目 |
| `pspstat_status` / `verdict` | 0 / **1 (LOADED)** | 证明 PSP 接受 VCN；`verdict` 从 4 变 1 |
| 对照 | `RBFBScaledActive=Yes`、`RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1` | 显示合同保持 |

若 `post_count` 仍为 0（换成正确偏移后），才回头按规则 16 怀疑原函数/hook
trampoline 或对象身份；按当前证据不会出现。

## 6. 构建与静态验证（子代理执行，不是实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse HEAD` / `git branch --show-current` | `6900deb` / `wujie14-680m` |
| 运行 OS | `sw_vers` | 26.7.4 / 25G429 |
| 加载的 HWLibs | `kmutil showloaded \| grep AMDRadeon` | 加载 `AMDRadeonX6800HWLibs` UUID `C3C1D191-…`；无 X6000HWLibs |
| 仓库反汇编来源 | `dwarfdump --uuid build/re/AMDRadeonX6000HWLibs`；`strings`；`hwlibs.dis:1` | UUID `F8070234-…`；bundle id `com.apple.kext.AMDRadeonX6000HWLibs`（错误 kext） |
| 真实 X6800 提取 | `python3 tools/re/kc_extract.py SystemKernelExtensions.kc com.apple.kext.AMDRadeonX6800HWLibs <tmp>` | 19,299,176 bytes；UUID `C3C1D191-…` 与加载项一致 |
| 符号/偏移对比 | `nm -m` + `objdump -d` 于 tmp X6800（见 §4.2 指令行） | count 0x3450、list 0x2bb8、rec 0xb08、flags 0x3454、slot 0x2ad8（整体 −0x50） |
| hosttest/构建 | 无源码改动 | 不需要（未运行） |
| 硬件读写 | 无 | 本子代理未做任何硬件访问 |

## 7. 实机/用户验证

- 用户读数（§3）已全部用 §4 解释；不需再为 `pspinit_*` 增加新的 boot 才能
  判定“旧读数为错误偏移”。
- 对照/回归指标（同 boot 用户提供）：`RBFBScaledActive=Yes`、
  `RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1`（显示合同保持）。
- 未验证项：换用 X6800 偏移后的 `pspinit_post_count=16`、status=2、
  `pspnp_out_status*`、`pspstat_verdict=1`——需第 1 步一次构建+重启采集；
  PSP 是否最终接受 VCN 仍为 UNKNOWN。

## 8. 子代理结论

- **根因（已证，静态）：** vcn-p1n 的“arg_count=16/ret=0 但 post_count=0”矛盾
  来自**提取了错误的 HWLibs kext**：`build/re/hwlibs.dis` 是未加载的
  `AMDRadeonX6000HWLibs`（UUID F8070234…），而本机加载并由 hook 实际执行的是
  `AMDRadeonX6800HWLibs`（UUID C3C1D191…）；X6800 的 PSP 对象字段整体比 X6000
  偏移 −0x50。实际 init 成功（count=16、写列表/状态），探针读错位置所以
  全是 0；`pspnp_*`/`pspstat_*` 全 0 同样是错误偏移所致，不能作为未加载/未
  初始化的证据。
- **原因排序：** (d) 决定性 > (b) 快照逻辑无误（常量错） > (a) hook 正常 >
  (c) 对象/时序已排除 > (e) 返回约定正确。
- **下一步：** 先零重启按 X6800 重新提取/重导所有 VCN 偏移（含 `build/re/hwlibs.dis`
  重生成），再一次性把 `rb_pspstat.h` 常量改为 X6800 值（可加同 boot 直读对照），
  一次构建+重启验证 `pspinit_post_count=16`、`post_status14=2`、`pspinit_verdict=1`、
  `pspnp_in_count=16`、`pspstat_verdict` 从 4 变 1（LOADED）；在此之前撤回
  p1k/p1m/p1n 基于 X6000 偏移的“列表为空/init 未跑/status=0 未初始化”结论。
- 是否达成阶段目标：是（定位根因、给出证据链与重导方案）。
- 是否可进入下一阶段：否；需按 X6800 修正偏移并完成一次实机验证，PSP 是否
  接受 VCN 仍未证。
- 子代理签名/日期：vcn-p1o，2026-12-31
