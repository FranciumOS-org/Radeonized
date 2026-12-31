# VCN Phase 1j 只读 PSP 固件加载状态报告（vcn-p1j）

> 分支 `wujie14-680m`，任务开始确认 HEAD `18be831bbc09f28a37efc12be28d2a946b122d88`
> （`git rev-parse HEAD`），本次提交 `9076087`。本报告分为子代理静态/构建证据与用户实机步骤；
> **没有新的实机读数**，不把构建/静态结果写成硬件结果。子代理未 sudo、未安装/卸载 kext、
> 未改 boot-args、未重启、未 push、未改 main，未读 NootedRed/NootRX，未做任何硬件写入。

## 1. 任务与阶段

- 阶段：VCN Phase 1j（opt-in、默认关闭、只读的 PSP NP 固件加载状态查询；VCN id 14，
  同时读取 id 42）
- 基线提交：`18be831bbc09f28a37efc12be28d2a946b122d88`（`docs(local): vcn-p1i report and static acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p1i-report.md`、
  `docs/local/vcn-p1i-acceptance.md`、`docs/local/vcn-p1c-boot-check-report.md`、
  `docs/local/vcn-p1-report.md`、`docs/JOURNAL.md`（`psp_np_fw_load`/`2jb`/`vcn-p1i`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_pspstat.h` | 新增：PSP NP 状态字段偏移、id/指针/状态解码纯逻辑 | 否（纯函数） |
| `tools/hosttest/pspstat_test.c` | 新增：31 条 hosttest | 否 |
| `tools/hosttest/hosttest.c` | 注册 `pspstat_tests()` | 否 |
| `Makefile` | `HOSTTEST_SRCS` 加入 `pspstat_test.c` | 否 |
| `src/plugin/kern_start.cpp` | 捕获 PSP 对象；`-rbgpupspstat` 只读采样与诊断键；新增 `rbgpu_pspstat_tick()` 到刷新路径 | 否（只读 dword；无 mailbox/MMIO 写） |
| `docs/JOURNAL.md` | 追加 `vcn-p1j` 条目 | 否 |
| `docs/local/vcn-p1j-report.md` | 本报告（不提交） | 否 |

明确未做：未改 2cc stub、`-rbgpuhevc`、显示路径、默认 token 表（`rb_defaults.h`）、
`docs/local/vcn-plan.md`；未提交 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、
`tools/re/__pycache__/`、`third_party/`、`build*/`、`docs/local/`。

## 3. 只读性证据（静态，25G429 `build/re/AMDRadeonX6000HWLibs`）

### 3.1 `psp_get_firmware_load_status` 0xc2bcb84

`build/re/hwlibs.dis:83197`：

- 入口 `testq %rdi,%rdi; je ...`，PSP 指针为空返回 1（`0xc2bcb93`）；
- 非空时 `popq %rbp; jmp 0xc2c18ba`（尾跳到 `_psp_np_fw_load_wait_and_get_status`，
  `0xc2bcb8e`）。它自身不写 mailbox/寄存器。

### 3.2 `_psp_np_fw_load_wait_and_get_status` 0xc2c18ba **不是只读**

`build/re/hwlibs.dis:88833` 起：

- `cmpl $0x37,%esi; jb`（`0xc2c18ce`）：id ≥ 0x37 直接返回 1；
- 读状态记录首 dword：`psp+0xb58+0x64*(id-1)`（`0xc2c18f9..0xc2c1901`）；
  - 值为 4 时写日志并返回 4（`0xc2c1901..0xc2c192e`）；
- 若 `psp+0x28` 的 bit 0 置位且 status != 0（`0xc2c1941..0xc2c1949`）：
  - 以 `rsi = psp+0x2b28+id*4` 为完成槽、`rdx = &状态记录` 调
    `_psp_cmd_km_completion_wait` 0xc2c058d（`0xc2c195f`）；
  - 该 helper 调 `_psp_cmd_km_fence_wait` 0xc2c0170（等待共享内存）、
    `_psp_cmd_km_resp_check` 0xc2c021b、`_psp_cmd_km_release_buf` 0xc2bfd06；
  - `resp_check` 把响应状态写回 `%rdx` 指向的状态记录（`0xc2c02bb`、
    `0xc2c02f5..0xc2c032b`）；
  - `release_buf` 清 `psp+0x770+0x38*slot = 0` 并把请求槽写为 `-1`
    （`0xc2bfd1b`、`0xc2bfd26`）；
- 成功分支也写调用者输出：`movb $1,0x4(%r14)`、`movq 0x8(%r12),%rax; movq %rax,0x8(%r14)`
  （`0xc2c19a7..0xc2c19b1`）。

**结论：** 这两个函数没有 PSP C2PMSG/mailbox 写、没有 MMIO 寄存器写；但等待分支会修改
PSP 对象内的状态记录、请求槽/缓冲簿记以及调用者输出结构，**不是严格只读**，不满足任务
“若会写 mailbox/寄存器则改为纯字段读取”的保守条件（这里虽非 mailbox/寄存器，仍会写
PSP 共享状态）。因此**不调用**它们；改为直接读取原始字段（§3.3）。调用它们还有一个
风险：等待分支可能阻塞（`_psp_cos_wait_for`），而本任务要求只读、快速、无副作用。

### 3.3 采用的纯字段读取（只读 dword）

- 每 ID 状态记录：`psp+0xb58+0x64*(id-1)`（id 14 → psp+0x106c；id 42 → psp+0x1b5c）；
- 每 ID 完成槽：`psp+0x2b28+id*4`（id 14 → psp+0x2b60；id 42 → psp+0x2bd0）；
- NP 固件列表：count `psp+0x34a0`，条目 `psp+0x2c08` 步长 0x28；条目字段
  id +0x04、buffer 指针 +0x10（qword）、size +0x18（p1i，`psp_np_fw_load` 0xc2c14e7/
  0xc2c15d9/0xc2c15d5，`psp_np_fw_init` 复制在 0xc2c0ad6）；
- `psp+0x28` 的 bit 0 只读取并发布为 `pspstat_waitflag`；
- 无 `_psp_cmd_km_completion_wait`、无 `_psp_cmd_km_submit`、无 C2PMSG/mailbox、
  无 MMIO 读写。

## 4. PSP 对象来源与符号证据

- 现有 hook `hooked_psp_np_fw_load`（`src/plugin/kern_start.cpp:1584`）由
  `routePSPRingTmr()` 在 `processHWLibs()` 中为 `_psp_np_fw_load` 安装，原始函数调用参数
  `rdi = psp` 就是 `psp_np_fw_load` 遍历的 PSP 对象（同一对象由 `_psp_hw_init`
  0xc2bbfe2 传入；p1i 已确认 `psp_np_fw_load` 在 `psp+0x34a0`/`psp+0x2c08` 上工作）。
- `hooked_psp_hw_init`（`src/plugin/kern_start.cpp:1385`）同样接收 `psp_buf`；两处都将
  非空指针存入 `g_pspstat_obj`（`src/plugin/kern_start.cpp:1381`）。
- `hooked_psp_np_fw_load` 在原函数返回后递增 `g_pspstat_load_seen` 并记录
  `mach_absolute_time()`（`src/plugin/kern_start.cpp:1595-1596`）；这给“PSP fw load
  完成之后”的采样门限和 `pspstat_calls`。
- 不使用 `solveSymbol` 调用任何 PSP 函数，因此没有函数参数/返回约定需要声明；仅直接
  读取捕获到的 PSP 对象指针。指针在读前用 `rb_pspstat_ptr_ok()`（kalloc 下限
  `0xffffff8000000000`，RULES 19，且小于上界 `0xfffffffffff00000`）校验，失败发布
  `pspstat_refusal=1`，不解引用。
- **未直接证明的边界：** 代码只能证明“该 hook 收到的非空内核堆指针被保存”。首次采样
  还要求 `rbgpu_hwlibs_patched()` 为真且观察到至少一次 `_psp_np_fw_load` 返回；之后才
  在刷新线程读少量固定偏移。若对象生命周期异常，仍有理论风险；静态链路与既有 PSP
  hook 显示该对象在 GPU 生命周期内有效。

## 5. 实现说明

### 5.1 纯逻辑 `src/common/rb_pspstat.h`

- 常量：`RB_PSPSTAT_FW_ID_VCN0 14`、`RB_PSPSTAT_FW_ID_VCN1 42`、
  `RB_PSPSTAT_FW_ID_MAX 0x36`、列表容量 `0x37`；上述全部偏移。
- `rb_pspstat_rec_off(id,&off)` / `rb_pspstat_slot_off(id,&off)`：id 必须在 1..0x36，
  输出指针可为空，拒绝时不写输出。
- `rb_pspstat_ptr_ok(psp)`：kalloc 区间校验。
- `rb_pspstat_apple_ret(status)`：不调用 Apple 函数的“API 等价返回值”：
  status 0→0，status 4→4，其余非 0→2（对应 `_psp_np_fw_load_wait_and_get_status`
  的非等待分支；若有等待分支，Apple 可能返回不同结果，本代码不执行它）。
- `rb_pspstat_verdict(status, entry_ok)`：0 none、1 loaded（仅 status==0 且列表有该
  ID 条目）、2 pending（status 2 且有条目）、3 failed（status 4 且有条目）、
  4 no-entry（列表无该 ID）、5 other。`loaded` 不会在缺少列表条目时置 1。

### 5.2 插件采样

- `-rbgpupspstat`：opt-in，默认关闭；`g_pspstat_on = rbgpu_arg("-rbgpupspstat") && !rbgpu_stock()`；
  未加入 `rb_defaults.h`。现有 `-rbgpupsphw`、`-rbgpupspdmcub` 与新 token 均不是完整
  token 的前缀（共同前缀 `-rbgpupsp` 后字符不同；boot-arg 完整 token 精确匹配）。
- `rbgpu_pspstat_tick()` 由 `rbgpu_dmub_refresh()`（peer 刷新线程）调用，紧跟
  `rbgpu_vcnstat_tick()`。门限：`rbgpu_hwlibs_patched()` 且 `g_pspstat_obj != 0` 且
  `g_pspstat_load_seen > 0`，并要求加载返回后至少 1000 ms；之后每 2000 ms 采样。
  未 armed 时只做一次初始化并返回，不读任何 PSP 字段。
- 采样步骤：
  1. 校验 PSP 指针（拒绝码 1）；
  2. 读 `psp+0x28` 与 `psp+0x34a0`；count > 0x37 拒绝（拒绝码 3，不遍历）；
  3. 对 id 14 和 42 读状态记录、完成槽，扫描列表找 ID，读 entry size 与指针；
  4. 发布诊断键与日志；变化时记录一行日志。不调用 Apple 状态函数，不写任何寄存器/
     mailbox。
- 日志：`pspstat: -rbgpupspstat ARMED/off`、拒绝日志、首样/变化样一行。

### 5.3 诊断键与判读

| 键 | 含义 | 判读 |
|---|---|---|
| `pspstat_on` | 0/1 | 1=armed；0=未设置 token 或 stock |
| `pspstat_refusal` | 0 OK / 1 坏 PSP 指针 / 3 count 超 0x37 | 非 0 不是 PSP 结论，是读取拒绝 |
| `pspstat_wait` | 1=尚未满足采样门限 | 1 时其他值未采样 |
| `pspstat_id` | 主 ID（14） | VCN0 |
| `pspstat_status` | `psp+0xb58+0x64*13` 原始 dword | 0=完成响应接受；2=已初始化/已提交；4=能力/不支持路径 |
| `pspstat_slot` | `psp+0x2b28+14*4` 原始 dword | 提交请求索引；-1=已释放/未提交 |
| `pspstat_loaded` | 1 iff status==0 且 `entry_ok=1` | **只有该键=1 才支持“PSP 报告已加载 VCN0”** |
| `pspstat_ret` | 本地计算的 API 等价返回值（0/4/2） | 不是实际调用返回值；仅按状态字段解码 |
| `pspstat_verdict` | 0 none / 1 loaded / 2 pending / 3 failed / 4 no-entry / 5 other | 见上 |
| `pspstat_calls` | 观察到的 `_psp_np_fw_load` 返回次数 | 0 表示 hook 没看到加载，不能下结论 |
| `pspstat_samples` | 成功采样次数 | 0=还未采样 |
| `pspstat_entry_ok` | 列表找到 id 14 | 0 表示 VCN0 条目不在 PSP 列表（若 calls>0，值得追查注入/SW init） |
| `pspstat_entry_size` | 列表条目 +0x18 | 期望注入镜像大小 574800（0x8c550） |
| `pspstat_entry_ptr` | 列表条目 buffer 指针；默认只发布 0/1（`-rbgpudbgptr` 才原值） | 1=非空 |
| `pspstat_waitflag` | `psp+0x28 & 1` | 1 表示 Apple 状态函数的等待分支会启用（本代码不调用它） |
| `pspstat_count` | `psp+0x34a0` 列表计数 | 正常 ≤ 0x37 |
| `pspstat_obj` | PSP 对象指针；默认只发布 0/1 | 1=非空 |
| `pspstat_vcn1_*` | id 42 的 `status/slot/loaded/ret/verdict/entry_ok/entry_size/entry_ptr` | 同上；VCN1 条目是否存在取决于实例数 |

**判读表（用户实机填写；不是当前结果）：**

| 读数组合 | 解释 | 是否证明 PSP 接受 VCN |
|---|---|---|
| `pspstat_refusal=0, wait=0, calls>=1, entry_ok=1, status=0, loaded=1` | 列表含 VCN，状态记录为 0 | 是（本探针范围内最强证据） |
| `entry_ok=1, status=2, loaded=0` | 条目存在、状态仍为已提交/初始化 | 否；需进一步只读手段（Apple 等待路径会写状态，未采用） |
| `entry_ok=1, status=4, loaded=0` | Apple 能力/不支持路径 | 否；PSP 侧拒绝/不支持 |
| `calls>=1, entry_ok=0` | 列表没有 VCN 条目 | 否；说明注入/SW init 未注册进 PSP 列表 |
| `calls=0` | 没观察到 `_psp_np_fw_load` 返回 | 否；不能下结论 |
| `refusal=1` 或 `3` | 指针/计数校验失败 | 否；不是 PSP 结论 |
| `pspstat_vcn1_*` 视实例数而定 | 若 `entry_ok=1` 同 id 14 判读 | 同 id 14 |

## 6. 构建与静态验证（子代理执行，不是实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；新增 31 条 `ok pspstat`，无 `^FAIL` / `error:` |
| break-it 1 | `rb_pspstat_rec_off` 上界放宽为允许 0x37 | 真实 `FAIL pspstat: record id 0 and 0x37 refused`，恢复后通过 |
| break-it 2 | `rb_pspstat_slot_off` id 下界改成 `id < 0`（允许 0） | 真实 `FAIL pspstat: slot id 0 and 0x37 refused`，恢复后通过 |
| break-it 3 | `rb_pspstat_ptr_ok` 去掉 kalloc 下限 | 真实 `FAIL pspstat: NULL PSP pointer refused` + `kext-symbol-floor pointer refused (RULES 19)`，恢复后通过 |
| break-it 4 | `rb_pspstat_ptr_ok` 上界改为 `<=` | 真实 `FAIL pspstat: ceiling pointer refused`，恢复后通过 |
| break-it 5 | `rb_pspstat_apple_ret` 的 status 4 分支改为返回 2 | 真实 `FAIL pspstat: status 4 -> API-equivalent ret 4`，恢复后通过 |
| break-it 6 | `rb_pspstat_verdict` 去掉 `entry_ok` 门限 | 真实 `FAIL pspstat: status 0 without a VCN list entry is NO_ENTRY, never LOADED`，恢复后通过 |
| break-it 7 | `rb_pspstat_verdict` 缺失条目优先级被禁用 | 真实 `FAIL pspstat: status 0 without a VCN list entry is NO_ENTRY, never LOADED` + `missing entry wins over status 4`，恢复后通过 |
| break-it 8 | `rb_pspstat_verdict` 的 status 2 → PENDING 分支被禁用 | 真实 `FAIL pspstat: status 2 with entry is PENDING`，恢复后通过 |
| break-it 9 | `rb_pspstat_rec_off` 先写输出后检查 id（拒绝时不再保持输出） | 真实 `FAIL pspstat: refused record offset leaves output untouched`，恢复后通过 |
| 检查 `-Werror` 陷阱 | 每次 break-it 输出同时 grep `error:` 与 `^FAIL` | 每项 break 都出现真实 FAIL；没有已有二进制零 FAIL 假通过；恢复后 `hosttest: all passed` |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功（`KEXT ./build/out/RembrandtGPU.kext`） |
| 产物 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `2CA302B6-EC41-3189-911F-A358AA5891E0 (x86_64)`；SHA-256 `ef4b28183b9fc10669c4db9ad583a8a2c6882ff80aadfc9a6aa9ae7bd4feeba3` |
| plugin 依赖 | `kmutil libraries -p build/out/RembrandtGPU.kext 2>&1 \| grep -c SystemKernelExtensions.kc` | **0** |
| plist | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |
| token 唯一性 | grep `-rbgpupsp*` 全仓库 | 仅有 `-rbgpupsphw`、`-rbgpupspdmcub`、新增 `-rbgpupspstat`；互不为完整 token 前缀；`rb_defaults.h` 未包含 |
| 默认表/越界 | 未改 `rb_defaults.h`、2cc、`-rbgpuhevc`、显示路径 | 确认未改 |

## 7. 实机/用户验证（由用户执行，子代理未执行）

> 当前没有任何实机读数；以下是下一 boot 的步骤和判读。须使用本次构建的插件 UUID
> `2CA302B6-EC41-3189-911F-A358AA5891E0`。保留 `-rbgpuvcnfw` 才能测试注入后的状态；
> `-rbgpuvcnstat` **不是本探针的前提**（它只读 VCN MMIO，可保留用于对照，也可不设置）。

### 7.1 构建/安装与武装（用户在自己的工作树执行）

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU
kmutil libraries -p build/out/RembrandtGPU.kext | grep -c SystemKernelExtensions.kc   # 期望 0
grep -c IOGraphicsFamily src/plugin/Info.plist                                       # 期望 0
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpupspstat
# 可保留 -rbgpuvcnfw（必须，用于注入 ativvaxy_vcn3_1.dat）；-rbgpuvcnstat 可选
# 重启
```

