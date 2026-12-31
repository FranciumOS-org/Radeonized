# VCN Phase 2a 静态复核报告：按本机实际加载的 `AMDRadeonX6800HWLibs` 重核 X6000 旧结论（vcn-p2a）

> 分支 `wujie14-680m`，基线 HEAD `563d75a`（`git rev-parse --short HEAD` 确认；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`__pycache__`，未纳入提交）。
> 本报告为**纯静态复核**（另含对已有 25G429 提取物的重生成与只读反汇编）。**未改 `src/`、`tools/`、`Makefile`**；未 sudo、未安装/卸载 kext、未改 boot-args、未重启、未 push、未改 main、未读 NootedRed/NootRX；未做任何硬件寄存器读写；无新的用户实机读数。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2a` 条目。本报告与 `build/` 产物不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2a（X6800 静态复核；Phase 2/3 只读/opt-in 设计建议）
- 基线提交：`563d75a`（`docs(local): vcn-p1q report and Phase 1 final acceptance`）
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p0-acceptance.md`、`docs/local/vcn-p1i-report.md`、`docs/local/vcn-p1o-boot-check-report.md`、`docs/local/vcn-p1q-boot-check-report.md`、`docs/local/vcn-p1-final-acceptance.md`、`docs/JOURNAL.md`（tag `vcn-p1h`…`vcn-p1q`）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2a-x6800-recheck-report.md` | 新建本报告（不提交） | 否（只读静态） |
| `docs/JOURNAL.md` | 追加 `vcn-p2a` 条目（仅提交该文件） | 否 |
| `build/re/AMDRadeonX6800HWLibs` | 由 `kc_extract.py` 重生成/覆盖的只读提取物（不提交） | 否 |
| `build/re/hwlibs-x6800.dis`、`.provenance` | X6800 反汇编与来源 UUID 记录（不提交） | 否 |

明确未做：未改源码/测试/Makefile、默认行为、2cc stub、`-rbgpuhevc`、显示路径；未删除 X6000 旧提取物；未提交用户文件与 `docs/local` 报告；未做硬件访问。

## 3. 实现说明（静态复核）

### 3.1 重生成来源与命令

- 实际加载项（`kmutil showloaded | grep AMDRadeon`，本机，只读）：
  `com.apple.kext.AMDRadeonX6800HWLibs` UUID **C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1**；
  `com.apple.kext.AMDRadeonX6000` UUID **B2AB1641-ED43-300D-82EC-4C412643CD9F**（主 kext，内存地址段 0xffffff7f8caab000，大小 0x156188）。
- 提取命令（只读 KC，写入 build/）：
  `python3 tools/re/kc_extract.py /System/Library/KernelCollections/SystemKernelExtensions.kc com.apple.kext.AMDRadeonX6800HWLibs build/re/AMDRadeonX6800HWLibs`
  → `19299176 bytes`；`dwarfdump --uuid` = **C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1**，与运行项一致。
- 反汇编命令：
  `/usr/bin/objdump -d --no-show-raw-insn build/re/AMDRadeonX6800HWLibs > build/re/hwlibs-x6800.dis`
  → 609,311 行；首行 `build/re/AMDRadeonX6800HWLibs: file format mach-o 64-bit x86-64`。
  来源标注写入 `build/re/hwlibs-x6800.dis.provenance`（bundle/uuid）。
- 旧提取物保留：`build/re/AMDRadeonX6000HWLibs` 仍是 UUID `F8070234-57B0-3107-AC79-F3AA1C816072`（**非加载项，保留作对照，不再作为 X6800 结论依据**）；`build/re/hwlibs.dis` 仍为旧 X6000 反汇编，未覆盖。
- 主 kext 核对：`build/re/AMDRadeonX6000` UUID `B2AB1641-ED43-300D-82EC-4C412643CD9F` 与加载项一致，因此 p1h 中来自主 kext 的地址无需因 HWLibs 问题重算。

### 3.2 逐项复核（X6800 地址与行为）

#### A. 固件目录链（vcn-p1 的 hook 依赖，均位于 X6800 HWLibs 内）

| 符号 | X6000 旧地址 | X6800 地址（本次） | 结论 |
|---|---|---|---|
| `AMDFirmwareDirectory::getFirmware` | `0xc31cab0` | `0x125b3260` | 仍成立（行为同：type>8 拒绝 `125b326e cmpl $8,%esi; jg`，遍历目录按名称返回） |
| `AmdTtlServices::getFirmware` | `0xc31efb0` | `0x125b5760` | 仍成立；调用目录 getFirmware 于 `125b57a3` |
| `AmdTtlServices::cosReadFirmware` | `0xc320440` | `0x125b6bf0` | 仍成立；调用 `getFirmware` 于 `125b6c35` |
| `AMDFirmware::createFirmware`（4 参数） | `0xc31cba0` | `0x125b3350` | 仍成立；分配 0x20 并写 name/size/header/data/0x18=0 |
| `AMDFirmware::createFirmware`（5 参数） | `0xc31cbf0` | `0x125b33a0` | 存在，另一重载 |

- `cosReadFirmware` 的注册仍在 `AmdTtlServices::initializeCos`（`0x125b7360`）的 `0x125b7449` 写入对象 `+0xf0`；`internal_cos_read_fw` 仍经 `call *0xa0(%rcx)` 间接调用（`0x12574777`）。因此 vcn-p1 的 `-rbgpuvcnfw` hook（按符号名路由）语义不变，地址换为 X6800 即可。
- 额外差异：`AmdTtlServices::getFirmware` 读取的目录指针/设备类型字段由 X6000 的 `+0x970/+0x968` 变为 X6800 的 `+0x958/+0x950`（−0x18；`125b5789/125b5799`）。p1 的 hook 不依赖这两个字段。

#### B. PSP 对象函数（p1q 结论复核）

| 符号 | X6000 旧地址 | X6800 地址 | 复核结论 |
|---|---|---|---|
| `_psp_np_fw_init` | `0xc2c0a98` | `0x125a5c0c` | 与 p1o/p1q 一致 |
| `_psp_np_fw_load` | `0xc2c1404` | `0x125a6578` | 与 p1q 一致 |
| `_psp_np_fw_load_wait_and_get_status` | `0xc2c18ba` | `0x125a6a2e` | 与 p1q 一致 |
| `_psp_hw_init` | `0xc2bbfe2` | `0x125a1158` | 与 p1q 一致 |
| `_psp_get_firmware_load_status` | `0xc2bcb84` | `0x125a1cfa` | 先判空后尾跳 `0x125a6a2e` |
| `_psp_np_fw_load_capability_check` | `0xc2c0bca` | `0x125a5d3e` | 偏移已随对象 −0x50（见下） |

- 对象偏移：X6800 `_psp_np_fw_init` `0x125a5c38` 写 count 到 `psp+0x3450`，`0x125a5c4a` 列表至 `psp+0x2bb8`；`0x125a5ce1` 起以 `0xb08` 为基、stride `0x64` 写 0x37 条状态 2；`0x125a5cf8` 写 flags `psp+0x3454`。`_psp_np_fw_load` 在 `125a65f7` 检查 `psp+0x3450`，`125a66ab` 检查 flags `psp+0x3454`，`125a67d2` 写 status=2，`125a67ed` 调 `_psp_cmd_km_submit`，能力失败分支 `125a682a` 写 status=4；`_psp_np_fw_load_wait_and_get_status` 在 `125a6a75` 读 `psp+0xb08+0x64*(id-1)`，`125a6c16` 槽基址 `psp+0x2ad8`。
- `_psp_hw_init`：`0x125a12b0` 调 `_psp_np_fw_load`；`0x125a153d` 调 `_psp_np_fw_init`（与 p1o 引用的 `125a153d` 一致）。
- 同步提交/响应路径：`_psp_cmd_km_submit`（`0x125a4f46`）完成槽为空时走 `0x125a5030`，`0x125a5047` fence wait，`0x125a506c` 调 `_psp_cmd_km_resp_check`（`0x125a538f`），`0x125a542f` 把响应状态写回 `(%rdx)`；`0x125a53ce` 从响应结构 `+0x360` 取值。因此 **p1q 关于 `status 2 -> 0` 是 PSP 完成响应、非仅提交 ack 的结论在 X6800 上仍成立**。
- 能力检查 X6800 偏移：`psp+0x7d44` 与 `psp+0x38d0`（`125a5d42` / `125a5d52`），即 X6000 旧值 `0x7d94`/`0x3920` 整体 −0x50；VCN 的 14/42 仍在白名单语义内（`125a5d67/6d`）。
- `_psp_print_fw_load_failure_msg` 地址 `0x125a5d85`（旧 `0xc2c132c`），仍按 ID 映射打印。

#### C. VCN SW init 调用链

X6800 链（符号地址 + 关键调用点）：
```
vcn_sw_init                    0x1257424b
  → engine_sw_init             0x12574f5a  (call at 0x125742f7)
      → engine_3_0_set_fw_entry_info 0x125827ec (via pfn slot +0x398; call at 0x12575276)
          → internal_cos_read_fw      0x1257472d (call at 0x12582864)
              → *0xa0(%cos) = cosReadFirmware 0x125b6bf0
                  → AmdTtlServices::getFirmware 0x125b5760 (call 0x125b6c35)
                      → AMDFirmwareDirectory::getFirmware 0x125b3260 (call 0x125b57a3)
