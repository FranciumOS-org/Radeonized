# VCN Phase 1d 只读状态探针报告（vcn-p1d）

> 只读研究/实现。分支 `wujie14-680m`，基线 HEAD `a26aa2a`（`git rev-parse --short HEAD`
> 确认）。本报告区分“子代理构建/静态证据”与“用户实机观测”；本阶段没有新的实机
> 读数，未写任何硬件寄存器（除只读路径本身不写任何寄存器），未 sudo、未装/卸 kext、
> 未改 boot-args、未重启、未 push。

## 1. 任务与阶段

- 阶段：VCN Phase 1d（硬件侧只读状态探针：证明 PSP 是否接受 `ativvaxy_vcn3_1.dat`、
  VCN VCPU 是否起动）
- 基线提交：`a26aa2a`
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p0-hardware-report.md`、
  `docs/local/vcn-p0-acceptance.md`、`docs/local/vcn-p1-report.md`、
  `docs/local/vcn-p1-acceptance.md`、`docs/local/vcn-p1c-boot-check-report.md`、
  `docs/local/vcn-p1c-acceptance.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_vcn_stat.h` | 新增：VCN 3.1 只读寄存器偏移/位定义与纯解码（verdict） | 否（纯常量/解码） |
| `src/common/rb_discovery.h` | 新增 `RB_HWID_VCN 12` | 否 |
| `src/plugin/kern_start.cpp` | 新增 opt-in `-rbgpuvcnstat` 采样器：经 `g_hw.rreg` 只读 6 个 VCN 状态寄存器并发布诊断键 | 只读；无写 |
| `tools/hosttest/vcn_stat_test.c` | 新增：偏移/位解码/verdict hosttest | 否 |
| `tools/hosttest/hosttest.c` | 注册 `vcn_stat_tests()`；真实 discovery 表增加 VCN 基址/`rb_disc_reg` 校验 | 否 |
| `Makefile` | hosttest 源列表加入 `vcn_stat_test.c` | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1d` 条目（单独提交） | 否 |
| `docs/local/vcn-p1d-report.md` | 本报告（不提交） | 否 |

明确未做：未改 2cc stub、`-rbgpuhevc`、`rb_defaults.h` 默认表、显示路径、1440 合同；
未新增任何 VCN 写路径；未安装/加载 kext；未提交 `docs/local` 报告、`third_party/`、
`build*/`、`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`、`tools/__pycache__/`。

## 3. 实现说明

### 3.1 VCN 实例基址与只读寄存器（证据）

**VCN 实例基址不是猜测**：本机 IP discovery 表的捕获就是仓库内
`tests/data/rembrandt-680m-tufa15.bin`（JOURNAL 2EF 明确记录它是“this machine's own
IP discovery table”，`build/out/rbdump` 可复现）。本阶段运行：

```text
$ env -u DYLD_INSERT_LIBRARIES ./build/out/rbdump tests/data/rembrandt-680m-tufa15.bin
UVD/VCN      12    0  3.1.1.0     0x7800 0x7e00 0x2403000
```

- `hw_id=12`（`RB_HWID_VCN`，`rb_hwid_name` 返回 `UVD/VCN`；`rb_discovery.h` 新增该常量）
- `inst=0`，版本 `3.1.1.0`
- bases（dword）：`base[0]=0x7800`、**`base[1]=0x7e00`**、`base[2]=0x2403000`

Linux 的 `SOC15_REG_OFFSET(VCN, i, mmUVD_*)` 语义是
`adev->reg_offset[VCN_HWIP][i][BASE_IDX] + mmUVD_*`（dword；这个项目已有的
`rb_disc_reg()` 正是 `ip->base[base_idx] + reg`，见 `src/common/rb_discovery.c:283-295`；
`docs/linux-ref/vcn_3_0_0_offset.h` 中下列寄存器都是 `_BASE_IDX 1`）。因此 BAR5 字节
偏移为 `(0x7e00 + offset) * 4`：