### 7.2 重启后只读采集（无需 sudo）

```sh
# 0. 先确认同一 armed boot 与 token
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpupspstat'
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
nvram rbgpu-boot; nvram rbgpu-safe

# 1. 已加载插件 UUID
kmutil showloaded | grep -i 'com.rembrandtgpu'

# 2. 新诊断键
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"pspstat_[a-z0-9_]+" = [0-9]+' | sort -u
```

- 若 `pspstat_wait=1`，稍等后重读（刷新线程先等 HWLibs patched + `_psp_np_fw_load`
  返回 + 1 s settle）；反复读到 `pspstat_samples>0` 为准。
- 显示合同仍按既有读数核对（`RBFBScaledActive` / `RBFBAmtrFlipPitchBad` /
  `RBFBReadbackOk`），任何回退立即回滚。

### 7.3 回滚

```sh
sudo tools/efi.sh bootarg remove -rbgpupspstat
# 保留或移除 -rbgpuvcnfw 视需要；然后重启
```

插件代码未改默认行为；token 移除后不读 PSP 字段。EFI 配置损坏则 `sudo tools/efi.sh
restore`。

## 8. 风险与遗留

- **未闭合 1：** 无实机读数；“PSP 是否接受 VCN0 固件”仍未证。`pspstat_loaded=1`
  才是本探针的正面结论；`status=2` 不能当成 loaded（Apple 的 `status=0` 只有在完成
  响应被回收后才出现，而回收路径会写 PSP 状态，本任务不调用）。