```
- `vcn_sw_init` 的 fw 名称表由 X6800 `_vcn_hwip_to_fw_name_mapping`（`0x1283d6b0`；3.1 项 → 字符串 `ativvaxy_vcn3_1.dat`，表项 `1283d6f0`，字符串 VA `0x1268e3d6`）查出；`engine_3_0_set_fw_entry_info` 在 `12582813` 引用该表，在 `12582864` 调 `internal_cos_read_fw`。
- **engine_impl 字段整体相对 X6000 偏移 −0x50**（这是 p1i 必须修订的项）：
  - 1 MiB 缓冲 `+0x270` → **`+0x220`**（engine_sw_init 分配于 `12575258-12575266`；set_fw_entry 在 `12582850` 使用）
  - valid `+0x278` → **`+0x228`**（`1258288c movb $1`）
  - buffer ptr `+0x280` → **`+0x230`**（`1258289a/125828a1`）
  - size `+0x288` → **`+0x238`**（`125828a8`）
  - handle `+0x290` → **`+0x240`**（`12582893`）
  - version `+0x298` → **`+0x248`**
  - config setting 3 `+0x2e0` → **`+0x290`**（`engine_sw_init` `12575285` 比较；`engine_initialize` `12575d1a` 比较）
  - fw load-status id `+0x2a0` → **`+0x250`**（`engine_vcn_query_fw_load_status` `12575b5f`、`engine_hw_init` `125757e6`、`engine_vcn_fw_loaded` `12575e4c`）
- `engine_sw_init` 在 `1257528e-125752c1` 把 valid/ptr/size/handle/version 拷到回调输出 `+0x28/+0x30/+0x38/+0x40/+0x48`（与 p1i 语义一致，只有对象字段偏移改变）；`engine_3_0_set_fw_entry_info` 仍把“读入的固件”同时交给 PSP 注册链和后续 `engine_hw_init`，Q2 行为结论仍成立。
- 顺序链地址更新：`_ttl_sw_init` `0x12587ddf` → `_TlsSwInit` `0x1258f3e7` → `_IpiExecuteSwipEntryPoint` `0x12590f84` → `_ipi_vcn_sw_init` `0x1259d1aa` → `_ipi_vcn_sw_init_instance` `0x1259cddc`；`_ipi_psp_hw_init` `0x1259a433`；`_ipiPspCgsFwToPspFw` `0x1259a8b1`（表 `0x12765bec`，实测 CGS 20→14、21→42）；`_IpiPspSetFwFlags` `0x1259a8ce`；`_IpiSetFwEntry` `0x12591bc3`（TTL 数组 `+0xa8`、计数 `+0x7b0` 与 X6000 相同）。
- ID 映射：`_psp_cmd_km_fw_id_map` `0x125a5750`，表 `0x12772354`（X6000 旧表 `0xc637614`）；实测 PSP 14→13、42→58，与 p1i 的映射一致。

#### D. 主 kext 的 VCN 上电路径（实际加载的 `AMDRadeonX6000`，非 X6800 HWLibs）

- 主 kext UUID 与加载项一致（`B2AB1641-…`），p1h 以下地址仍有效，不需撤回：
  - `AMDAccelShared::CreateVcnContext` `0xbde2090`；`SetVCNClocks` 调用 `0xbde21d9`，`SetVcnPMClientState` 调用 `0xbde21ff`，`startQueue` 调用 vtable `+0x258` 于 `0xbde2220`。
  - `AMDVCNHWEngine::startQueue` `0xbe48c4c`（内部 `*0x2d0` 调用见 `0xbe48cb8` 等）。
  - `AMDVCN3HWEngine::initHardware` `0xbe4a976`（实际先做引擎类型过滤，再以 `esi=0xc`、`ecx=0` 调接口 `+0x118`；release 版本 `0xbe4a9ba` 用 `ecx=1`）。
  - VCN3 `powerUpHWEngines`/相关空桩仍在主 kext：`0xbe4aa2e/0xbe4aa36/0xbe4aa3e`（`movb $1,%al; ret`）；VCN3 vtable `0xbf413a8` 的 `+0x138/+0x140/+0x148` 槽分别指向这些地址（槽项在 `base+0x10+call`）。HWLibs 内无这些 VCN3 类符号，p1h 把它们归到主 kext 是对的。
- X6000 主 kext 的 `AMDVCN2EncChannel::allocateMemoryResources` `0xbe4ae62` 仍在（`AMDVCN2DecChannel` `0xbe4be90` 未被 stub）。`0xbe4ae62` 首五字节 `55 48 89 e5 53`，无 rel8/rel32 分支；先 `call *0x2d0` 父类 vtable，成功再 `jmp *0x338`。

#### E. 2cc stub 对应关系与行号

- 插件按符号名路由：`"__ZN32AMDRadeonX6000_AMDVCN2EncChannel23allocateMemoryResourcesEv"`，符号确实在加载的主 kext `AMDRadeonX6000` 中（地址 `0xbe4ae62`；**不在 X6800HWLibs**），因此 X6800 复核不改变 2cc 目标。
- 当前源码行号：hook 函数 `src/plugin/kern_start.cpp:5772-5780`，路由 `:26602-26611`（验收文档引用的 `:5651-5659`/`:26047-26056` 已因后续代码增长漂移；符号与指令模式仍对得上）。`hooked_vcn2enc_alloc_2cc` 仍无条件返回 true（VCN 编码分配被 stub）。
- 指令模式与首五字节满足 RULES 2；`routeMultiple` 成功即安装（历史日志已有 `X6000: stubbed … (2cc)`）。

### 3.3 需要撤回/修订的旧 X6000 静态结论（清单）

以下旧结论**基于错误 kext 的 `AMDRadeonX6000HWLibs` / `build/re/hwlibs.dis`**：

1. **p1h §3.2.1 全部 X6000 函数地址**（`0xc31cab0`、`0xc31efb0`、`0xc320440`、`0xc2f30f9`、`0xc301008`、`0xc2f3778`、`0xc2f2c8b`、`0xc2f2e0f`、`0xc7c0660` 等）及“`engine_sw_init` 调 `*0x3e8`、engine pfn 安装在 `+0x3e8`”的槽位结论：需替换为 §3.2 的 X6800 地址，且 engine pfn 槽位改为 `+0x398`（`*0x398` 于 `0x12575276` 调用），`+0x3a0` 为 `engine_3_0_load_parameters`。
2. **p1h §3.3 HWLibs 电源寄存器函数地址**（`0xc2ff59b`/`0xc2ff60e`/`0xc2ff658`/`0xc2ff681`/`0xc2ff702`/`0xc2ffa3c`/`0xc300364`/`0xc2f4521`/`0xc2f4cf8`/`0xc2f436f`/`0xc2f4653`）：地址全部替换为 X6800（如 `engine_3_0_static_initialize` `0x12580d7f`、`engine_3_0_disable_power_gating` `0x12581220`、`engine_3_0_dpg_unsecure_initialize` `0x12581b48`、`engine_initialize` `0x12575d03`、`vcn_start_queue` `0x125764b0`）；行为结论（boot 不写 VCN 电源，运行期 startQueue 才懒上电）仍成立。
3. **p1i §3.1–§3.3 全部 X6000 地址与对象偏移**：
   - PSP 对象：`0x34a0/0x34a4/0x2c08/0xb58/0x2b28` → X6800 `0x3450/0x3454/0x2bb8/0xb08/0x2ad8`（p1p 已修，但 p1i 文本本身仍是旧值）；
   - 能力检查 `psp+0x7d94/0x3920` → **`0x7d44/0x38d0`**；
   - engine_impl 字段：`+0x270/+0x278/+0x280/+0x288/+0x290/+0x298/+0x2a0/+0x2e0` → **`+0x220/+0x228/+0x230/+0x238/+0x240/+0x248/+0x250/+0x290`**（整体 −0x50）；
   - `_vcn_hwip_to_fw_name_mapping` 表 `0xc7c0660` → **`0x1283d6b0`**（3.1→`ativvaxy_vcn3_1.dat` 仍成立）；
   - `_psp_cmd_km_fw_id_map` 表 `0xc637614` → **`0x12772354`**；`_ipiPspCgsFwToPspFw` 表 `0xc77c5ec` → **`0x12765bec`**（CGS 20→14、21→42 仍成立）；
   - `_psp_np_fw_load` 的 `psp+0x28` waitflag、同步响应链结论仍成立，但所有旧地址（`0xc2c…`/`0xc2b…`）需换为 §3.2 的 X6800 地址。
4. **p1j 中基于 X6000 的 PSP 偏移与符号地址**：`_psp_get_firmware_load_status` `0xc2bcb84`→`0x125a1cfa`、`_psp_np_fw_load_wait_and_get_status` `0xc2c18ba`→`0x125a6a2e`、记录/槽偏移 `0xb58/0x2b28`→`0xb08/0x2ad8`。p1k/p1m/p1n 的“列表为空 / init 未跑 / status=0 未初始化”已由 p1o 撤回，p1q 基于 X6800 的正确读数保留。
5. **`build/re/hwlibs.dis` 的所有旧 X6000 行号引用**（p1i/p1h 中的 `hwlibs.dis:88562` 等）：仅对旧文件有效；X6800 应引用 `build/re/hwlibs-x6800.dis`（本报告给出的行号）。
6. **不应撤回/不应修改**：p1h 中来自实际加载的 `AMDRadeonX6000` 主 kext 的符号地址（`0xbde2090`、`0xbe48c4c`、`0xbe4a976`、`0xbe4aa2e` 等）仍有效；p1q 的 PSP 接受/加载结论（`pspnp_out_status14=0`、`pspstat_loaded=1`、`status=0`、`verdict=1`）与 X6800 静态复核一致；p1 的固件注入 hook 设计（按符号名 `AMDFirmwareDirectory::getFirmware`，X6800 内存在）仍成立。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --abbrev-ref HEAD` / `git rev-parse --short HEAD` | `wujie14-680m` / `563d75a` |
| 加载 UUID | `kmutil showloaded \| grep -i AMDRadeon` | X6800HWLibs `C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1`；主 kext X6000 `B2AB1641-ED43-300D-82EC-4C412643CD9F` |
| X6800 重提取 | `python3 tools/re/kc_extract.py …SystemKernelExtensions.kc com.apple.kext.AMDRadeonX6800HWLibs build/re/AMDRadeonX6800HWLibs` | 19,299,176 bytes；UUID 与加载项一致 |
| X6800 反汇编 | `objdump -d --no-show-raw-insn … > build/re/hwlibs-x6800.dis` | 609,311 行；`.provenance` 记录来源 |
| 主 kext 匹配 | `dwarfdump --uuid build/re/AMDRadeonX6000` | `B2AB1641-…` 与加载项一致；p1h 主 kext 地址保留 |
| 关键符号/指令 | `nm -m` + `objdump -d`（见 §3.2 地址与行号） | 固件链/PSP/VCN engine/2cc 全部复核 |
| 反汇编行号 | `grep -n` 于 `build/re/hwlibs-x6800.dis` | `_psp_np_fw_init` 464184、`_psp_np_fw_load` 464796、`_psp_hw_init` 458743、`_vcn_sw_init` 402782、`_engine_sw_init` 403850、`_engine_3_0_set_fw_entry_info` 419290、`_internal_cos_read_fw` 403167、`getFirmware` 479767、`cosReadFirmware` 483754 等 |
| hosttest/构建 | 无源码改动 | 未运行（沿用基线） |
| 硬件访问 | 无 | 本子代理未做任何硬件读写 |

