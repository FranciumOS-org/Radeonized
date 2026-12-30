# VCN Phase 1 `-rbgpuvcnfw` 实机 Boot 检查报告（vcn-p1c）

> 只读分析。分支 `wujie14-680m`，HEAD `17be143`。无源码/测试/Makefile 改动；
> 子代理未 sudo、未加载/卸载 kext、未改 boot-args、未重启、未 push。
> 实机部分分为两类并逐条标注：
> - **用户回报原始输出**（任务给定，逐字）；
> - **同一 boot 子代理只读复核**（`ioreg -a`/`kmutil showloaded`/`nvram`/`log`，
>   2026-12-30 21:31–21:35 CST；`kern.boottime` 2026-12-30 21:22:46，与用户回报同 boot）。

## 1. 任务与阶段

- 阶段：VCN Phase 1（`-rbgpuvcnfw` 实机 boot 读数核对；只读）
- 基线提交：`17be143`（`git rev-parse --short HEAD` 确认）；Phase 1 实现提交 `1f974f5`；
  VBIOS pin 适配 `ee32367`；dev 插件 UUID 记录 `17be143`
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p0-hardware-report.md`、
  `docs/local/vcn-p1-report.md`、`docs/local/vcn-p1-acceptance.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1c-boot-check-report.md` | 新建本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1c` 条目（单独提交） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`、`docs/local/README.md`、`docs/local/vcn-plan.md`；
未提交 `docs/local`、`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`；未做任何
硬件写；未运行 `tools/load.sh`/`efi.sh`。所有实机读取均为只读命令（`ioreg`、`nvram`、
`kmutil showloaded`、`/usr/bin/log`）。

## 3. 分析

### 3.1 插件是否运行、token 是否被解析、是否到达 processHWLibs()/rbgpu_route_vcnfw()

**是；且本 boot 已到达 `processHWLibs()` 与 `rbgpu_route_vcnfw()`，hook 已安装并命中一次。**

证据（同一 boot 子代理只读复核）：

- `kmutil showloaded | grep -i com.rembrandtgpu`：`com.rembrandtgpu.plugin (2.0.1)
  183780D7-C950-3033-A571-6AF07B7FFCD6` 已加载（与 `17be143` 记录的 dev UUID 一致）；
  `com.rembrandtgpu.fb (2.0.1) 8942657C-6EAB-3B5D-A7FA-9BAB940EF613` 已加载。
- `nvram boot-args` 含 `-rbgpuvcnfw`；`nvram rbgpu-boot` = `1`；`nvram rbgpu-safe` = `0`。
- `RBGPUDiag`（`RembrandtGPUPeer` 的 `RBGPUDiag` 字典）：
  - `armed=1`、`arm_why=0`（boot 已武装）
  - `vcnfw_on=1`、`vcnfw_refusal=0`、`vcnfw_size=574800`
  - `vcnfw_hooked=1`、`vcnfw_hits=1`、`vcnfw_obj=0`
  - `hwlibs_gate_ok=1`、`hwlibs_gate_ms=11775`（processHWLibs 跑到最后一行，门开）
- 代码依据：`rbgpu_vcnfw_armed()`（`src/plugin/kern_start.cpp:20729-20741`）仅当
  `rbgpu_arg("-rbgpuvcnfw") && !rbgpu_stock()` 时置 `vcnfw_on=1`；
  `rbgpu_route_vcnfw()` 在 `processHWLibs()` 中调用（`kern_start.cpp:20833`），
  安装 hook 后置 `vcnfw_hooked=1`（`:20799`）；`hooked_fwdir_get_firmware()` 只有在
  `g_vcnfw_obj` 非空时才递增 `vcnfw_hits`（`:20753-20757`），所以 `hits=1` 证明
  `AMDFirmware::createFirmware` 成功返回了对象且该对象被目录查询返回。
- `vcnfw_obj=0` 不是失败：`rbgpu_pend_num()` 在 `-rbgpudbgptr` 未设置时把内核地址
  值清 0（`src/plugin/RembrandtGPUPeer.cpp:492`，`rb_kptr_num()` 在
  `src/common/rb_authz.h:33`；注释见 `rb_authz.h:9`）。所以这是指针脱敏，
  与 `vcnfw_hits=1` 不矛盾。

**`ioreg -rl -c RembrandtGPU` 无输出是类名错误，不是插件未运行。**
插件 iOService 类名是 `RembrandtGPUPeer`（`src/plugin/Info.plist:41-53` 的
`IOClass=RembrandtGPUPeer`；`src/plugin/RembrandtGPUPeer.hpp:107`）。本机
`ioreg -rl -c RembrandtGPU` 无节点，`ioreg -rl -c RembrandtGPUPeer` 正常。
另外 `rbgpu-boot` 是 NVRAM 键（`nvram rbgpu-boot`），不是 ioreg 属性；
`vcnfw_*` 在 `RembrandtGPUPeer` 的 `RBGPUDiag` 字典内。
正确查询：`ioreg -rl -c RembrandtGPUPeer`（`-a` 可出 plist）或
`tools/plugin_check.sh` 的 "plugin diagnostics" 段。

### 3.2 `log show` 默认级别、`--info/--debug`、窗口与 `rbgpu_log` 实现

- `rbgpu_log()` 走 `rbgpu_pend_logv(PEND_LOG, ...)`（`RembrandtGPUPeer.cpp:560-567`），
  消费端（refresh thread）调用 `IOLog("Radeonized: %s\n", op->text)`
  （`RembrandtGPUPeer.cpp:633`）。`vcnfw:` 前缀就在这些 `PEND_LOG` 行里；
  **没有独立的 os_log sender/level**。
- 本机/历史实测：这一插件的 `IOLog` 文本**根本不到达 unified log（logd）**，
  与 `--info --debug` 无关：
  - `docs/JOURNAL.md:68279-68282`（boot 547 窗口）：`process == "kernel"` 11268 行，
    `Radeonized:`/`RembrandtGPU:`/`Peer:`/`hwlibs` 全为 0，Apple 的 `AMDRadeon` 有 3 行。
  - `docs/JOURNAL.md:69254-69260`（boot 566）：`log show --last boot` 没有任何本插件行。
  - `docs/JOURNAL.md:74595-74596`：`--info --debug` + `process == "kernel"` 仍只有一条
    IOPCIFamily 行。
  - `docs/JOURNAL.md:77350-77367`：`log show` 不承载插件行（实测），`rbgpu_log`
    只能在运行中的 boot 通过 ioreg/dmesg 读取；Apple/IOAccel 的 os_log 才到 logd。
  - 同一 boot 复核：`/usr/bin/log show --last boot --info --debug --predicate
    'process == "kernel" AND eventMessage CONTAINS "Radeonized:"'` = 0 行；
    `/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "vcnfw"'`
    只命中 launchd 的 boot-args 行（含 `-rbgpuvcnfw`）和 `log` 自己的参数列表
    （rule 26 的自匹配）；`--info --debug` 下 `ativvaxy_vcn3_1` 也只命中 `log`
    自己的参数列表。**因此这三条 `log show` 空结果不能作为 Phase 1 的证据。**