- **未闭合 2：** `pspstat_entry_ptr` / `pspstat_obj` 默认只发布 0/1（指针脱敏）；
  需要原值才加 `-rbgpudbgptr`。
- **未闭合 3：** 采样依赖 peer 刷新线程。若该线程未启动，诊断键可能保持种子值
  （`pspstat_wait=1`、`samples=0`）。
- **未闭合 4：** 静态反汇编只覆盖 25G429 提取物；其他 macOS 版本未验证。
- **风险：** 读取 PSP 对象字段假定 hook 观察到的指针在采样时仍有效；已用 kalloc
  区间和 `entry` count 上限做防护，但不构成内存安全证明。
- **回滚路径：** `bootarg remove -rbgpupspstat` + 重启；无源码级默认变化。
- **需要总指挥决定：** 是否把 `pspstat_loaded=1` 作为 Phase 1 验收的 PSP 接受证据；
  是否进一步引入一个受控的只读“完成响应旁路”来区分 status=2 的 pending 与未响应
  （会触及 PSP 共享状态，需另立任务与用户批准）。

## 9. 子代理结论

- 是否达成阶段目标：是（确认 Apple 状态函数非纯只读；实现只读字段探针、纯逻辑与
  31 条 hosttest；9 项 break-it 全部真实失败并恢复；plugin 构建/UUID/依赖检查通过）。
- 是否可进入下一阶段：静态/构建部分可交付用户实机；硬件/PSP 接受结论待用户 boot
  后读取 `pspstat_loaded` 等键，阶段门不因本报告放开。
- 子代理签名/日期：vcn-p1j，2026-12-31
