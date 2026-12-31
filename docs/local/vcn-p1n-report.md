# VCN Phase 1n 报告：`_psp_np_fw_init` 只读 hook 与 init 返回值语义（vcn-p1n）

> 分支 `wujie14-680m`，基线 HEAD `159632f`（`git rev-parse --short HEAD` 确认）。
> 本报告区分子代理静态/构建证据与用户实机观测；**尚无本次新 hook 的实机读数**。
> 子代理未 sudo、未装/卸 kext、未改 boot-args、未重启、未 push、未改 main、
> 未读 NootedRed/NootRX、未写 mailbox/寄存器、未调用会写状态的 Apple 函数，
> 未提交 `docs/local`、`third_party/`、`build*/`、`tools/modeset.m`、`.vscode/`、
> `tools/__pycache__/`、`tools/re/__pycache__/`。

## 1. 任务与阶段

- 阶段：VCN Phase 1n（解释 vcn-p1m 的仪器疑点 `psp_hw_sub_calls=1 sub_ret=0`
  但 `pspnp_in_count=0/status=0`；解释 `psp_hw_init_ret=0x280001`、
  `psp_sw_init_ret=0x200001`；实现只读 `_psp_np_fw_init` hook）。
- 基线提交：`159632f`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p1j-report.md`、
  `vcn-p1k-boot-check-report.md`、`vcn-p1l-report.md`、
  `vcn-p1m-boot-check-report.md`、`vcn-p1m-acceptance.md`、
  `docs/JOURNAL.md`（tag `vcn-p1j`…`vcn-p1m`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_pspstat.h` | 注释补充 `_psp_np_fw_init` 调用约定；新增纯函数 `rb_pspstat_same_obj()`、`rb_pspstat_init_verdict()` 及 `RB_PSPSTAT_INIT_V_*` | 否 |