- `--info` 的必要性：`log show` 默认丢弃 `OS_LOG_TYPE_INFO`（`JOURNAL.md:41369-41410`，
  曾连丢 8 个 boot 的 CoreDisplay 行），所以看 Apple 的 INFO 级日志必须带 `--info`；
  但这些 INFO 行不跨重启保存（`--last boot` 是当前 boot 的正确窗口）。`--last 10m`
  只用于缩小当前 boot 窗口，不用于取回上一 boot 的 INFO 行。
- 正确读数渠道（本 boot 现在就读，`RBGPUDiag`/`RBGPULog` 只活在运行中的 boot）：
  `ioreg -rl -c RembrandtGPUPeer` 里的 `RBGPUDiag` 与 `RBGPULog`；`RBGPULog`
  是 512 行的环，boot 几分钟后早期 `vcnfw:` 行已被覆盖（本 boot 复核：512 行中
  `vcnfw` 0 行），**以 `vcnfw_*` 诊断键为准**（rule 31）；`tools/plugin_check.sh`
  即打印这两个属性。NVRAM `rbgpu-diag` 本 boot 的 122 个热键里**没有** `vcnfw_*`
  （`grep -c vcnfw` = 0），不要依赖它。

### 3.3 `ioreg -rl -c AMDRadeonX6000_AMDVCN3HWEngine | grep -c IORegistryEntryName` 为 0