| 寄存器宏（Linux） | offset (BASE_IDX 1) | Linux 行号 | 绝对 dword | BAR5 字节偏移 |
|---|---:|---:|---:|---:|
| `mmUVD_POWER_STATUS` | 0x0004 | 667/668 | 0x7e04 | 0x1f810 |
| `mmUVD_GFX10_ADDR_CONFIG` | 0x004a | 759/760 | 0x7e4a | 0x1f928 |
| `mmUVD_STATUS` | 0x0080 | 797/798 | 0x7e80 | 0x1fa00 |
| `mmUVD_SOFT_RESET` | 0x0084 | 805/806 | 0x7e84 | 0x1fa10 |
| `mmUVD_MASTINT_EN` | 0x00a1 | 863/864 | 0x7ea1 | 0x1fa84 |
| `mmUVD_VCPU_CNTL` | 0x0156 | 1105/1106 | 0x7f56 | 0x1fd58 |

所有目标都在 512 KiB BAR5 内（最高字节 0x1fd5c），且代码还会检查 `g_hw.mmio_len`
（Apple 的 window limit），超出就以拒绝码 2 退出。执行 `hosttest` 时，真实 discovery
表的用例也会校验 `rb_disc_find(VCN,0) == 3.1.1`、`base[1]==0x7e00` 以及
`rb_disc_reg(..., mmUVD_STATUS) == 0x7e80`。

位定义来自 Linux `vcn_3_0_0_sh_mask.h` / `amdgpu_vcn.h`（复制在
`src/common/rb_vcn_stat.h` 顶部注释，含每个宏）：
- `UVD_STATUS`：`RBC_BUSY` bit0 (0x1)，`VCPU_REPORT` bits[7:1] (0xfe，shift 1)，
  `RBC_ACCESS_GPCOM` bit16，`SYS_GPCOM_REQ` bit31；`UVD_STATUS__IDLE = 0x2`、
  `UVD_STATUS__UVD_BUSY = 0x4`（Linux `vcn_v3_0_start` 等
  `(status & 0x7) == 0x2`，即 VCPU report idle 且 busy 清零）。
- `UVD_POWER_STATUS`：状态 bits[1:0] (0x3)、`PG_MODE` bit2、`CG_MODE` bits[5:4]、
  `PG_EN` bit8、`STALL_DPG_POWER_UP` bit31；Linux 静态上电路径写
  `TILES_OFF = 0x1`。
- `UVD_VCPU_CNTL`：`CLK_EN` bit9 (0x200)、`BLK_RST` bit28 (0x10000000)、
  `RUNSTALL` bit29 (0x20000000)。Linux start 顺序：`CLK_EN` 置 1 → 释放 `BLK_RST`。
- `UVD_MASTINT_EN`：`VCPU_EN` bit1 (0x2)。
- `UVD_SOFT_RESET`：`RBC` bit0、`LBSI` bit1、`LMI` bit2、`VCPU` bit3、`UDEC` bit4、
  `CXW` bit6。

### 3.2 只读通道与安全性

- **不新增 MMIO 映射**：插件已经在 `slot_internal_sw_init` 中通过 Apple 的 CGS
  访问器填充 `g_hw.rreg`（`smu13HwRreg`，`src/plugin/kern_start.cpp:586-596, 788-795`）。
  本探针复用同一只读通道，只对 6 个固定 dword 做 `rreg`，没有任何 `wreg` 调用，
  也没有 VCN 控制寄存器写路径。这符合 probe 规则中“只读”的约束。
- **时序**：采样只在 `rbgpu_hwlibs_patched()` 为 1（`processHWLibs()` 已跑完并打上
  HWLibs patch）之后进行；此前只发布 `vcnst_wait=1`。`rbgpu_dmub_refresh()`（peer 的
  刷新线程）调用 `rbgpu_vcnstat_tick()` 做一次 arm，随后由自己的 2 秒 `thread_call`
  周期采样（不依赖日志/旋钮）。这样既能捕捉加速器启动后的状态，也保留“采样时刻
  仍未启动”的记录；采样不会写寄存器，也不进入 VCN 中断或 ring。
- **拒绝码**：`vcnst_refusal` 0=正常；1=没有 `g_hw.rreg` 通道；2=地址越出 MMIO
  window；3=采样 `thread_call_allocate` 失败。失败只发布键并 `rbgpu_log`，不 panic。
- **诊断键**（`RBGPUDiag`，`RembrandtGPUPeer`）：`vcnst_on`、`vcnst_refusal`、
  `vcnst_base`、`vcnst_wait`、`vcnst_samples`、`vcnst_status`、`vcnst_power`、
  `vcnst_vcpucntl`、`vcnst_mastint`、`vcnst_softrst`、`vcnst_addrconfig`、
  `vcnst_verdict`。`vcnst_samples` 每 2 秒增加（rule 31 的单调证明，避免只看到
  陈旧快照）。