| `src/plugin/kern_start.cpp` | 新增 `psp_np_fw_init_fn_t`/`orig_psp_np_fw_init`；`hooked_psp_np_fw_init` 包装原函数，返回后只读快照并发布 `pspinit_*`；在 `routePSPRingTmr()` 增加 `_psp_np_fw_init` 的 `RouteRequest` | 否（只读 dword） |
| `tools/hosttest/pspstat_test.c` | 新增 10 条守卫用例（same_obj 5 + init_verdict 5） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1n` 条目 | 否 |
| `docs/local/vcn-p1n-report.md` | 本报告（不提交） | 否 |

未改 Makefile（测试仍在既有 `pspstat_test.c` 内）、2cc、`-rbgpuhevc`、显示路径、
默认 token 表（`rb_defaults.h`）、`vcn-plan.md`。未提交用户文件。

## 3. 静态分析

### 3.1 `_psp_np_fw_init` 调用约定与调用点（25G429 `build/re/hwlibs.dis`）

- 函数入口 `0xc2c0a98 <_psp_np_fw_init>`：
  - `0xc2c0aa6 movl %edx,%r14d`
  - `0xc2c0aa9 movq %rsi,%r15`
  - `0xc2c0aac movq %rdi,%rbx`
  → **rdi = psp 对象，rsi = 条目源表指针，edx = count**。
- 全 binary 唯一调用点 `0xc2bc3c7 callq <_psp_np_fw_init>`（`_psp_hw_init` 内）：
  - `0xc2bc3ba movq 0x8(%r12),%rsi`（源条目表）
  - `0xc2bc3bf movl 0x4(%r12),%edx`（count）
  - `0xc2bc3c4 movq %rbx,%rdi`（psp）
  其中 `r12` 是 `_psp_hw_init` 的 arg2（`_ipi_psp_hw_init` 在
  `0xc31625a/0xc316261` 填 `-0x790` 表指针与 `-0x794` count）。
- 函数体：`0xc2c0ac4 movl %r14d,0x34a0(%rbx)` 写 count；
  `0xc2c0ad6` 起 `memcpy(psp+0x2c08, src, count*0x28)`；
  `0xc2c0b6d..0xc2c0b96` 的 0x37 次循环**无条件**把
  `psp+0xb58+0x64*i` 的首 dword 写 2，并把 `psp+0x34a4+i*4` 写 `i<count`；
  返回 `r14d`（0 成功，或分配失败码）。
- 控制流：`init` 返回 0 后 `0xc2bc3da` 调 `_psp_bootloader_is_sos_running`，
  再调 `_psp_hardware_initialization`（`0xc2bc3e6`）并跳到公共尾部
  `0xc2bc111`；`0xc2bc12b` 若 `r15d==0` 才到 `0xc2bc137` →
  `0xc2bc13a call _psp_np_fw_load`。即 init 在 `_psp_hw_init` 路径上
  必然先于 load 执行。

### 3.2 偏移复核

- `psp+0xb58` 状态记录、步长 `0x64`、以 `id-1` 索引：
  `_psp_np_fw_load_wait_and_get_status` 在 `0xc2c18f9` 算 `(id-1)*0x64`、
  `0xc2c1901 movl 0xb58(%rbx,%rcx),%eax`；id 14 → `13*0x64=0x514`，
  `0xb58+0x514=0x106c`；id 42 → `41*0x64=0x1004`，`0xb58+0x1004=0x1b5c`。
  **vcn-p1k 的 0x106c 公式成立。**
- 列表 `psp+0x2c08`、步长 `0x28`、计数 `psp+0x34a0`：
  `_psp_np_fw_init` 的 `0xc2c0ac4`（count）与 `0xc2c0ad6`（memcpy）；
  `_psp_np_fw_load` 的 `0xc2c14e7`（id +0x04）、`0xc2c15d9`（ptr +0x10）、
  `0xc2c15d5`（size +0x18）。

### 3.3 `0x280001` / `0x200001` 的语义

**结论：两者都是 IPI 包装函数返回的布尔 true（低字节 = 1）的高位残留，
不是错误码，也不是 packed status 的位移错误。**

- 真实 `_psp_sw_init` 成功返回 0（`0xc2bbb10 xorl %eax,%eax`）；失败返回 1/2。
  `_psp_hw_init` 成功把 `r15d=0` 从 `0xc2bc388 movl %r15d,%eax` 返回
  （`psp_hw_sub_ret=0`、`psp_sw_init_sub_ret=0` 即成功）。
- `hooked_ipi_psp_sw_init`/`hooked_ipi_psp_hw_init` 的 typedef 是 `int`，
  记录完整 EAX；而 Apple 的 `_ipi_psp_*_init` 实际只返回 `bool`（只写 `%al`）。
  TTL 序列执行器 `_TlsExecuteIpEntrySeq` 在 `0xc30b07c` 取函数指针返回值后
  `0xc30b081 movl %eax,%r12d; 0xc30b084 testb %al,%al; je 失败路径` — 只判 AL。
- `_ipi_psp_sw_init` 成功路径 `0xc315e8e movb $0x1,%al`，此前最后一条调用是
  `0xc315e89 call _IpiAddNonlocalReserveBytes`，其返回 `%rax` 是页对齐后的
  非本地保留字节数（`_IpiAddNonlocalReserveBytes` 末尾 `addq %rax,0x7c0(%r14)`
  后直接 `retq`）；该值来自 `_psp_sw_init` 输出 +0x04 的 `0x200000`
  （`_psp_sw_init` `0xc2bbab9 movl $0x200000,0x4(%r14)`，在
  `_ipi_psp_sw_init` 的 `0xc315e6a movl -0x1c(%rbp),%r14d` 读回）。于是
  EAX = `0x200000 | 1` = **0x200001**，低位 1 = 成功。
- `_ipi_psp_hw_init` 成功路径 `0xc3163c7 movb $0x1,%al`，其前
  `0xc3163b6 movl -0x7bc(%rbp,%rcx,4),%eax` 依次把 arg3+0x12c/0x130/0x134
  三个 dword 搬到 `rbx+0x178`；最后一次迭代加载 arg3+0x134 到 EAX 后仅替换
  AL=1。这三个 dword 由 `_psp_hw_init` 成功路径 `0xc2bc111` 公共尾部
  `0xc2bc113 movl 0x391c(%rbx,%rax,4),%ecx; 0xc2bc11a movl %ecx,0x12c(%r14,%rax,4)`
  从 `psp+0x391c..0x3924` 复制。本 boot 该 dword 为 0x280000，故
  `_ipi_psp_hw_init` 返回 **0x280001**（低字节 1 = 成功；高位是 PSP 对象
  0x3924 字段，不是错误）。
- 因此 vcn-p1m 的仪器疑点不来自 `psp_hw_init_ret` 的“非 0 失败”：
  `psp_hw_sub_calls=1` 且 `psp_hw_sub_ret=0`，以及
  `psp_hw_init_ret=0x280001` 的低字节 1，都说明这次 `_psp_hw_init` 成功了；
  若它成功，`_psp_np_fw_init` 必已在该 psp 对象上执行，状态记录应被写成 2。
  与 `pspnp_in_status14=0` 的冲突需要用新 hook 的 `pspinit_*` 直接判定：
  - `pspinit_calls=0` → init 根本未被调用（与 `_psp_hw_init` 成功矛盾，指向
    两个 hook 看到的不是同一次调用/对象或 hook 未命中）；
  - `pspinit_calls>0` 且 `pspinit_post_status14=2` → init 确实写过，之后
    `pspnp` 快照读到的 0 是对象身份/时机问题；
  - `pspinit_same_obj=0` → `_psp_np_fw_init` 的 psp 与 `g_pspstat_obj`
    （由 `_psp_hw_init`/`_psp_np_fw_load` hook 记录）不是同一个对象。

## 4. 实现说明（只读 hook）

- 新 typedef：`int (*psp_np_fw_init_fn_t)(void *psp_buf, void *entries, uint32_t count)`；
  `orig_psp_np_fw_init` 保存原函数指针；在 `routePSPRingTmr()` 中与
  `_psp_np_fw_load` 并列新增 `RouteRequest("_psp_np_fw_init", hooked_psp_np_fw_init, orig_psp_np_fw_init)`。
  RULES 2/3 检查：符号在 HWLibs 中有定义；首 5 字节 `55 48 89 e5 41`
  （push rbp; mov rsp,rbp; push r15）无 rel8/rel32 分支；此前无第二个
  `_psp_np_fw_init` RouteRequest。
- `hooked_psp_np_fw_init(psp_buf, entries, count)`：
  1. 入口先算 `same_obj = rb_pspstat_same_obj(psp_buf, g_pspstat_obj)`；
  2. 调原函数（`orig_psp_np_fw_init`），保存返回值；
  3. 当且仅当 `rbgpu_arg("-rbgpupspstat") && !rbgpu_stock()` 时（与
     `-rbgpupspstat` 同门控，默认/stock 下零发布、零读取）：
     - 用 `rb_pspstat_snap_scan(psp, RB_PSPSTAT_SNAP_SPAN, &post)` 做有界
       快照（指针不在 kalloc 区间 → refusal 1，不读；count>0x37 → refusal 3，
       不扫描；截断/越界 → refusal 4）；
     - 发布新键并写一行 `rbgpu_log("pspinit: ...")`。
  - 不调用 `psp_get_firmware_load_status`/`_psp_np_fw_load_wait_and_get_status`，
    不写 mailbox/寄存器，不写 PSP 对象任何字段。
- 新纯函数：
  - `rb_pspstat_same_obj(psp, seen)`：NULL psp 永远返回 0（RULES 19 的
    NULL/对象身份分离），非空则比较指针。
  - `rb_pspstat_init_verdict(post_count, status14)`：`status14==2 &&
    post_count<=0x37` → RAN；`status14==0 && post_count==0` → NOT_RUN；其余
    OTHER。该 helper 只解码，不宣称 PSP 接受。

### 4.1 新诊断键（仅 `-rbgpupspstat` 且非 stock 时发布）

| 键 | 含义 | 判读 |
|---|---|---|
| `pspinit_calls` | `_psp_np_fw_init` wrapper 调用次数（armed 后累计） | 0=未观察到调用；>0 表示 init 确实跑过 |
| `pspinit_refusal` | 0 OK / 1 坏 PSP 指针 / 3 count>0x37 / 4 span 越界 | 非 0 不是 PSP 结论，是读取拒绝 |
| `pspinit_arg_count` | 入参 edx（源表条目数） | 期望等于 `_ipi_psp_hw_init` 组装的 TTL 条目数；0=空列表 |
| `pspinit_same_obj` | 1=init 的 psp == `g_pspstat_obj` | 0=两个 hook 看到的对象不同（或 g_pspstat_obj 尚未设置） |
| `pspinit_ret` | wrapper 返回的原函数 int 值 | 0=init 成功；非 0 见 return 码 |
| `pspinit_post_count` | 调用后 `psp+0x34a0` | 应等于 `pspinit_arg_count`（成功时） |
| `pspinit_post_ok14` | 调用后列表是否有 id14 | 期望等于 `pspinit_arg_count>0` 时是否含 VCN0 |
| `pspinit_post_status14` | 调用后 `psp+0x106c` | **2 = init 写过状态记录**；0 = 未初始化/未写 |
| `pspinit_post_ok42` | 调用后列表是否有 id42 | 同上，VCN1 |
| `pspinit_post_status42` | 调用后 `psp+0x1b5c` | 2 = init 写过 |
| `pspinit_verdict` | 0 NOT_RUN / 1 RAN / 2 OTHER | 由 `rb_pspstat_init_verdict` 计算 |

判读组合：

| 组合 | 结论 |
|---|---|
| `pspinit_calls=0` | `_psp_np_fw_init` 未执行；若 `psp_hw_sub_ret=0` 仍成立，说明 hook 目标/对象或时序有问题，不是 PSP 结论 |
| `calls>0, arg_count>0, post_status14=2, post_count=arg_count` | init 确实执行并建立列表；结合 `post_ok14` 判 VCN 是否在其中；之后 `pspnp_in_status14=0` 只能指向采样对象不同（看 `same_obj`）或快照时机 |
| `calls>0, arg_count=0, post_count=0, post_status14=2` | init 执行但 TTL 列表为空（VCN 未注册进 TTL），VCN 未交给 PSP |
| `calls>0, same_obj=0` | init 对象与 load/hw_init 对象不同 → 解释 `pspnp_*` 全零 |
| `refusal≠0` | 读取被拒，不构成结论 |

## 5. 构建与静态验证（子代理执行，不是实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` / `git branch --show-current` | `159632f` / `wujie14-680m` |
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；0 FAIL；0 `error:`；pspstat 52 条 ok（含新 10 条） |
| break-it 1 | `rb_pspstat_same_obj` 删掉 NULL 分支 | 真 FAIL：`FAIL pspstat: NULL psp is never the same object as a zero seen pointer`（1 FAIL，0 error），恢复后通过 |
| break-it 2 | `rb_pspstat_init_verdict` 去掉 `post_count<=0x37` 条件 | 真 FAIL：`FAIL pspstat: count above capacity with status 2 is OTHER, not RAN`（1 FAIL，0 error），恢复后通过 |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功（`KEXT ./build/out/RembrandtGPU.kext`），0 error |
| 产物 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `74F859AC-639B-33C3-AABB-F7345A78B517 (x86_64)` |
| plugin 依赖 | `env -u DYLD_INSERT_LIBRARIES kmutil libraries -p build/out/RembrandtGPU.kext 2>&1 \| grep -c SystemKernelExtensions.kc` | **0** |
| plist | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |
| 未改默认表等 | `git diff --stat` | 仅 `rb_pspstat.h`、`kern_start.cpp`、`pspstat_test.c`、`modeset.m`(用户原有)、本报告(未跟踪) |

