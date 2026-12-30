# VCN Phase 0 硬件研究报告（vcn-p0）

> 只读研究。分支 `wujie14-680m`，基线 `dfc3b40`。无源码改动、无硬件写、无实机观测。
> 本报告中的“证据”分三类，逐条标注：
> - **静态(本机)**：本阶段从本机 macOS 26.7.4（25G429）SystemKernelExtensions.kc
>   提取并阅读的 Apple 二进制（产物在 `build/re/`，不入库）；
> - **静态(Linux)**：upstream Linux 源码（本阶段下载到 `build/re/linux-ref/`，
>   未入库）；
> - **历史实测(JOURNAL)**：仓库 `docs/JOURNAL.md` 里已有的实机读数，按 tag 引用，
>   不是本阶段新测。

## 1. 任务与阶段

- 阶段：VCN Phase 0（硬件架构研究与决策门，只读）
- 基线提交：`dfc3b40`（`git rev-parse --short HEAD` 确认）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/vcn-plan.md`
- 机器：MECHREVO WUJIE 14 2023 / Ryzen 7 7735H / Radeon 680M `1002:1681` rev 0x06 /
  macOS Tahoe 26.7.4（25G429，`sw_vers` 实测；README 记 26.7.3 已滞后）/ OpenCore / UMA 2 GB

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p0-hardware-report.md` | 新建报告（不提交） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p0` 条目（单独提交） | 否 |
| `build/re/*` | 静态分析产物（kc 提取、反汇编、Linux 参考副本） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、
`docs/local/vcn-plan.md`；未装/卸 kext；未 sudo；未改 boot-args；未重启；未 push；
未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 实现说明（本阶段做了什么）

- 确认 HEAD 与分支；读 `docs/RULES.md`、`docs/local/README.md`、
  `docs/local/vcn-plan.md`、`docs/local/subagent-report-template.md`；按 tag grep
  `docs/JOURNAL.md`（`vcn`、`ativvaxy_vcn3_1`、`AMDVCN3HWEngine`、`AMDVCN2EncChannel`、
  `VTVideoEncoderSelection`、`AppleGVA`、`3ftp`、`3gva`、`2cc`、`2jb`）。
- 用 `tools/re/kc_extract.py` 从本机
  `/System/Library/KernelCollections/SystemKernelExtensions.kc` 提取：
  `AMDRadeonX6000`、`AMDRadeonX6000HWLibs`、`AMDRadeonX6000HWServices` 到 `build/re/`；
  用 llvm-objdump 反汇编 HWLibs（`build/re/hwlibs.dis`）。
- 用 `nm` / `strings` / `strxref.py` / 自写只读脚本阅读 firmware 目录、hwip→固件名
  映射表、VCN 类符号、DeviceType 表。
- 通过 jsDelivr 镜像取得 upstream Linux 的
  `vcn_3_0_0_offset.h`（1426 个 `#define mm...`）与 `vcn_v3_0.c`（2389 行）到
  `build/re/linux-ref/`；另用 websearch 核对 `amdgpu_vcn.c` 固件名与 PSP 固件名。
- 运行 `env -u DYLD_INSERT_LIBRARIES make hosttest` 确认基线通过。
- 没有做任何硬件访问；本报告所有实机数字均来自 JOURNAL 历史条目。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过（`hosttest: all passed`，无 FAIL 行） |
| kc 提取 | `python3 tools/re/kc_extract.py /System/Library/KernelCollections/SystemKernelExtensions.kc <bundle> build/re/<out>` | 3 个 kext 提取成功（`AMDRadeonX6000` 8,039,704 B；`HWLibs` 34,785,832 B；`HWServices` 6,331,848 B） |
| 固件目录静态读 | 反汇编 `build/re/AMDRadeonX6000HWLibs` | 见 §6.2 |
| hwip→fw 名映射表 | `tools/re/dumptable.py ... _vcn_hwip_to_fw_name_mapping` | 5 条目，(3,1) → `ativvaxy_vcn3_1.dat` |
| Linux 寄存器头 | 本地 grep `build/re/linux-ref/vcn_3_0_0_offset.h` | 每个偏移带行号，见 §6.3 |

## 5. 实机/用户验证

- 本阶段没有新的实机观测，也没有用户读数。
- 引用的历史实测（均在 JOURNAL，不是本阶段新测）：
  - 发现表 IP 版本：`docs/JOURNAL.md:20-26`（VCN 3.1.1，MP0/MP1 13.0.3，GC 10.3.3）。
  - 缺固件日志：`docs/JOURNAL.md:12956-12957`。
  - VCN 引擎与通道实例计数：`docs/JOURNAL.md:73505-73525`（3ftp-b，boot 633）。
  - `-rbgpuhevc` 后的 VideoToolbox 观测：`docs/JOURNAL.md:74820-74830`
    （3bdp，boot 180302：`hevc_gate` 1、`VTIsHardwareDecodeSupported` HEVC YES、
    2 个硬件 HEVC encoder 被列出、hardware-required HEVC compression session 失败
    err `-12903`）。
  - `-rbgpuhevc` 已从 board 默认表移出：`docs/JOURNAL.md:401-403`（`rb_defaults.h`）。
  - 2cc stub 的由来：`docs/JOURNAL.md:417-418`。
- 未验证项：本阶段全部结论均为静态推导，VCN 固件注入后是否真的能加载/工作未测。

## 6. 研究内容（对应交付 1–8）

### 6.1 VCN IP 版本确认

**结论：本芯片 VCN = 3.1.1（discovery 表），不是 3.0.x，也不是 3.1.2。
日志中的“3.1”只是 Apple 固件名的一部分，不是 IP 版本读数；但“3.1.1”本身成立。**

证据：

1. 本机探测的 IP discovery 表（历史实测，`docs/JOURNAL.md:20-26`）：
   `GC 10.3.3, DMU 3.1.3, MMHUB 2.4.0, ATHUB 2.4.0, MP0/MP1 13.0.3, SDMA 5.2.3,
   VCN 3.1.1, ...`。这是本阶段能引用的唯一直接 IP 版本读数。
2. Linux 源码按 IP_VERSION 选固件（`amdgpu_vcn.c`, `amdgpu_vcn_sw_init` 的
   `switch (amdgpu_ip_version(adev, UVD_HWIP, 0))`，本阶段 websearch 读到）：
   - `case IP_VERSION(3, 1, 1): fw_name = FIRMWARE_YELLOW_CARP;`（`amdgpu/yellow_carp_vcn.bin`）
   - `case IP_VERSION(3, 1, 2): fw_name = FIRMWARE_VCN_3_1_2;`（`amdgpu/vcn_3_1_2.bin`）
   - `case IP_VERSION(3, 0, ...)` 走 `navy_flounder/sienna_cichlid/..._vcn.bin`。
   因此 Rembrandt（3.1.1）对应 `yellow_carp_vcn.bin`，不是 `vcn_3_1_2.bin`。
3. Linux 只有一套 VCN 3 代码：`vcn_v3_0_ip_block`（`vcn_v3_0.c:2358-2390`），
   IP 版本从 discovery 读，没有独立的 `vcn_v3_1.c`。`vcn_v3_0.c:279-282` 对
   `IP_VERSION(3,1,1)` 设置 `smu_interface_type = 1`（3.1.2 为 2）。
4. Apple 的 hwip→固件名表（静态(本机)，`build/re/AMDRadeonX6000HWLibs`）：
   `_vcn_hwip_to_fw_name_mapping`（VA `0xc7c05c0` 与副本 `0xc7c0610`，5 条目
   × 16 字节）：
   | 条目 | major,minor | 固件名 |
   |---|---|---|
   | 1 | (1,0) | `ativvaxy_rv.dat` |
   | 2 | (2,0) | `ativvaxy_nv.dat` |
   | 3 | (2,2) | `ativvaxy_nv.dat` |
   | 4 | (3,0) | `ativvaxy_vcn3.dat` |
   | 5 | (3,1) | `ativvaxy_vcn3_1.dat` |

   `_engine_1_0_set_fw_entry_info`（VA `0xc2f7530`）与
   `_engine_2_0_set_fw_entry_info`（VA `0xc2fc949`）按 `(major,minor)` 比对
   `[ip+0x10]/[ip+0x14]` 后取名字；对 (3,1) 必取 `ativvaxy_vcn3_1.dat`。
5. 因此 Apple 日志里的 `ativvaxy_vcn3_1.dat` 与 IP 3.1.1 完全吻合，且 Apple 把
   3.0 与 3.1 分开命名（`ativvaxy_vcn3.dat` vs `ativvaxy_vcn3_1.dat`）。

### 6.2 固件分析

#### 6.2.1 `ativvaxy_vcn3_1.dat` 对应 Linux 哪个 firmware

- 对应 **`amdgpu/yellow_carp_vcn.bin`**（Linux `FIRMWARE_YELLOW_CARP`，
  `amdgpu_vcn.c`；VCN IP `(3,1,1)`）。参考：`amdgpu_vcn.c` 的 `FIRMWARE_YELLOW_CARP`
  宏及 `case IP_VERSION(3, 1, 1)`；这是 websearch 读到的 upstream 内容，本机未存该文件。
- **打包方式**：`yellow_carp_vcn.bin` 是 `common_firmware_header` 容器（v1.0），
  真正的 PSP 固件镜像在 `ucode_array_offset_bytes` 起、长度 `ucode_size_bytes`。
  该镜像以 16 字节前缀开头，`$PS1` 在 +0x10、`AMD@` 在 +0xa0（外部工程
  `rthh21/660m-Metal` 的 `scripts/fw-extract.py`（websearch 摘要）与
  `wzh4869/Radeon-680M-Hackintosh` 文档同样描述；本阶段未读其代码，仅作旁证）。
- Apple 的 `.dat` 文件名与 Linux `.bin` 不同，但 **Apple HWLibs 内嵌的
  `ativvaxy_vcn3.dat` 与 Linux VCN3 的 PSP 镜像布局相同**：
  - 静态(本机)：`__ZL18aucVcn3v0_Firmware` @ `0xc5981c0`，`size=0x85980`（547,200 B），
    在 `populateFirmwareDirectory`（VA `0xc273c30`，指令 `c273dfc-...`）里以
    `createFirmware(ptr, 0x85980, 0x300, "ativvaxy_vcn3.dat")` 注册；
    sha256 = `2b693b8d20ea505dcdf712894f851ca482d54cbe799828b9719e9015cfcfda1f`。
  - 其字节 0x00–0x0f 是 16 字节前缀，0x10 起为 `$PS1`（`24 50 53 31`），
    0x14 为 `0x00085780`（长度）；载荷里可见 VCN 微码字符串
    `DecodeQueuePageFaultHandler`、`EncodeQueuePageFaultHandler` 等。这是**同一个
    PSP 镜像格式**，不是 Linux 的 `common_firmware_header` 外层。
  - 第二块内嵌固件 `__ZL18aucVcn2v0_Firmware` @ `0xc537a40`，`0x60780` B，
    `createFirmware(..., 0x200, "ativvaxy_nv.dat")`，sha256 =
    `04e75980340153eb71e5e2373fda6d702aa8e25e10085e9a4f4d06ab955eb51d`。
- **Apple 没有内嵌 `ativvaxy_vcn3_1.dat`**（`strings` 只有名字，`populateFirmwareDirectory`
  只注册上述 4 类 blob；见下）。

#### 6.2.2 Rembrandt 在 Linux amdgpu 中实际要求的 VCN firmware

Linux 按 IP 版本 `(3,1,1)` 只请求 **一个** VCN 固件：
`amdgpu/yellow_carp_vcn.bin`（`amdgpu_vcn.c: FIRMWARE_YELLOW_CARP`，模块固件名
`MODULE_FIRMWARE(FIRMWARE_YELLOW_CARP)`）。同代 3.1.2 走 `amdgpu/vcn_3_1_2.bin`。
3.0.x 的 Navi 系列分别是 `navy_flounder_vcn.bin`、`sienna_cichlid_vcn.bin`、
`beige_goby_vcn.bin` 等；Apple 把 3.0 统一打包成内嵌的 `ativvaxy_vcn3.dat`。
Rembrandt 的其它 PSP/GPU 固件（Linux 参考名）：
`amdgpu/yellow_carp_toc.bin`、`yellow_carp_ta.bin`（`psp_v13_0.c`；
`psp_v13_0_init_microcode` 对 MP0 13.0.x 用 yellow_carp 前缀），以及
`yellow_carp_{ce,me,mec,mec2,pfp,rlc,sdma,dmcub}.bin`。
本仓库 `third_party/amd-fw/` 已有
`yellow_carp_{ce,me,mec,pfp,rlc,sdma,toc}.bin`（+ `LICENSE.amdgpu`），**没有**
`yellow_carp_vcn.bin`（`ls` 确认；`third_party/amd-fw` 是指向
`/Users/monoku/Desktop/Radeonized/third_party/amd-fw` 的符号链接）。

#### 6.2.3 Apple 的固件加载路径（静态(本机)）

- 固件目录**不是文件系统目录**：`AMDFirmwareDirectory` 是一个内存表，
  `AMDRadeonHWLibsX6000::populateFirmwareDirectory`（VA `0xc273c30`）填充：
  | `putFirmware` 的 device type | 内容 |
  |---|---|
  | 3, 4, 5 | `ativvaxy_nv.dat`（VCN2，0x60780，hdr 0x200）+ 对应 SMC 固件 |
  | 6, 8 | `ativvaxy_vcn3.dat`（VCN3.0，0x85980，hdr 0x300）+ 对应 SMC 固件 |
  （`putFirmware` 调用点 `c273ca2/c273ce6/c273d23/c273d67/c273da4/c273de8/c273e25/c273e69/c273ea6`；
  `createFirmware` 在 `c273e14` 用 `0x300` 和 `ativvaxy_vcn3.dat`。）
- 固件查询：`AMDFirmwareDirectory::getFirmware(type, name)`（VA `0xc31cab0`）按
  `type` 取数组、按名字比较（`strncasecmp` 类调用，`c31caef-c31cafd`），无磁盘访问。
- 调用链（静态）：`AMDRadeonX6000HWLibs` 的
  `AmdTtlServices::cosReadFirmware`（VA `0xc320440`）→ `AmdTtlServices::getFirmware`
  （VA `0xc31efb0`）→ `AMDFirmwareDirectory::getFirmware`。
  - `AmdTtlServices` 构造（VA `0xc3210d0`）在 `0xc3211df` 把 firmware device type
    默认置 `9`，然后在 `deviceTypeTable`（VA `0xc77cba0`，83 条 × 8 B）里按
    PCI device id（`+0x180`）查；**表中没有 `0x1681`**（本阶段全表扫描，无 `81 16`
    字节），所以 type 保持 **9**。
  - type 9 在 `populateFirmwareDirectory` 里**没有任何条目**，因此对该芯片任何
    firmware 名（包括 `ativvaxy_vcn3_1.dat`）`getFirmware` 都返回 NULL。
  - 失败路径：`getFirmware` 先打印
    `"Firmware %s not found in directory, for deviceId 0x%08x\n"`
    （VA `0xc4c797e`，引用点 `c31f0fe`），`cosReadFirmware` 再打印
    `"Unable to get firmware %s"`（VA `0xc4c8262`，引用点 `c3204f8`），返回错误。
  - 两条字符串与 JOURNAL 的实测日志完全一致：
    `docs/JOURNAL.md:12956-12957`（`HWLibs: Firmware ativvaxy_vcn3_1.dat not found...`
    / `HWLibs: Unable to get firmware ativvaxy_vcn3_1.dat`）。
- **缺失是否 fatal**：历史实测 `docs/JOURNAL.md:13104-13107`（2jb）记录
  `_psp_np_fw_load returned 0`，缺 VCN 固件是否导致 autoload 失败“仍只是假设”；
  2je 证明 Apple 不会在没有 `BOOTLOAD_COMPLETE` 时自行回退。当前构建已用 2am 补丁
  和 2cc stub 绕过相关失败。**结论：对 GC autoload 不是 fatal；对 VCN 编码通道
  `allocateMemoryResources` 按 2cc 注释是失败原因，但尚未用“有固件的对照”证实。**
- **如何补齐**（路线 A 的核心）：不能靠拷贝一个文件到某个目录（不存在该目录）。
  可行做法（静态可行、未实机验证）：
  1. 从 linux-firmware 取 `amdgpu/yellow_carp_vcn.bin`，按
     `common_firmware_header` 的 `ucode_array_offset_bytes`/`ucode_size_bytes` 切出
     PSP 镜像（16 字节前缀 + `$PS1`，`AMD@` 在 +0xa0）；
  2. 在插件里挂 `AMDFirmwareDirectory::getFirmware`（或 `AmdTtlServices::getFirmware`）
     使 `type=9, name="ativvaxy_vcn3_1.dat"` 时返回由该镜像构造的 `AMDFirmware`
     （`AMDFirmware::createFirmware(ptr, size, 0x300, "ativvaxy_vcn3_1.dat")`，
     VA `0xc31cba0`；对象布局：+0 name、+8 size、+0xc header_size、+0x10 data）；
     或调用 `putFirmware(9, fw)` 把条目加进 `AmdTtlServices+0x970` 那个目录对象。
     不要伪造/修改已有内嵌 `ativvaxy_vcn3.dat`（那是 VCN3.0 的固件，不能替代 3.1）。
  3. 许可与校验：`third_party/LICENSE.amdgpu` 允许二进制再分发、禁止反汇编/逆向；
     新固件入仓库前记录来源（linux-firmware 固定 commit）、大小和 SHA-256；建议
     不把固件源码/iHex 形式的解析写进代码，只按头和偏移切包。本阶段未下载该文件，
     因此没有它的 sha256 可报告——这是 Phase 1 的第一步。
- **无法从本地 `680m-vbios.rom` 得到**：仓库内没有 vbios（`find` 无 `*.rom`；
  `tests/data/` 只有 `rembrandt-680m-tufa15.bin` 的 10 KB 探测数据）；VCN 固件不是
  VBIOS 的一部分，而是 linux-firmware 的独立二进制。Apple 已内嵌的
  `ativvaxy_vcn3.dat` 是 3.0.x 的，不能用于 3.1.1。

### 6.3 VCN 寄存器映射表（只读参考，不可直接写）

说明：
- 偏移为 Linux `vcn_3_0_0_offset.h` 的 dword 偏移（`mmUVD_*`），相对 **VCN IP 实例
  基址**；表中 `BASE_IDX` 来自同头文件。Linux 用 `SOC15_REG_OFFSET(VCN, i, ...)`
  加 `adev->reg_offset[VCN_HWIP][i][BASE_IDX]`。本芯片实例基址尚未在本阶段从
  discovery 表读出（Phase 1 只读探测项），不要直接拿它当物理地址。
- 头文件行号均指 `build/re/linux-ref/vcn_3_0_0_offset.h`（本阶段下载副本；上游
  `drivers/gpu/drm/amd/include/asic_reg/vcn/vcn_3_0_0_offset.h`）。字段宏来自
  `vcn_3_0_0_sh_mask.h` / `vcn_v3_0.c` 的引用。
- **Apple X6000 静态可见**：只列我们能在 `build/re/AMDRadeonX6000` 的 VCN 引擎/通道
  类符号或该表驱动关系中对上的；没有对每个寄存器做 Apple 偏移反汇编，逐条标注
  “Apple 可见”只表示“该类代码路径存在”，不表示已从这个 OS 版本反汇编出确切偏移。

| 块 | 寄存器宏 | 偏移 (BASE_IDX) | Linux 来源行 | 用途 | Apple 静态可见 |
|---|---|---|---|---|---|
| VCPU | `mmUVD_STATUS` | 0x0080 (1) | offset:797 | VCPU 报告/忙/空闲 (`UVD_STATUS__UVD_BUSY` 等) | 是（VCN3HWEngine/VCN2 通道 init 路径） |
| VCPU | `mmUVD_VCPU_CNTL` | 0x0156 (1) | 1105 | `CLK_EN`/`BLK_RST` 复位释放 | 是 |
| VCPU | `mmUVD_MASTINT_EN` | 0x00a1 (1) | 863 | `VCPU_EN` 中断总开关 | 是 |
| VCPU | `mmUVD_SOFT_RESET` | 0x0084 (1) | 805 | LMI soft reset | 是 |
| VCPU | `mmUVD_POWER_STATUS` | 0x0004 (1) | 667 | 静态/动态电源门控状态 | 是 |
| VCPU | `mmUVD_CONTEXT_ID` | 0x00a7 (1) | 875 | 上下文 id | 是 |
| VCPU | `mmUVD_GPCOM_VCPU_CMD/DATA0/DATA1` | 0x008f/0x0090/0x0091 | 827/829/831 | VCPU mailbox 命令 | 是（ring test 用） |
| VCPU | `mmUVD_NO_OP` | 0x00a9 | 879 | 填充 NOP | 是 |
| 解码 ring | `mmUVD_RBC_RB_CNTL` | 0x02de (1) | 1169 | RB_BUFSZ/BLKSZ/NO_FETCH/NO_UPDATE/RPTR_WR_EN | 是（`AMDVCN2DecRing::init/write`） |
| 解码 ring | `mmUVD_RBC_RB_RPTR` / `RBC_RB_WPTR` | 0x02e0/0x02e1 (1) | 1173/1175 | 读/写指针 | 是 |
| 解码 ring | `mmUVD_RBC_RB_WPTR_CNTL` | 0x02e6 | 1183 | WPTR 延迟 | 是 |
| 解码 ring | `mmUVD_RBC_RB_RPTR_ADDR` | 0x02df | 1171 | RPTR 写回地址（高 32 位右移 2） | 是 |
| 解码 ring | `mmUVD_RBC_IB_SIZE` | 0x02dc | 1165 | IB 大小 | 是 |
| 解码 ring | `mmUVD_LMI_RBC_RB_64BIT_BAR_LOW/HIGH` | 0x0432/0x0433 (1) | 1263/1265 | ring 基址 | 是 |
| 解码 ring | `mmUVD_LMI_RBC_IB_64BIT_BAR_LOW/HIGH` | 0x0434/0x0435 | 1267/1269 | IB 基址 | 是 |
| 解码 ring | `mmUVD_LMI_RBC_RB_VMID` / `IB_VMID` | 0x04b0/0x04b1 | 1485/1487 | VMID | 是 |
| 解码 ring | `mmUVD_GP_SCRATCH8` | 0x00e6 | 999 | ring test 暂存 | 是 |
| 编码 ring | `mmUVD_RB_BASE_LO/HI`, `RB_SIZE`, `RB_RPTR`, `RB_WPTR` | 0x00aa/0x00ab/0x00ac/0x00ad/0x00ae (1) | 881-889 | GP 编码 ring | 是（`AMDVCN2EncRing`） |
| 编码 ring | `mmUVD_RB_BASE_LO2/HI2`, `RB_SIZE2`, `RB_RPTR2`, `RB_WPTR2` | 0x00af-0x00b3 (1) | 891-899 | LLQ 编码 ring | 是（`AMDVCN2EncLLQRing` 存在） |
| LMI | `mmUVD_LMI_CTRL` / `LMI_CTRL2` | 0x04a8 (1) / 0x04a6 | 1473/1469 | 缓存/仲裁控制 | 是 |
| LMI | `mmUVD_LMI_VCPU_CACHE_64BIT_BAR_LOW/HIGH` | 0x043c/0x043d | 1283/1285 | VCPU 固件缓存窗口 | 是 |
| LMI | `mmUVD_VCPU_CACHE_OFFSET0/SIZE0` | 0x0140/0x0141 | 1061/1063 | 固件窗口 | 是 |
| LMI | `mmUVD_LMI_VCPU_CACHE1_*`, `VCPU_CACHE_OFFSET1/SIZE1` | 0x0468-0x0469 / 0x0142/0x0143 | 1355-1357/1065/1067 | stack 窗口 | 是 |
| LMI | `mmUVD_LMI_VCPU_CACHE2_*`, `VCPU_CACHE_OFFSET2/SIZE2` | 0x046c-0x046d / 0x0144/0x0145 | 1363-1365/1069/1071 | context 窗口 | 是 |
| LMI | `mmUVD_LMI_VCPU_NC0_64BIT_BAR_LOW/HIGH` | 0x0438/0x0439 | 1275/1277 | fw_shared 非缓存窗口 | 是 |
| LMI | `mmUVD_VCPU_NONCACHE_OFFSET0/SIZE0` | 0x0152/0x0153 | 1097/1099 | fw_shared 窗口 | 是 |
| 全局 | `mmUVD_GFX10_ADDR_CONFIG` | 0x004a (1) | 759 | GB_ADDR_CONFIG | 是 |
| 时钟门控 | `mmUVD_CGC_CTRL/GATE`, `mmUVD_SUVD_CGC_GATE/CTRL` | 0x008a/0x0088/0x008c/0x008e | 817/813/821/825 | SW 时钟门控 | 是 |
| 电源门控 | `mmUVD_PGFSM_CONFIG/STATUS` | 0x0000/0x0001 | 663/665 | 静态 PGFSM | 是 |
| 动态电源 | `mmUVD_DPG_LMA_CTL/DATA/MASK`, `mmUVD_DPG_PAUSE` | 0x0011/0x0012/0x0013/0x0014 | 685/687/689/691 | DPG 间接 SRAM / 暂停 | 是 |
| 动态电源 | `mmUVD_RB_ARB_CTRL` | 0x00c6 | 937 | VCPU 访问解锁 | 是 |
| 中断 | `mmUVD_MASTINT_EN`（VCPU_EN） + IH src ids | — | vcn_v3_0.c:2330-2346 | DEC/ENC GP/LLQ 三种 source | 是（`enableTimestampInterrupt` 在 VCNHWEngine） |

> 以上是**核心只读参考**，不是可写入白名单。Phase 1 只允许“读寄存器 + 记录”，任何
> 写都需要总指挥批准、列白名单、写回读验证与回滚。

### 6.4 Linux amdgpu 参考位置

（本阶段下载副本 `build/re/linux-ref/vcn_v3_0.c`，行号指该副本；上游
`drivers/gpu/drm/amd/amdgpu/vcn_v3_0.c`。`amdgpu_vcn.c` 来自 websearch，未落地。）

| 函数/文件 | 作用（一句话） |
|---|---|
| `vcn_v3_0_early_init` (`vcn_v3_0.c:127`) | 设置 ring/irq 函数，按 VCN 版本设定 encoder ring 数（3.1.1 = 2） |
| `vcn_v3_0_sw_init` (`vcn_v3_0.c:174`) | `amdgpu_vcn_sw_init`、PSP ucode 设置、ring 初始化、IRQ id、fw_shared 标志（3.1.1 → smu_interface_type=1） |
| `amdgpu_vcn_early_init` / `amdgpu_vcn_sw_init` / `amdgpu_vcn_setup_ucode`（`amdgpu_vcn.c`） | 选择 `yellow_carp_vcn.bin`（按 IP 3.1.1），为 PSP 登记 `AMDGPU_UCODE_ID_VCN`（+VCN1） |
| `vcn_v3_0_mc_resume` (`vcn_v3_0.c:531`) | 给 VCN 内存控制器写 VCPU cache0/1/2 与 fw_shared 窗口基址/大小 |
| `vcn_v3_0_start` (`vcn_v3_0.c:1204`) | 解除电源门控/时钟门控，释放 VCPU 复位，等 `UVD_STATUS` VCPU 报告，初始化 RBC/ENC ring 寄存器 |
| `vcn_v3_0_stop` (`vcn_v3_0.c:1643`) | 对称停机，等 `UVD_STATUS__IDLE` |
| `vcn_v3_0_hw_init` (`vcn_v3_0.c:366`) | 调用 ring test（dec/enc）并设置 scheduler ready |
| `vcn_v3_0_dec_ring_*` / `vcn_v3_0_enc_ring_*` (`vcn_v3_0.c:1814-2185`) | 解码/编码 ring 的 rptr/wptr、doorbell、ring funcs |
| `vcn_v3_0_set_irq_funcs` / `vcn_v3_0_process_interrupt` (`vcn_v3_0.c:2309-2365`) | 按 IH client id（VCN/VCN1）与 src id（SYSTEM_MESSAGE / ENC_GP / ENC_LLQ）推进 fence |
| `amdgpu_vcn_dec_ring_test_ib` / `amdgpu_vcn_enc_ring_test_ib`（`amdgpu_vcn.c`） | 用 create/destroy session 消息做 ring IB 测试 |
| `amdgpu_vcn_setup_ucode`（`amdgpu_vcn.c`） | PSP 路径登记 VCN fw 到 `adev->firmware.ucode[]` |
| PSP：`psp_v13_0_init_microcode`（`psp_v13_0.c`，websearch） | 13.0.x / Yellow Carp 的 `yellow_carp_toc.bin`、`yellow_carp_ta.bin` 名字 |
| 中断/fence：`amdgpu_fence_process`、`amdgpu_ring_init`（amdgpu core） | VCN IRQ → fence → job 完成；ring 与 fence 属于 amdgpu 公共层 |
| 固件加载：`amdgpu_ucode_request`（`amdgpu_ucode.c`） | 读 `amdgpu/<prefix>.bin`、校验 `common_firmware_header` |
| IP 版本来源：`amdgpu_discovery.c`（本机探测已经有表） | 从 discovery 表读 VCN 3.1.1；Apple 的 `_vcn_hwip_to_fw_name_mapping` 只是版本→名字表 |

**本芯片在 Linux 下走哪条路径**：`IP_VERSION(3,1,1)` → `amdgpu_vcn.c` 选
`FIRMWARE_YELLOW_CARP` → `vcn_v3_0_ip_block` / `vcn_v3_0.c`（不是 `vcn_v2_*`，也
没有独立 `vcn_v3_1.c`；`using_unified_queue` 只在 `>= 4.0.0` 为真，3.1.1 用
dec ring + 2 个 enc ring）。这是 websearch 读到的 `amdgpu_vcn.c` 与本地
`vcn_v3_0.c` 行为（`vcn_v3_0.c:279-282`、`366`、`1204`）互相印证的。

### 6.5 Apple 驱动符号与路径

静态(本机)确认（`build/re/AMDRadeonX6000`，macOS 26.7.4 / 25G429）：

- VCN 引擎类：`AMDRadeonX6000_AMDVCN3HWEngine`（有
  `initHardware`、`allocateHWRings`、`allocateHWChannels`、`releaseHardware`、
  `isIdle`、`dumpEngineHangState` 等符号）；`AMDVCN2HWEngine` 也存在（另一类）。
- 通道/ring 类：`AMDRadeonX6000_AMDVCN2DecChannel`、
  `AMDVCN2EncChannel`、`AMDVCN2DecRing`、`AMDVCN2EncRing`、
  `AMDVCN2EncLLQChannel`、`AMDVCN2EncLLQRing`；其中
  `AMDVCN2EncChannel::allocateMemoryResources` @ `0xbe4ae62`（nm 当前地址）、
  `AMDVCN2DecChannel::allocateMemoryResources` @ `0xbe4be90`。
- `AMDRadeonX6000_AMDVCN3UnifiedChannel` / `AMDVCN3UnifiedRing` 的类名与
  `site.*` 字符串存在（`strings`），但运行态的 `IOKitDiagnostics` `Classes` 计数为
  **0**（3ftp-b，`docs/JOURNAL.md:73517`）；`AMDVCN2EncChannel` 3、
  `AMDVCN2EncRing` 2、`AMDVCN2DecChannel` 2、`AMDVCN2EncLLQ*` 2。**Unified = 0
  对 VCN 3.1.1 是正常且符合 Linux 的**（3.1.1 根本没有 unified queue；unified
  仅 VCN4+），所以它不是缺口；不要再把它当阻塞点。
- `AMDNavi21Hardware::allocateHWEngines` @ `0xbe51154`（nm；JOURNAL 3ftp-b 的旧
  构建地址为 `0xbe510b8`）：分配 PM4、SDMA×2(+2)、VCN3HWEngine×2（写入 `+0x3f0`、
  `+0x3f8`，无 capability 门），由 `AMDHardware::initializeHWEngines` @ `0xbe2fcb8`
  遍历 slot 0..0xa 调 `vt[0x118]`。
- `AMDGraphicsAccelerator::configureDevice` @ `0xbdc3e56`（nm，本机 25G429）：
  查找 `MM_EnableHEVCDecode` / `MM_EnableHEVCEncode`（字符串文件偏移
  `0x102e68`/`0x102e7c`）并发布 `IOGVAHEVCDecode/IOGVAHEVCEncode`；H.264 的
  `IOGVACodec`（`0x102c92`）分支不可达（3gva-b，`configureDevice` 的
  `0x1eb4==5` 永假）。
  **3gva 的“两个布尔属性缺口”是否仍成立**：
  - 静态上仍是缺口：属性由 plist/设备树提供，Apple 没给 `0x1681` 提供；
  - 但代码上已由本仓库的 `-rbgpuhevc` 补上（`RembrandtGPUPeer.cpp:1617-1655`，
    在 IOPCIDevice 上设置两个 OSBoolean，读回 `hevc_gate`）；
  - 实测（3bdp，`docs/JOURNAL.md:74824`）：`hevc_gate=1`，`IOGVAHEVCDecode/Encode`="1"，
    `VTIsHardwareDecodeSupported` HEVC YES，2 个硬件 HEVC encoder 被列出，但
    hardware-required HEVC compression session 仍 `-12903`。**所以“两个布尔”
    不是充分条件，已不再是主要缺口；充分条件缺的是 VCN 固件/引擎真正可用。**
  - `-rbgpuhevc` 已从 board 默认表移除（`rb_defaults.h:401-403`），需要显式
    opt-in；不要默认开启（3bnd-gz：无 VCN 支持时对外宣称 HEVC 会让应用走失败
    路径，3gva 的风险 2）。
- 固件加载相关符号/字符串（本机 HWLibs）：见 §6.2.3；关键地址：
  `populateFirmwareDirectory` 0xc273c30、`AMDFirmwareDirectory::getFirmware`
  0xc31cab0、`AmdTtlServices::getFirmware` 0xc31efb0、`cosReadFirmware` 0xc320440、
  `AMDFirmware::createFirmware` 0xc31cba0、`deviceTypeTable` 0xc77cba0、
  `_vcn_hwip_to_fw_name_mapping` 0xc7c05c0/0xc7c0610。
- 2cc stub：`src/plugin/kern_start.cpp:5651-5659`（`hooked_vcn2enc_alloc_2cc`
  永远返回 true）并在 `kern_start.cpp:26047-26056` 无条件路由到
  `AMDVCN2EncChannel::allocateMemoryResources`。它**掩盖**了固件缺失时 encode
  通道分配失败的根因；修复固件后应重新评估是否移除（见决策门）。

### 6.6 决策门（硬性交付）

#### 路线 A：启用 Apple 现有 AMDRadeonX6000 VCN 栈

需要：
1. **补齐/注入 `ativvaxy_vcn3_1.dat`**：从 linux-firmware 取
   `amdgpu/yellow_carp_vcn.bin`，按 `common_firmware_header` 切出
   `ucode_array_offset_bytes..+ucode_size_bytes`（16 字节前缀 + `$PS1`）。
   通过插件 hook `AMDFirmwareDirectory::getFirmware`（或
   `AmdTtlServices::getFirmware`）返回合成 `AMDFirmware`；或
   `putFirmware(9, fw)` 注入到目录。**不是文件系统路径**，必须 hook/注入。
   预期效果：`HWLibs: Firmware ativvaxy_vcn3_1.dat not found` 消失，
   `_engine_*_set_fw_entry_info` 成功，PSP 收到 VCN 镜像。
   风险：hook 在启动早期；`AMDFirmware` 对象生命周期/内存布局要对；
   PSP 签名与 Apple 的加载路径兼容性未证；VCN 3.1 固件是否被 Apple PSP 接受
   未证。工作量：固件准备 0.5 天 + 注入 hook 1–2 天 + 1–2 次用户实机验证。
2. **撤销/有条件保留 2cc stub**：固件注入后让真实的
   `AMDVCN2EncChannel::allocateMemoryResources` 跑一次，观察是否还失败。
   预期效果：确认固件缺失是否就是 2cc 的根因；若通道分配成功，Apple 的 VCN
   encode 通道和 ring 就能建立。风险：若仍失败，可能回退到 2cc 才不阻塞显示/
   Metal（2cc 当初就是为此）。工作量：0.5 天 + 1 次实机。
3. **保留 `-rbgpuhevc` 的 HEVC 能力发布**：在 VCN 固件可用后再打开，验证
   `VTIsHardwareDecodeSupported` 与 hardware-required HEVC session 是否从
   `-12903` 变为可创建/可编码。预期效果：AppleGVA 能看到真实硬件 HEVC 解码器/
   编码器；风险：见 3gva 的 caution（advertising 不是 working；失败会阻断软件回退）。
   工作量：0.5 天 + 1 次实机。
4. **`AMDRadeonVADriver2` / IODVDBundleName**：3gva 记录 `IODVDBundleName` 缺失；
   VCN 固件可用后需静态核对 `configureDevice` 是否只发布 IOGVA* 键、VA 驱动 bundle
   如何加载（`AMDRadeonVADriver2.bundle` 在盘上存在）。这是 VideoToolbox 真正
   `VTCompressionSessionCreate` 成功所需的用户态插件，属于路线 A 的后续项。
   工作量：1–2 天静态 + 1 次实机。
5. **不需要**：自写 VCN 寄存器/ring/PSP 代码；`AMDVCN3UnifiedChannel` 不用管
   （VCN 3.1.1 没有 unified queue）。

路线 A 预期收益：复用 Apple 已有的 VCN3 引擎、`AMDVCN2*Channel/Ring`、fence/IRQ
与 `AMDRadeonX6000` 视频路径；Linux 的 `vcn_v3_0.c` 表明同一份固件与寄存器集合
在 3.1.1 上是标准配置。旁证（非本仓库验证）：JOURNAL 3ftp 提到 660m-Metal 声称
VCN 3.1 解码可用、编码不可用；本阶段 websearch 也看到 660m-Metal 的
`fw-extract.py` 明确按同一布局切 `yellow_carp_vcn.bin` 并以
`ativvaxy_vcn3_1.dat` 提供给 HWLibs。**这仍只是旁证，没在本机验证。**

#### 路线 B：自写 VCN 栈（不推荐）

需要：
- PSP 固件加载与 TMR/内存布局：Linux 的 `amdgpu_ucode.c` / `psp_v13_0.c` /
  `amdgpu_vcn.c`（`AMDGPU_UCODE_ID_VCN` / `VCN1` 等）已实现，但移植到本仓库意味着
  重写 `/Library` kext 无法触达的内核路径、内存分配、GPF/PSP 命令框、fence；
- VCN 寄存器 bring-up（§6.3 的 UVD 块）、RBC 解码 ring、ENC/LLQ 编码 ring、
  doorbell、IH 中断/fence、fw_shared 共享内存、`UVD_STATUS` 等；
- 视频命令格式（VCN 消息/IB、create/destroy session、解码/编码帧缓冲、DPB、
  rate control 等）和 VideoToolbox 接入（用户态 VA driver / AppleGVA 集成）。
这是一个 Linux `vcn_v3_0.c`（~2400 行）+ `amdgpu_vcn.c` + amdgpu 公共
ring/fence/BO 子系统的重写量；本仓库目前只有只读探测和显示/DAL 经验，没有
VCN 内存管理/提交框架。工作量：数月；风险：高（PSP 固件加载、命令格式、
Device VM 权限、中断与死锁、可能摧毁已工作的显示/加速路径）。
只有路线 A 被证明不可行（例如 PSP 拒绝给非 Apple-signed 镜像供电/验证）才考虑 B。

#### 结论与推荐路线

**推荐路线 A（启用 Apple 现有 VCN 栈），先做 Phase 1 的“固件注入 + 验证”。**
依据：
- 本芯片的 VCN 3.1.1 是 Apple 已实现的 VCN3 家族（`AMDVCN3HWEngine` 2 个、
  `AMDVCN2Dec/EncChannel/Ring` 已实例化），并且 Apple 的 hwip 表把 (3,1) 明确
  映射到 `ativvaxy_vcn3_1.dat`；只有该固件缺失（不是代码缺失）。
- Apple HWLibs 的 `AMDFirmwareDirectory` 是内存表且对 0x1681 取默认 type 9（没有
  任何条目）——缺的是固件数据和一次注入 hook，不是重新实现引擎。
- 历史实测证明 AppleGVA 机器门已过、`-rbgpuhevc` 已能把 HEVC 解码标成 YES 并列出
  2 个硬件 encoder；失败点是 hardware-required session 的 `-12903`，与 VCN 未真正
  初始化/固件缺失一致，而不是 VideoToolbox 上层门。
- 2cc stub 掩盖了 encode 通道分配失败；修复固件后必须先重测它。

最小验证实验（Phase 1 第一件事，需用户实机）：
1) 取 `yellow_carp_vcn.bin` 切 PSP 镜像，记录 sha256；
2) 插件里对 `AMDFirmwareDirectory::getFirmware` 加只针对 `ativvaxy_vcn3_1.dat`
   的注入（opt-in boot token，默认关闭）；
3) 只读启动后检查 `log show` 是否仍有两条 `ativvaxy_vcn3_1.dat` 日志，并读取
   `UVD_STATUS` / `UVD_POWER_STATUS`（§6.3 行）看 VCPU 是否起动；
4) 再在 `-rbgpuhevc` 下用 `vtcaps`/`VTCopyVideoEncoderList` 看 hardware HEVC
   session 是否从 `-12903` 变化。
若第 3 步 UVD_STATUS 仍不动或 PSP 拒绝该镜像，才转入路线 B 的评估。

### 6.7 未知清单与风险表

| 项 | 现状 | 如何闭合 / 风险 |
|---|---|---|
| `yellow_carp_vcn.bin` 来源与 sha256 | 仓库 `third_party/amd-fw` 没有该文件；未下载 | Phase 1 从 linux-firmware 固定 commit 取，写 sha256/大小；`LICENSE.amdgpu` 要求随附许可、禁反汇编 |
| 0x1681 firmware device type = 9 | 静态：构造默认 9、`deviceTypeTable` 无 0x1681 | 若 hook `getFirmware` 则不需要；若 `putFirmware` 需确认 type 9；实机 log 已有 “deviceId 0x1681” 为旁证 |
| PSP 是否接受 Linux 签名 VCN 镜像 | 未证 | Phase 1 注入后只读观察 PSP 响应/日志；失败则考虑路线 B 或确认需要 Apple 签名固件 |
| 缺 VCN 固件是否导致 `allocateMemoryResources` 失败（2cc） | JOURNAL 3ftp 2cc 注释，未做对照 | 注入固件后移除/关闭 2cc stub 重测；风险：可能重新阻塞 bring-up |
| `-rbgpuhevc` 后 HEVC session `-12903` 的精确失败点 | 3bdp 实测；未定位是 firmware/VA/encoder | 固件可用后重测；静态看 `AMDRadeonVADriver2` 与 `configureDevice` 的 capability dict |
| `AMDRadeonVADriver2` / `IODVDBundleName` | 3gva 静态/实测缺失 | 固件后静态读用户态 bundle 依赖；Phase 4 处理 |
| `AMDVCN3UnifiedChannel=0` | 3ftp-b 实测 0 | **不是缺口**：VCN 3.1.1 Linux 无 unified queue（>=4.0.0 才有）；不要再追 |
| `AMDVCN3HWEngine` 是否真正调用 VCN3.1 的 fw/register 路径 | 有类符号与 allocate，未逐步反汇编 | Phase 1 在 hook 注入后加只读寄存器检查 |
| Apple `AMDGraphicsAccelerator::configureDevice` H.264 门 | 3gva-b：`+0x1eb4==5` 永假 | 接受 H.264 encode 广告不可达；HEVC 是唯一 lever；不为此改源码 |
| 固件文件体积/内存/VRAM | 未测量 | 预计 <1 MB（vcn3 内嵌 547 KB）；Phase 1 记录大小，UMA 2 GB 风险低 |
| 许可 | `LICENSE.amdgpu`：仅二进制再分发、禁逆向 | 代码只做字节搬运/偏移，不反汇编固件；随附许可文本 |
| Phase 1 需要的寄存器写白名单（先列出，不做） | 无写 | 若只读验证不足，Linux `vcn_v3_0_start` 的写集：`UVD_POWER_STATUS`、`UVD_VCPU_CNTL`、`UVD_MASTINT_EN`、`UVD_RBC_RB_CNTL/RPTR/WPTR`、`UVD_RB_*`、`UVD_LMI_*`、`UVD_CGC_*`、`UVD_PGFSM_*`（见 §6.3）；每项需批准与回滚 |
| 实机命令 | 本阶段不需要 | Phase 1 用户命令（只读）：`log show --last boot | grep ativvaxy_vcn3_1`、`ioreg -rl -c AMDRadeonX6000_AMDVCN3HWEngine`、`build/out/vtcaps`（需用户运行） |

### 6.8 证据边界

- **本阶段静态/构建证据**：
  - 本机 25G429 `SystemKernelExtensions.kc` 提取物（`build/re/AMDRadeonX6000*`）
    的符号、字符串、反汇编（HWLibs `populateFirmwareDirectory`、固件目录、
    `_vcn_hwip_to_fw_name_mapping`、`deviceTypeTable`、`getFirmware` 失败路径）；
  - `build/re/linux-ref/vcn_3_0_0_offset.h` 与 `vcn_v3_0.c` 的寄存器定义/函数；
  - websearch 读到的 upstream `amdgpu_vcn.c` / `psp_v13_0.c` 片段（未落盘）；
  - `make hosttest` 基线通过。
- **历史实机（JOURNAL，非本阶段）**：VCN 3.1.1 discovery 读数（line 20-26）、
  缺固件日志（12956-12957）、引擎/通道计数（73505-73525）、3gva/3ftp 的
  AppleGVA/VideoToolbox 读数、3bdp 的 `-rbgpuhevc` 读数（74824）、2cc（417-418）。
- **未做/未证**：没有编译改动、没有加载 kext、没有寄存器读写、没有实机启动；
  未读 NootedRed/NootRX；未验证固件注入、PSP 接收、HEVC session 恢复；所有
  “预期效果”均为待验证假设，不是结论。

## 7. 子代理结论

- 是否达成阶段目标：是（VCN IP = 3.1.1；固件对应关系与 Apple 加载路径静态定位；
  寄存器表、Linux 参考、Apple 符号、决策门、未知清单齐备）。
- 是否可进入下一阶段：可以进入 Phase 1（路线 A），前提是总指挥接受
  “固件注入 + 保留 2cc 可回退”的最小实验设计。
- 子代理签名/日期：vcn-p0，2026-12-30。