**这是无效计数命令，不是“VCN 引擎未注册”。**

- `IORegistryEntryName` 这个字符串在本机 `ioreg -rl` 输出中不出现；同 boot 对照：
  `ioreg -rl -c IOPCIDevice | grep -c IORegistryEntryName` = **0**（IOPCIDevice 必然存在）。
  `docs/JOURNAL.md` 中也从未出现过 `IORegistryEntryName`（全文 grep 0 条）。
- 3ftp-b（`docs/JOURNAL.md:73503-73525`）的“2”来自 **IOKitDiagnostics 的 `Classes` 映射**，
  不是 `ioreg -c ...` 的节点数；原文说得很清楚：`AMDVCN3HWEngine 0` 的错误来自查询不存在的
  短类名，改用 `AMDRadeonX6000_AMDVCN3HWEngine` 后 `Classes` 计数为 2。
  这些 VCN 引擎对象被分配但不注册为 ioreg 节点，所以 `ioreg -c` 找 0 个节点是正常。
- 正确的最小只读命令与同 boot 复核：
  `ioreg -l -w0 -c IOKitDiagnostics | tr ',' '\n' | grep -E 'AMDRadeonX6000_AMDVCN'`
  → `AMDRadeonX6000_AMDVCN3HWEngine=2`、`AMDVCN2DecChannel=2`、`AMDVCN2EncChannel=3`、
  `AMDVCN2EncRing=2`、`AMDVCN2EncLLQChannel=2`、`AMDVCN2EncLLQRing=2`、
  `AMDVCN3UnifiedChannel=0`、`AMDVCN3UnifiedRing=0`。与 3ftp-b 基线一致：
  **VCN 引擎实例存在且计数未回退**。

### 3.4 两条历史 `HWLibs: Firmware ativvaxy_vcn3_1.dat not found...` 不再出现

历史出处：`docs/JOURNAL.md:12956-12957`。三种可能的区分：

| 可能 | 区分方法（只读） | 本 boot 读数判断 |
|---|---|---|
| (a) hook 生效 | `RBGPUDiag.vcnfw_hits > 0`、`vcnfw_refusal=0`；`RBGPULog` 中 `vcnfw: directory getFirmware(...`（仅 boot 早期未被覆盖时） | **成立**：`vcnfw_hits=1`、`refusal=0`；`hits` 只在返回我们对象时递增（`kern_start.cpp:20753-20757`） |
| (b) 默认级别过滤 | `/usr/bin/log show --last boot --info --debug --predicate 'process == "kernel" AND eventMessage CONTAINS "ativvaxy_vcn3_1"'` 并去掉 `log run noninteractively` 行；同时用已知应存在的 Apple/IOAccel 行做阳性对照 | **单独不可判**：本机插件/早期 HWLibs 行不进 logd（§3.2），即使加 `--info --debug` 也为 0；当前输出仅 `log` 自身参数行。不能把“不出现”当 hook 生效的证据 |
| (c) 本 boot HWLibs 未走到 | `RBGPUDiag.vcnfw_hooked`、`hwlibs_gate_ok`、`hwlibs_gate_ms` | **排除**：`vcnfw_hooked=1`、`hwlibs_gate_ok=1`、`hwlibs_gate_ms=11775` |

