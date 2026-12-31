# VCN Phase 1p 报告：按实际加载的 X6800HWLibs 修正 PSP 偏移并准备实机重测（vcn-p1p）

> 分支 `wujie14-680m`，基线 HEAD `e289e948be2356488678474fa78d299b77140ff8`
> （`git rev-parse HEAD` 确认），本次提交 `381fcfb`。本报告区分子代理静态/构建结果与用户实机读数；
> **本次没有新的实机读数**。子代理未 sudo、未安装/卸载 kext、未改 boot-args、
> 未重启、未 push、未改 main、未读 NootedRed/NootRX、未写 mailbox/寄存器、
> 未调用会写状态的 Apple 函数。只提交源码/测试/Makefile/JOURNAL；本报告与
> `docs/local`、`third_party/`、`build*/`、`tools/modeset.m`、`.vscode/`、
> `tools/__pycache__/`、`tools/re/__pycache__/` 均不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 1p（按 vcn-p1o 根因，把 `rb_pspstat.h` 的 PSP 对象偏移从
  未加载的 X6000HWLibs 改为本机实际加载的 X6800HWLibs；重建并准备实机重测）。
- 基线提交：`e289e948be2356488678474fa78d299b77140ff8`（`docs(local): vcn-p1o root-cause report and acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-p1o-boot-check-report.md`、
  `docs/local/vcn-p1o-acceptance.md`、`docs/local/vcn-p1j-report.md`、
  `docs/local/vcn-p1l-report.md`、`docs/local/vcn-p1n-report.md`、
  `docs/JOURNAL.md`（tag `vcn-p1j`…`vcn-p1o`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_pspstat.h` | 常量改为 X6800 布局；新增 `RB_PSPSTAT_INIT_FLAGS_OFF 0x3454`；`RB_PSPSTAT_SNAP_SPAN` 重算为 0x3454；顶部注释改为 X6800 符号/指令证据 | 否（纯逻辑/常量） |
| `tools/hosttest/pspstat_test.c` | 断言新偏移（id14 0x101c、id42 0x1b0c、count 0x3450、list 0x2bb8、slot 0x2ad8、flags 0x3454）；新增 X6800 post-init 模拟对象与旧偏移对照用例 | 否 |
| `src/plugin/kern_start.cpp` | 采样器发布 3 个旧偏移对照键：`pspstat_old_count`(0x34a0)、`pspstat_old_status14`(0x106c)、`pspstat_old_status42`(0x1b5c)；tick 种子值 0xffffffff | 否（只读 dword） |
| `docs/JOURNAL.md` | 追加 `vcn-p1p` 条目 | 否 |
| `docs/local/vcn-p1p-report.md` | 本报告（不提交） | 否 |

未改 Makefile（`pspstat_test.c` 已在 `HOSTTEST_SRCS`）、未改 2cc、`-rbgpuhevc`、
显示路径、默认 token 表（`rb_defaults.h`）。未提交 `tools/modeset.m`（用户原有改动）。

## 3. 偏移变更表（X6000 → X6800）

证据来源：vcn-p1o 报告 §4.2；本机临时目录只读解压的
`AMDRadeonX6800HWLibs`（UUID `C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1`）复核符号：
`_psp_get_firmware_load_status 0x125a1cfa`、`_psp_np_fw_init 0x125a5c0c`、
`_psp_np_fw_load 0x125a6578`、`_psp_np_fw_load_wait_and_get_status 0x125a6a2e`。

| 常量 | 旧值（X6000，未加载） | 新值（X6800，实际加载） | 差值 |
|---|---:|---:|---:|
| `RB_PSPSTAT_COUNT_OFF` | 0x34a0 | **0x3450** | −0x50 |
| `RB_PSPSTAT_INIT_FLAGS_OFF`（新增） | 0x34a4 | **0x3454** | −0x50 |
| `RB_PSPSTAT_REC_BASE` | 0xb58 | **0xb08** | −0x50 |
| `RB_PSPSTAT_SLOT_BASE` | 0x2b28 | **0x2ad8** | −0x50 |
| `RB_PSPSTAT_LIST_BASE` | 0x2c08 | **0x2bb8** | −0x50 |
| `RB_PSPSTAT_SNAP_SPAN` | 0x34a4 | **0x3454** | −0x50 |
| id14 状态记录（派生） | 0x106c | **0x101c** | −0x50 |
| id42 状态记录（派生） | 0x1b5c | **0x1b0c** | −0x50 |
| id14 请求槽（派生） | 0x2b60 | **0x2b10** | −0x50 |
| id42 请求槽（派生） | 0x2bd0 | **0x2b80** | −0x50 |
| `RB_PSPSTAT_PSP_FLAGS_OFF` | 0x28 | 0x28 | 0（未变） |

X6800 指令证据（vcn-p1o §4.2，来自 `_psp_np_fw_init` 0x125a5c0c）：
`125a5c27 leaq 0x2088(%rbx),%rsi`（清零起点 0x2088）；
`125a5c38 movl %r14d,0x3450(%rbx)`（count）；
`125a5c4a leaq 0x2bb8(%rbx),%rdi`（列表）；
`125a5ce1 movl $0xb08,%edx` / `125a5ce8 movl $0x2,(%rbx,%rdx)` /
`addq $0x64,%rdx` / `cmpq $0x37,%rsi`（0x37 条状态记录写 2）；
`125a5cf8 movl %edi,0x3454(%rbx,%rsi,4)`（每项 flags）；
`_psp_np_fw_load` `125a65f7 cmpl $0x0,0x3450(%rbx)`；
`_psp_np_fw_load_wait_and_get_status` `125a6a75 movl 0xb08(%rbx,%rcx),%eax`；
请求槽 `125a6c16 leaq 0x2ad8(%rbx,%r13,4),%r13`；唯一 init 调用点
`125a153d callq 0x125a5c0c <_psp_np_fw_init>`。

`RB_PSPSTAT_SNAP_SPAN = COUNT_OFF + 4 = 0x3454`；内联列表最末项
`0x2bb8 + 0x36*0x28 + 0x18 + 4 = 0x3444 <= 0x3454`，覆盖安全。

## 4. 旧偏移对照键（可选增强，已实现）

`-rbgpupspstat` 武装时，周期采样器在读取新偏移的同时发布：

| 键 | 读取位置 | 预期 |
|---|---|---|
| `pspstat_old_count` | `psp+0x34a0`（X6000 count） | `0`（与 `pspstat_count=16` 对照） |
| `pspstat_old_status14` | `psp+0x106c`（X6000 id14 状态） | `0`（与 `pspstat_status=2` 对照） |
| `pspstat_old_status42` | `psp+0x1b5c`（X6000 id42 状态） | `0`（与 `pspstat_vcn1_status=2` 对照） |

未采样前种子值为 `0xffffffff`；`pspstat_refusal` 非 0 时这些读数不构成结论。
只做只读 dword 读取；无 mailbox/寄存器写入。

## 5. 构建与静态验证（子代理执行，不是实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse HEAD` / `git branch --show-current` | `e289e948be2356488678474fa78d299b77140ff8` / `wujie14-680m` |
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；`ok pspstat` 56 条；0 `^FAIL`；0 `error:` |
| break-it（恢复旧值） | 临时把 `COUNT_OFF/REC_BASE/LIST_BASE/SLOT_BASE/INIT_FLAGS_OFF` 改回 X6000 值后重跑 hosttest | 真实 **11 条 FAIL**（偏移断言、派生与 X6800 post-init 用例），`error:` 计数 0，退出码 2；恢复 X6800 值后 `hosttest: all passed` |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功（`KEXT ./build/out/RembrandtGPU.kext`），0 error |
| 产物 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `466C88CF-157F-31F3-B6A9-37C8BBE0E239 (x86_64)` |
| plugin 依赖 | `env -u DYLD_INSERT_LIBRARIES kmutil libraries -p build/out/RembrandtGPU.kext 2>&1 \| grep -c SystemKernelExtensions.kc` | **0** |
| plist | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |
| 未改默认表/路径 | `git status --short` | 仅 `src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/pspstat_test.c` 及用户原有 `tools/modeset.m`/缓存目录；报告未跟踪 |