## 5. 实机/用户验证（仅引用已有读数）

- 本任务**无新的用户实机读数**，不产生新硬件结论。
- 已有读数（`vcn-p1p`，用户 boot，记录于 `vcn-p1q`）：`pspinit_arg_count=16`、`pspinit_post_count=16`、`pspinit_verdict=1`；`pspnp_in_count=16`、`pspnp_in_ok14=1`、`pspnp_in_size14=574800`、`pspnp_in_status14=2`；`pspnp_out_ok14=1`、`pspnp_out_status14=0`；`pspstat_count=16`、`pspstat_entry_ok=1`、`pspstat_entry_size=574800`、`pspstat_status=0`、`pspstat_loaded=1`、`pspstat_verdict=1`、`pspstat_samples=37`；旧偏移对照全 0；`pspstat_vcn1_verdict=4`。显示合同 `RBFBScaledActive=Yes`、`RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1`。
- 已有读数（`vcn-p1e/p1g/p1h`）：VCN base[1] 六个寄存器与 base[0] 两个探针采样全 `0xFFFFFFFF`（引擎未上电/未初始化），同采样 GC 对照 `0x242`；这属于 Phase 2/3 的引擎上电观察项，不是 Phase 1 失败。
- 复核：本次静态检查的 X6800 偏移与上述读数自洽（`pspstat_loaded=1/status=0` 的语义不变）；未重新安装或重启验证。