结论：**证据支持 (a)**——`AMDFirmwareDirectory::getFirmware` 在
`name=ativvaxy_vcn3_1.dat` 时已由 hook 返回 574800 字节的 `AMDFirmware` 对象，
原函数“未找到”的打印路径没有被走。但 `log show` 的缺席本身不是证据（(b) 的教训）。

### 3.5 用户下一步只读采集清单（直接粘贴，无需 sudo；zsh 用 `/usr/bin/log`）

```sh
# 0. 先确认仍是同一 armed boot（不要在这个 boot 捕获前重启）
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
nvram rbgpu-boot; nvram rbgpu-safe

# 1. 插件/框架 kext 已加载 UUID（EFI 插件是否是新的，只读）
kmutil showloaded | grep -i 'com.rembrandtgpu'
# 期望 plugin: 183780D7-C950-3033-A571-6AF07B7FFCD6（dev 构建）

# 2. 正确的 peer 诊断键（不要用 -c RembrandtGPU）
ioreg -rl -c RembrandtGPUPeer | \
  grep -aoE '"(vcnfw_[a-z]+|armed|arm_why|hwlibs_gate_ok|hwlibs_gate_ms)" ?= ?[0-9]+' | sort -u

# 3. 若刚重启，RBGPULog 里应能看到早期 vcnfw: 行（512 行环，会回绕）
ioreg -rl -c RembrandtGPUPeer | grep -ao 'vcnfw:[^"]*' | head

# 4. VCN 引擎/通道实例计数（基线 2；不要用 ioreg -c AMDRadeonX6000_AMDVCN3HWEngine）
ioreg -l -w0 -c IOKitDiagnostics | tr ',' '\n' | grep -E 'AMDRadeonX6000_AMDVCN'

# 5. Apple 自身日志（带 --info --debug；滤掉 log 命令行自匹配）
/usr/bin/log show --last boot --info --debug --predicate \
  'process == "kernel" AND (eventMessage CONTAINS "ativvaxy_vcn3_1" OR eventMessage CONTAINS "vcnfw")' \
  | grep -v 'log run noninteractively'

# 6. 显示合同（用户已读，保持相同）
ioreg -l -w0 -c RBAMDFramebuffer | \
  grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

- **现在就能采，不用重启**：本 boot 已包含 `vcnfw_hits` 等诊断键；重启后
  `RBGPUDiag`/`RBGPULog` 是新的 boot 的值（INFO 级和早期日志不跨重启保存，rule 10）。
- 无需 sudo；`/usr/bin/log` 避免 zsh 内建 `log`。
- `--last boot` 对当前 boot 是正确的；`--last 10m` 仅用于缩小当 boot 窗口。
- `ioreg -rl -c RembrandtGPUPeer` 的 `RBGPUDiag` 键名可以直接用上面的 grep；
  要完整表可运行 `tools/plugin_check.sh`（无需 sudo）。

## 4. 构建与静态证据（子代理复核，非实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` | `17be143`，分支 `wujie14-680m` |
| Phase 1 提交 | `git show --stat 1f974f5` | 7 文件（`rb_vcn_fw.h`、`vcn_fw_test.c`、`hosttest.c`、`vcn_fw_gen.py`、`Makefile`、`kern_start.cpp`、`JOURNAL.md`） |
| hook 代码路径 | 读 `src/plugin/kern_start.cpp:20699-20801` | 仅 `name=="ativvaxy_vcn3_1.dat"` 命中；`createFirmware(..., 574800, 0x300, ...)`；未命中回原函数；拒绝码不 panic |
| 调用点 | `kern_start.cpp:20814-20833` | `processHWLibs()` 内调用 `rbgpu_route_vcnfw()` |
| 诊断键 | `kern_start.cpp:20729-20757` | `vcnfw_on/refusal/size/hits/hooked/obj` 均已初始化；`hits` 仅在对象非空时递增 |
| 指针脱敏 | `RembrandtGPUPeer.cpp:492`、`rb_authz.h:33` | 内核地址数值被清零发布（`vcnfw_obj=0` 的解释；`-rbgpudbgptr` 才保留） |
| 日志路径 | `RembrandtGPUPeer.cpp:560-567,633` | `rbgpu_log` → PEND_LOG → `IOLog("Radeonized: %s")` |
| 插件类名 | `src/plugin/Info.plist:41-53` | `IOClass=RembrandtGPUPeer`；无 `RembrandtGPU` 类 |
| 历史基线 | `docs/JOURNAL.md:73503-73525` | VCN 引擎由 `IOKitDiagnostics Classes` 计数为 2；`IORegistryEntryName` 全文 0 条 |
| 历史日志不可达 | `docs/JOURNAL.md:68279-68282,69254-69260,74595-74596,77350-77367` | 插件 IOLog 不到达 `log show`；`--info` 对 Apple INFO 级必要但不救插件行 |
| 本阶段无改动确认 | `git status --short` | 只有用户原有未提交文件与未跟踪缓存；无源码改动 |