- **token**：新增 opt-in `-rbgpuvcnstat`（默认关闭；不在 `rb_defaults.h`；未加默认表）。
  手动 token 扫描：仓库内现有 256 个 `-rbgpu*` token，`-rbgpuvcnstat` 只与
  `-rbgpuvcnfw` 共享字符串前缀 `-rbgpuvcn`，二者互不为完整 token 前缀；内核参数解析
  按完整 token 精确匹配（rule 30）。无默认行为变化。
- **verdict**（`rb_vcn_stat_verdict`）：
  - 0 = NONE（尚未采样）
  - 1 = UNREADABLE（status 或 power 读成 0xffffffff）
  - 2 = OFF（status==0 且 power==0；门控/未启动，不必然等于失败）
  - 3 = BUSY（`UVD_STATUS__UVD_BUSY` 置位）
  - 4 = VCPU_IDLE（`(status & 0x7) == UVD_STATUS__IDLE`，Linux start 的成功判据）
  - 5 = OTHER
  verdict 只描述寄存器读数，不是“解码功能成功”的声明。

### 3.3 明确未做

- 未写任何 VCN 寄存器（包括电源、VCPU 复位、ring/IB、中断），未触发 PSP 命令；
- 未改 2cc stub、`-rbgpuhevc`、默认 token 表、显示/1440 合同；
- 未安装/卸载 kext，未改 boot-args，未重启，未 push。

## 4. 构建与静态验证（子代理执行，非实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过：`hosttest: all passed`（新增 `vcn_stat` 20 条 ok；无 FAIL/error） |
| 真实表校验 | 同上（`tests/data/rembrandt-680m-tufa15.bin`） | 通过：`UVD/VCN 12 0 3.1.1.0`、`base[1]=0x7e00`、`rb_disc_reg(status)=0x7e80` |
| break-it 1 | `rb_vcn_stat.h` 禁用 `UVD_STATUS__UVD_BUSY` 分支 | 真实 `FAIL vcn_stat: status bit2 set is BUSY`、`FAIL ... busy bit wins over idle`（hosttest: 2 FAILED）；恢复后通过，无 `error:` |
| break-it 2 | 把 `VCPU_REPORT` shift 由 1 改 0 | 真实 `FAIL vcn_stat: UVD_STATUS fields decoded`、`FAIL ... VCPU_REPORT 1`（2 FAILED）；恢复后通过 |
| break-it 3 | 把 `RB_VCN_STAT_BASE1_DW` 由 0x7e00 改 0x7800 | 真实 `FAIL vcn_stat: VCN instance base[1] is 0x7e00`、`FAIL ... UVD_STATUS byte base...`、`FAIL ... VCPU_CNTL...`（3 FAILED）；恢复后通过 |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功；`build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` |
| 产物 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `8888C201-320D-3D17-B2A5-CB273C9557AF (x86_64)` |
| 产物 SHA-256 | `shasum -a 256 ...` | `239be863ed61986b6c418a92bd5f712990b2e645eff67ca1485f720d486da330` |
| 依赖检查 | `kmutil libraries -p build/out/RembrandtGPU.kext` | SystemKernelExtensions.kc 解析数 **0** |
| plist 检查 | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |
| 构建告警 | `make plugin` | 仅既有警告（`-Wsign-conversion`/`-Wshadow`）；无本改动新增 error |

## 5. 实机/用户验证（由用户执行，子代理未执行）

> 本阶段没有实机读数。下面是用户采集步骤与判读表；不要跳过 boot 身份确认。
> 用户若要验证“`-rbgpuvcnfw` 注入后 VCN 是否起动”，必须同时保留
> `-rbgpuvcnfw`（否则注入不发生，读数只反映默认 Apple 状态）。

### 5.1 构建、安装、UUID 核对（用户在自己的工作树）

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU
kmutil libraries -p build/out/RembrandtGPU.kext | grep -c SystemKernelExtensions.kc  # 期望 0
grep -c IOGraphicsFamily src/plugin/Info.plist                                      # 期望 0
sudo tools/efi.sh install
```

### 5.2 武装 token 并重启（用户执行，勿由助手执行）

```sh
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpuvcnstat
# 重启
```

重启后先确认本次 boot 与 token：

```sh
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnstat'
nvram rbgpu-boot; nvram rbgpu-safe
kmutil showloaded | grep -i com.rembrandtgpu
```

### 5.3 只读采集（无需 sudo；`/usr/bin/log` 用于避免 zsh 内建 `log`）

```sh
# 1) 探针与固件注入诊断键（数字为十进制）
ioreg -rl -c RembrandtGPUPeer | \
  grep -aoE '"(vcnst_[a-z]+|vcnfw_[a-z]+|armed|arm_why|hwlibs_gate_ok|hwlibs_gate_ms)" ?= ?[0-9]+' | sort -u