## 6. 风险与遗留

- 未闭合 1：p1i/p1h 的旧 X6000 文本仍是历史记录；本报告给出修订清单，后续引用须使用 X6800 地址与 `build/re/hwlibs-x6800.dis` 行号。
- 未闭合 2：VCN 寄存器仍全 1，尚无 `startQueue`/`initHardware` 是否被调用的运行态证据；需要 Phase 2/3 只读触发与（如需）诊断试验。
- 未闭合 3：2cc stub 的真实 `allocateMemoryResources` 返回值未在新固件条件下观测；需 opt-in 设计（见 §7.2），默认仍保持 stub 以防显示/加速回退。
- 未闭合 4：HEVC hardware session 脱离 `-12903` 尚未验证；必须在固件加载保持的前提下重试并区分“VCN 未上电/未进入”与“编码器注册失败”。
- 回滚路径：本报告不改行为；用户当前 boot-args 的移除仍是 `sudo tools/efi.sh bootarg remove -rbgpuvcnstat -rbgpupspstat -rbgpuvcnfw`（按实际已武装项）；后续任何新 token 均须独立可移除并重启恢复。
- 需要总指挥决定：批准 Phase 2/3 的只读 H.264 触发观测（需用户安装/重启采集）与 2cc opt-in token 设计；在观察证据不足前不直接写 VCN 控制寄存器。