## 5. 实机/用户观测

### 5.1 用户回报原始输出（逐字）

```
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
-rbgpuvcnfw

/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "vcnfw"'
（无匹配；仅 launchd 的 boot-args 行提到 -rbgpuvcnfw；默认级别，未带 --info/--debug）

/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "ativvaxy_vcn3_1"'
（0 条；默认级别）

ioreg -rl -c RembrandtGPU | grep -E 'vcnfw_|rbgpu-boot'
（无输出）

ioreg -rl -c AMDRadeonX6000_AMDVCN3HWEngine | grep -c IORegistryEntryName
0

ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
"RBFBAmtrFlipPitchBad" = 0
"RBFBReadbackOk" = 1
"RBFBScaledActive" = Yes
"RBFBScaledActiveIdx" = 0
```

### 5.2 同一 boot 子代理只读复核（补充证据，2026-12-30 21:31–21:35 CST）

```
kern.boottime: 2026-12-30 21:22:46 CST (Darwin 25.6.0 / macOS 26.7.4 25G429)
nvram boot-args: ... -rbgpufbscaledwrite -rbgpuvcnfw
nvram rbgpu-boot = 1 ; nvram rbgpu-safe = 0

kmutil showloaded:
  com.rembrandtgpu.plugin (2.0.1) 183780D7-C950-3033-A571-6AF07B7FFCD6
  com.rembrandtgpu.fb     (2.0.1) 8942657C-6EAB-3B5D-A7FA-9BAB940EF613

RBGPUDiag (ioreg -a -rl -c RembrandtGPUPeer):
  armed=1 arm_why=0 hwlibs_gate_ok=1 hwlibs_gate_ms=11775
  vcnfw_on=1 vcnfw_hooked=1 vcnfw_hits=1 vcnfw_refusal=0
  vcnfw_size=574800 vcnfw_obj=0
  diag_used=1734 diag_max=2048 num_drop=0
  pend_drop=129 pend_drop_own=124 pend_trunc=9
RBGPULog: 512 行（环已满），vcnfw 命中 0（早期行已被覆盖）
```

```
ioreg -l -w0 -c IOKitDiagnostics | tr ',' '\n' | grep AMDRadeonX6000_AMDVCN:
  AMDRadeonX6000_AMDVCN3HWEngine=2
  AMDRadeonX6000_AMDVCN2DecChannel=2
  AMDRadeonX6000_AMDVCN2EncChannel=3
  AMDRadeonX6000_AMDVCN2EncRing=2
  AMDRadeonX6000_AMDVCN2EncLLQChannel=2
  AMDRadeonX6000_AMDVCN2EncLLQRing=2
  AMDRadeonX6000_AMDVCN3UnifiedChannel=0
  AMDRadeonX6000_AMDVCN3UnifiedRing=0
```