## 6. 实机/用户验证（由用户执行）

本子代理未执行任何实机步骤。用户步骤：

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspinit_[a-z0-9_]+|pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+'
# 按 §4.1 表判读
sudo tools/efi.sh bootarg remove -rbgpuvcnfw -rbgpupspstat   # 回滚后重启
```

- 期望新键为 `pspinit_*`；若 `pspinit_calls=0`，看 boot 日志中
  `HWLibs: hooked _psp_np_fw_init` / `failed to hook _psp_np_fw_init`
  判定 hook 是否安装成功。
- 同 boot 可选读 `psp_hw_init_ret`/`psp_sw_init_ret` 验证其值仍为 0x280001/0x200001
  且低字节 1（结合 `psp_hw_sub_ret=0` 判成功）。
- 对照/回归指标：`RBFBScaledActive=Yes`、`RBFBAmtFlipPitchBad=0`、
  `RBFBReadbackOk=1`；任何回退立即移除 token 重启。

未验证项：实机 `pspinit_*` 读数；`_psp_np_fw_init` hook 是否在实际 boot 命中；
`pspinit_same_obj` 是否为 1；`pspinit_post_status14` 是否为 2。

## 7. 风险与遗留

- 未闭合 1：`psp_hw_init_ret=0x280001` 已静态解释为 bool true + 高位残留，
  但实机 `pspinit_*` 读数尚未采集；vcn-p1m 的 `pspnp_in_*` 全零根因待
  `pspinit_*` 判定。
- 未闭合 2：若 init hook 命中而 `pspinit_same_obj=0`，需追 `g_pspstat_obj`
  的更新顺序（`hooked_psp_hw_init`/`hooked_psp_np_fw_load`）与对象生命周期。
- 风险：hook 仅包装原函数并读取固定 offset；有界快照已检查指针区间与
  count 上限，但不是内存安全证明；`entries` 指针不 dereference。
- 回滚路径：移除 `-rbgpupspstat`（以及可选 `-rbgpuvcnfw`）后重启；源码可
  revert 本次提交；不带 token 时 hook 分支不读/不发布。
- 需要总指挥决定：是否把 `pspinit_post_status14=2` + `pspinit_post_ok14=1` +
  `pspinit_arg_count>0` 作为“VCN 已进入 PSP 列表”的证据；Phase 1 仍需
  PSP 接受（status 0 + 条目）证据，不由本报告放开。

## 8. 子代理结论

- 是否达成阶段目标：是（完成静态调用约定/偏移复核与 0x280001/0x200001 语义
  解释；实现只读 `_psp_np_fw_init` hook、新键与守卫；hosttest/break-it/plugin
  构建/UUID/依赖检查通过；未做任何硬件访问）。
- 是否可进入下一阶段：否；需用户安装新插件并重启采集一次 `pspinit_*` 后再判定。
- 子代理签名/日期：vcn-p1n，2026-12-31