## 7. Phase 2/3 只读/opt-in 设计建议（只设计，不实现）

### 7.1 只读触发 H.264 解码会话后的观察项

- 武装：`-rbgpuvcnfw -rbgpuvcnstat`（并建议保留 `-rbgpupspstat` 观察 PSP 状态）。`-rbgpuvcnstat` 采样器在 `processHWLibs` 后每 2 s 只读 base[1]=0x7e00 的 6 个寄存器及 base[0] 两个交叉探针；`ctl_gbaddr` 为同采样阳性对照（期望 0x242）。
- 触发：用硬件要求的 H.264 `VTDecompressionSessionCreate`（`RequireHardwareAcceleratedVideoDecoder=true`）或等价 VideoToolbox 请求；该会话必须真正请求 Apple 硬件解码器。仅“打开播放器”不保证进入 VCN 路径（p1h 已证）。
- 成功判据（静态可从 X6800 写入序列得到）：
  1. `vcnst_verdict` 离开 `1 (UNREADABLE/全 1)`；出现 `V_OFF(2)`、`V_BUSY(3)` 或 `V_VCPU_IDLE(4)` 之一；
  2. `vcnst_status` 不再全 1：X6800 `engine_3_0_static_initialize`（`0x12580d7f`）会读/写 `mmUVD_STATUS` 0x80（`12580df7 orl $4` → `UVD_BUSY` 位），并写 `mmUVD_VCPU_CNTL` 0x156（`CLK_EN` 0x200）与 `mmUVD_MASTINT_EN` 0xa1（清 `VCPU_EN` 位 2）；
  3. `vcnst_power` 不再全 1：`engine_3_0_disable_power_gating`（`0x12581220`）在 `1258128a` 读 `mmUVD_POWER_STATUS` 0x4 并读写，`engine_3_0_dpg_unsecure_initialize`（`0x12581b48`）在 `12581bba` 将 0x4 置 `|0x104`（PG_EN；具体值依 `dpg` 分支）；因此 `PWR_STATUS` 位域应出现可解码值；
  4. `vcnst_addrconfig` 不再全 1，`vcnst_softrst` 的 RBC/LBSI/LMI/VCPU/UDEC 复位位应按初始化序列清除；同时 `vcnst_ctl_gbaddr=0x242`、`vcnst_refusal=0`、`vcnst_samples` 递增维持有效。
  5. `pspstat_loaded=1`、`pspstat_status=0` 仍保持（证明加载前置条件未回退）；显示合同 `RBFBScaledActive=Yes`、`RBFBAmtFlipPitchBad=0`、`RBFBReadbackOk=1` 不得回退。