```
log show (本 boot):
  --predicate 'eventMessage CONTAINS "vcnfw"'（默认）: launchd boot-args + log 自身参数行
  --info --debug --predicate process==kernel AND "Radeonized:": 0 行
  --info --debug --predicate "ativvaxy_vcn3_1": 2 行，均为 log 自身参数行
  ioreg -rl -c IOPCIDevice | grep -c IORegistryEntryName: 0（对照，证明该 grep 恒 0）
```

### 5.3 对照/回归指标

- 显示合同读数与用户输出一致：`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=0`、
  `RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`（本 boot 复核同值）。
- VCN 引擎/通道/ring 实例计数与 3ftp-b 基线一致（2/2/3/2/2/2，Unified 0）。
- 未安装/未加载新 kext；本 boot 为 deb 插件 UUID `183780D7…` 的 armed boot。

### 5.4 未验证项

- 硬件级固件加载证据（VCPU 启动、`UVD_STATUS`/`UVD_POWER_STATUS`、PSP 响应）**尚无读数**。
- Apple 目录查询已命中（`vcnfw_hits=1`），但 `AmdTtlServices::getFirmware` 之后的
  拷贝/PSP 接收是否成功，未在本 boot 直接测量（没有 VCN 寄存器探针）。
- 2cc stub、`-rbgpuhevc`、编码通道未在本阶段改动或测试（按计划留待后续阶段）。

## 6. 风险与遗留

- **结论边界**：已证“目录查询注入成功”；未证“Linux 签名 VCN 镜像被 Apple PSP/硬件接受”。
  不要把 `log show` 中缺失的 `not found` 行当作硬件成功证据；不要把
  `ioreg -c AMDRadeonX6000_AMDVCN3HWEngine` 的 0 节点当作引擎未注册。
- `vcnfw_obj=0` 是指针脱敏，不是对象为空；`vcnfw_hits=1` 已说明创建与返回成功。
- `RBGPULog` 是 512 行环，早期 `vcnfw:` 行会被覆盖（本 boot 已覆盖）；后续读 `RBGPUDiag`。
- `rbgpu-diag` NVRAM 本 boot 未包含 `vcnfw_*`（d=122 热键），不要当持久证据。
- 回滚路径：`sudo tools/efi.sh bootarg remove -rbgpuvcnfw` 后重启（用户执行）。
- 需总指挥决定：Phase 1 是否以 `vcnfw_hits>0 + refusal=0 + 实例计数未回退` 作为
  “固件注入路径验收”通过，并把“硬件加载/PSP 接受”列为下一项只读探针；或按阶段门
  维持“未完全验收”。

## 7. 子代理结论

- **本 boot 可判定的部分**：插件运行、token 解析、`processHWLibs()`/
  `rbgpu_route_vcnfw()` 到达、hook 安装且 `ativvaxy_vcn3_1.dat` 目录查询命中一次
  （`vcnfw_on=1`、`vcnfw_hooked=1`、`vcnfw_hits=1`、`vcnfw_refusal=0`、
  `vcnfw_size=574800`）；VCN 引擎实例计数（2）与显示合同保持基线。
- **阶段判定：未判定（Phase 1 未完全通过）**——缺少“固件真正进入硬件/PSP 接受并
  启动 VCN”的只读硬件读数（例如 VCN 的 `UVD_STATUS`/`UCPU` 电源/状态寄存器），
  且本机 `log show` 不是插件/早期 HWLibs 的可用仪器（默认级别与 `--info` 实测均不
  承载这些行）。需要补的读数见 §3.5/§5.4。
- 签名/日期：vcn-p1c，2026-12-30。