# 2) 确认采样器活着：隔 4 秒再读一次，vcnst_samples 应增加（约 +2）
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"vcnst_(samples|status|power|vcpucntl|mastint|softrst|verdict|refusal|wait)" ?= ?[0-9]+'

# 3) VCN 引擎/通道实例计数（应保持历史基线 2/2/3/2）
ioreg -l -w0 -c IOKitDiagnostics | tr ',' '\n' | grep -E 'AMDRadeonX6000_AMDVCN'

# 4) 显示合同（必须不回退）
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

说明：`vcnfw_*` 来自 `-rbgpuvcnfw` 注入；`vcnst_*` 来自本阶段探针。插件 `IOLog`
不会到达 `log show`（vcn-p1c 已实测），以 `RBGPUDiag` 为准。`RBGPUDiag` 的数值在
`ioreg` 中是十进制，NVRAM diag 表是十六进制（rule 26）；可用 `printf '0x%x\n' <值>`
转换后对照下面的位表。

### 5.4 预期读数表与判读

| 读数 | 期望/说明 |
|---|---|
| `vcnst_on` | 1：`-rbgpuvcnstat` 被解析且 boot 已武装；0 表示 token 未生效/未武装 |
| `vcnst_refusal` | 0=正常采样；1=没有 `g_hw.rreg`；2=地址超出 window；3=timer 分配失败 |
| `vcnst_base` | 32256（0x7e00）：VCN base[1]；如不符，先停止判读 |
| `vcnst_wait` | 0=processHWLibs 已跑完（采样开始）；1=尚未到达 |
| `vcnst_samples` | >0 且每 2 秒单调增加：采样器在跑（rule 31） |
| `vcnst_verdict` | 4=VCPU_IDLE（成功判据）；3=BUSY；2=OFF；1=UNREADABLE；5=OTHER；0=未采样 |
| `vcnst_status` | 最强成功：`(值 & 0x7) == 0x2`，即 bit1 `VCPU_REPORT` 置位、bit2 `UVD_BUSY` 清零；bit0 是 `RBC_BUSY` |
| `vcnst_power` | bits[1:0]=`UVD_POWER_STATUS`，bit2 `PG_MODE`，bits[5:4] `CG_MODE`，bit8 `PG_EN`，bit31 `STALL_DPG_POWER_UP`；Linux 上电态参考 `TILES_OFF=0x1` |
| `vcnst_vcpucntl` | 成功应有 `CLK_EN`（bit9，0x200）置位、`BLK_RST`（bit28，0x10000000）清零；`RUNSTALL` bit29 |
| `vcnst_mastint` | `VCPU_EN` bit1 (0x2)；Linux 在 VCPU 响应后置 1 |
| `vcnst_softrst` | `LMI` bit2 / `VCPU` bit3（及 RBC/LBSI/UDEC/CXW）应清零 |
| `vcnst_addrconfig` | 原始 `mmUVD_GFX10_ADDR_CONFIG`；可对照 GC 的 `GB_ADDR_CONFIG`（本机规则记录 0x242）作地址合理性旁证，不是成功判据 |
| `vcnfw_on/hooked/hits/refusal` | 保持 vcn-p1c 证据：`on=1 hooked=1 hits>0 refusal=0`，且 `log show` 不再出现两条缺失日志（但不把日志缺失当硬件成功证据） |
| `RBFBScaledActive`/`RBFBAmtrFlipPitchBad`/`RBFBReadbackOk` | 与基线一致（1440 合同未回退） |

**判读规则（本阶段）**：