- 若仍全 1：先不要归因于“PSP 未加载”。需增加只读诊断记录 `AMDAccelShared::CreateVcnContext`/`AMDVCNHWEngine::startQueue`/`AMDVCN3HWEngine::initHardware` 是否被调用及返回码（新 opt-in、只读 hook，不写寄存器），确认是“请求未到 VCN”还是“初始化失败”。X6800 的 `engine_initialize`（`0x12575d03`）会按 `engine_impl+0x290` 与 `+0x250` 等待 PSP loaded 状态，因此同时记录 `engine_impl` 的这些字段读取结果有助于判读。

### 7.2 2cc stub 有条件关闭的 opt-in 设计（只设计）

- Token 建议：`-rbgpuvcn2ccreal`（默认关闭；不与现有 token 前缀冲突，需按 RULES 30 用整 token 解析，不能只用 `grep`）。默认（未设 token）维持现在 `hooked_vcn2enc_alloc_2cc` 返回 true，保证显示/Metal 路径不变。
- 语义（建议）：仅当 `rbgpu_arg("-rbgpuvcn2ccreal") && !rbgpu_stock()` 时，`hooked_vcn2enc_alloc_2cc` 改为调用 `orig_vcn2enc_alloc_2cc(ch)` 并返回真实结果；建议同时要求固件注入处于 armed（`rbgpu_arg("-rbgpuvcnfw")`），否则拒绝并发布诊断（避免在无固件时关闭 stub）。
- 观测键（建议）：`vcn2cc_real`（0/1）、`vcn2cc_calls`、`vcn2cc_ret`（真实返回值）、`vcn2cc_refusal`；日志区分“stubbed”与“real path”。
- 地址/符号：主 kext `AMDRadeonX6000` 的 `__ZN32AMDRadeonX6000_AMDVCN2EncChannel23allocateMemoryResourcesEv`（`0xbe4ae62`，首五字节 `55 48 89 e5 53`，无分支）；路由按符号名，因此 X6800 的 HWLibs 变化不影响此 hook。当前源码 hook 在 `src/plugin/kern_start.cpp:5772-5780`，路由在 `:26602-26611`（旧引用行号已漂移，需按当前行号）。
- 回滚：移除 `-rbgpuvcn2ccreal`（`sudo tools/efi.sh bootarg remove -rbgpuvcn2ccreal`）并重启，即恢复 stub=true；或 `rbgpu_stock()` 安全模式。风险：真实 `allocateMemoryResources` 调用父类 vtable `+0x2d0` 后再跳 `+0x338`，若编码通道资源分配失败可能返回 false 并影响引擎初始化；因默认仍 stub，只有用户显式 armed 才暴露；不涉及 VCN 寄存器直接写，但可能使编码通道进入 Apple 原本的失败路径。不要同时移除其他显示 token；失败时记录返回码并回滚。