## 6. 实机/用户验证步骤（由用户执行，子代理未执行）

> 使用本次构建的插件 UUID `466C88CF-157F-31F3-B6A9-37C8BBE0E239`。
> 保留 `-rbgpuvcnfw`（VCN 注入前提），`-rbgpupspstat` 为本次 PSP 探针开关。

### 6.1 安装与武装

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启
```

### 6.2 重启后只读采集（无需 sudo）

```sh
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpupspstat'
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
nvram rbgpu-boot; nvram rbgpu-safe
kmutil showloaded | grep -i 'com.rembrandtgpu'
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspinit_[a-z0-9_]+|pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+'
```

若 `pspstat_wait=1`，稍等后重读（刷新线程先等 HWLibs patched +
`_psp_np_fw_load` 返回 + 1 s settle）；反复读到 `pspstat_samples>0` 为准。

### 6.3 判读表（期望，不是当前读数）

| 键 | 期望值 | 判读 |
|---|---|---|
| `pspinit_arg_count` | 16 | TTL 条目数（与 p1n 一致） |
| `pspinit_ret` | 0 | 原函数成功 |
| `pspinit_same_obj` | 1 | init 与 load 对象相同 |
| `pspinit_post_count` | **16** | 新偏移 count 读到 init 写入值 |
| `pspinit_post_status14` | **2** | init 无条件写状态 2 |
| `pspinit_post_status42` | 2 | 同上（VCN1） |
| `pspinit_post_ok14` / `ok42` | 1 / 1（按实例） | 列表含 VCN0/VCN1 |
| `pspinit_verdict` | **1** | `rb_pspstat_init_verdict` = RAN |
| `pspnp_in_count` | **16** | load 入口列表非空 |
| `pspnp_in_ok14` | **1** | 入口列表含 VCN0 |
| `pspnp_in_size14` | **574800** | 注入镜像大小（0x8c550） |
| `pspnp_in_status14` | 2 | load 前处于 init 初态 |
| `pspnp_out_status14` | 0（同步提交成功）或 2/4 | 0 = PSP 接受，2 = 非 0 返回/仍待，4 = 不支持 |
| `pspstat_count` | 16 | 周期采样器新偏移 count |
| `pspstat_status` | 0 或 2 | 0 = 完成响应成功，2 = 已提交/未回收 |
| `pspstat_entry_ok` | 1 | 列表含 id14 |
| `pspstat_verdict` | 可能 **1/2/3** | 1 LOADED / 2 PENDING / 3 FAILED（不再因错偏移固定为 4） |
| `pspstat_old_count` | **0** | 旧偏移对照（证明旧读数来自错位置） |
| `pspstat_old_status14` | **0** | 旧偏移对照 |
| `pspstat_old_status42` | **0** | 旧偏移对照 |
| `RBFBScaledActive` / `RBFBAmtFlipPitchBad` / `RBFBReadbackOk` | Yes / 0 / 1 | 显示合同保持（既有读数） |

解释：
- 若 `pspinit_post_count=16`、`post_status14=2`、`pspinit_verdict=1` 而旧键为 0，
  则 vcn-p1o 的根因得到实机确认；p1k/p1m/p1n 基于 X6000 偏移的“空列表/未 init”
  结论继续撤回。
- `pspstat_verdict=1` 才是“PSP 报告已加载 VCN0”的正面证据；`verdict=2`
  表示列表有条目但状态仍为已提交（2），`verdict=3` 表示状态 4（不支持/失败）。
  若 `pspnp_out_status14=0` 且 `pspstat_status=0`，则是 PSP 已接受的最强证据。
- 任何显示合同回退（`RBFBScaledActive` 非 Yes、`RBFBAmtFlipPitchBad` 非 0、
  `RBFBReadbackOk` 非 1）立即回滚。

### 6.4 回滚

```sh
sudo tools/efi.sh bootarg remove -rbgpuvcnfw -rbgpupspstat
# 重启
```

插件未改默认行为；移除 token 后不读 PSP 字段。EFI 配置损坏可
`sudo tools/efi.sh restore`。

## 7. 风险与未闭合问题

- **未闭合 1：** 本次无实机读数；“PSP 是否接受 VCN”仍 UNKNOWN，需用户按
  §6 安装/重启采集 `pspinit_*`/`pspnp_*`/`pspstat_*`。
- **未闭合 2：** vcn-p1i 及更早基于 X6000HWLibs 的静态结论（VCN 引擎结构、
  TTL 等）尚未逐条按 X6800 复核；至少“偏移整体 −0x50”已由 p1o 指出，需按
  X6800 重做相关静态推导（含重新生成 `build/re/hwlibs.dis`）。
- **未闭合 3：** `pspstat_old_*` 是周期采样器在看到 `_psp_np_fw_load` 后 1 s
  采样的值；若在真实对象上旧偏移位置恰好有非 0 残留，需结合实际 `psp+0x34a0`
  等字段解释，不能单凭非 0 断言新偏移错误（新偏移由 hosttest 与实机 `pspinit_*`
  同步验证）。
- **风险：** 读取仍假定 hook 捕获的 PSP 对象在采样时有效；已保留 kalloc 区间
  与 count 上限守卫，但不是内存安全证明。
- **回滚路径：** 移除 `-rbgpupspstat` / `-rbgpuvcnfw` 后重启；源码改动可 revert
  本次提交。

## 8. 子代理结论

- 是否达成阶段目标：是（按 X6800 修正全部 PSP 常量、重建 hosttest/plugin、
  完成旧值 break-it、记录 UUID 与依赖检查，并给出用户实机步骤与判读表）。
- 是否可进入下一阶段：静态/构建部分可交付；硬件与 PSP 接受结论待用户安装
  UUID `466C88CF-157F-31F3-B6A9-37C8BBE0E239` 并重启采集一次 `pspinit_*`/
  `pspnp_*`/`pspstat_*`。
- 子代理签名/日期：vcn-p1p，2026-12-31