1. **可判为“VCPU 已起动/已响应”的读数**：`vcnst_wait=0`、`vcnst_refusal=0`、
   `vcnst_samples>0`，且 `vcnst_verdict=4`（等价于 `vcnst_status & 0x7 == 0x2`，
   即 `UVD_STATUS__IDLE` / `VCPU_REPORT=1`、`UVD_BUSY=0`），并辅以
   `vcnst_vcpucntl` 的 `CLK_EN=1`/`BLK_RST=0`。这正是 Linux `vcn_v3_0_start`
   在释放 VCPU reset 后等待的条件（不等就报 “decode not responding”）。结合
   `vcnfw_hits=1` 与注入后不再报 firmware 缺失，支持“PSP 接受镜像、VCPU 起动”。
2. **仍不能判成功的情况**：
   - `vcnst_verdict=2`（status=power=0）或 `1`（all-ones）：VCN 可能仍被电源门控/
     未上电。Apple 可能懒加载 VCN（只在首个解码客户端请求时初始化），因此这**不一定**
     是 PSP 拒绝固件；只能记为“尚未证明启动”。下一步只读验证建议：在同一 boot
     保持采样器运行，记录一次用户级解码尝试（如 VideoToolbox/播放器）**之前**与
     **之后**的 `vcnst_*` 差异（该解码尝试需另案批准，且不要改 2cc/默认行为）。
   - `vcnst_verdict=3`（BUSY）：可能采样恰好撞上活动状态；隔 2 秒再读，记录趋势，
     不要单次判定。
   - `vcnst_wait=1` 或 `vcnst_samples` 不增长：说明采样器未运行或 HWLibs 未到达，
     先按 refusal/日志排查，不判为 VCN 状态。
3. **不要把寄存器读数当作视觉/功能成功**（rule 17/20/45）：即使 `VCPU_IDLE` 成立，
   也只证明引擎状态位；解码帧是否正确、VideoToolbox 是否选中硬件、是否真正输出
   图像仍需后续 Phase 3/4 的独立观测与对照。`vcnst_*` 不替代 `-rbgpuhevc` 或
   VideoToolbox session 测试。

### 5.5 回滚与收尾

```sh
sudo tools/efi.sh bootarg remove -rbgpuvcnstat -rbgpuvcnfw
# 重启
```

`-rbgpuvcnstat` 关闭时探针不采样、不安装 timer（仅在首次刷新时发布 off 键，不读
硬件寄存器）；`-rbgpuvcnfw` 关闭时注入 hook 不安装。若 EFI 配置异常：
`sudo tools/efi.sh restore`；或按既有 OpenCore 备份启动。**验证完成后请移除临时
token `-rbgpuvcnstat`（以及若不再需要的 `-rbgpuvcnfw`）并重启。**

## 6. 风险与遗留

- **未闭合**：本阶段仅提供只读采样实现与构建/静态证据；PSP 是否接受 Linux 签名镜像、
  VCPU 是否真的起动、以及 `-rbgpuvcnstat` 实机读数均需用户按 §5 执行后回报。
- **解释边界**：`vcnst_verdict` 只反映寄存器状态，不是视觉/解码功能成功；Apple 可能
  懒加载 VCN，`OFF` 读数不能单独当作固件拒绝的证据。下一步触发解码尝试前/后对比
  需要另案批准（不在本阶段执行）。
- **基址来源**：`0x7e00` 来自本机 discovery 捕获文件 `tests/data/rembrandt-680m-tufa15.bin`；
  探针发布 `vcnst_base`，若用户机表不同需按发现表调整（不猜测）。该表 VCN 为 3.1.1；
  其他版本/机型未验证。
- **构建工作区**：用户未提交的 `tools/modeset.m`、`.vscode/`、缓存目录未纳入提交。
- **回滚**：移除 token 并重启；无需重建 kext（token 关闭时探针不采样）。
- 需总指挥决定：是否以 `vcnst_verdict=4 + vcnst_refusal=0` 作为 Phase 1 硬件侧验收
  依据，以及后续触发解码尝试的只读 A/B 是否另案安排。

## 7. 子代理结论

- 是否达成阶段目标：是（确定 VCN 实例基址 0x7e00/BASE_IDX 1 证据；实现 opt-in
  只读 `-rbgpuvcnstat`；hosttest 20 条新增用例通过、3 项 break-it 有真实 FAIL；
  plugin 构建 UUID `8888C201-320D-3D17-B2A5-CB273C9557AF`，依赖检查通过）。
- 是否可进入下一阶段：等待用户实机只读采集（§5）后再由总指挥判定；本阶段不把
  构建/静态证据写成实机结论。
- 子代理签名/日期：vcn-p1d，2026-12-30。