### 7.3 `-rbgpuhevc` HEVC 会话重试的前提与判据

- 前提：
  1. 同一 boot 保持 `pspstat_loaded=1`、`pspstat_status=0`（`-rbgpuvcnfw -rbgpupspstat`）；
  2. 通过 §7.1 的只读 H.264 观察证明 VCN 块至少有一次离开全 1（引擎上电/初始化路径可达）；若 H.264 仍全 1，先不要重试 HEVC，先补调用诊断；
  3. 打开 `-rbgpuhevc` 并确认 `hevc_armed=1`、`hevc_gate=1`、`hevc_rb=3`；默认仍不写入 board 表；
  4. 2cc stub 保持默认（decode 路径不依赖编码通道）；若同时测试编码，另需先完成 §7.2 的 opt-in 实验并记录真实分配结果。
- 判据：
  - 解码：`VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC)` 从历史 YES 进一步能创建 hardware-required HEVC `VTDecompressionSessionCreate` 并输出帧；`vcnst_status/power` 离开全 1，`vcnst_verdict` 为 BUSY/VCPU_IDLE，且解码有硬件完成证据（非软件回退）。
  - 编码：hardware-required HEVC `VTCompressionSessionCreate` 必须脱离历史 `-12903`（且历史 H.264 为 `-12908`）：成功创建/编码是唯一通过证据；只要仍报 `-12903`，只能记录“编码器未可用”，不能写成 VCN 失败或成功。
  - 若 HEVC 会话仍失败但 H.264 已使 VCN 上电，则需要区分是 `createVcnContext`/engine 初始化问题，还是 AppleGVA 的 HEVC 属性/编码器注册问题（p0 的 `configureDevice`/`IODVDBundleName` 缺口）；不要在未读返回码前直接改默认路径。

## 8. 子代理结论

- 已完成 X6800HWLibs 只读提取与 `build/re/hwlibs-x6800.dis` 重生成（UUID `C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1`）；X6000 旧提取物保留。
- 复核结论：固件目录链、PSP `np_fw_*`、VCN `vcn_sw_init` 链和主 kext VCN 路径在 X6800 上**行为结论保持一致**，但 p1h/p1i 的 **X6000 地址、PSP/engine_impl 偏移、能力检查偏移、表地址和 engine vtable 槽位必须按本报告替换/修订**；p1q 的 PSP 成功结论仍成立。2cc stub 目标在已加载主 kext，符号与指令模式匹配（行号已漂移）。
- 是否进入下一阶段：静态复核完成；Phase 2/3 建议先做只读 H.264 触发观测（需用户一次重启采集），再做 2cc opt-in 与 HEVC 重试；未做任何代码/硬件改动。
- 子代理签名/日期：vcn-p2a，2026-12-31
