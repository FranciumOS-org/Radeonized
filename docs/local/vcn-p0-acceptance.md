# VCN Phase 0 验收报告（vcn-p0）

> 总指挥：Particle-1（总指挥）。分支：`wujie14-680m`。
> 基线提交 `dfc3b40`，子代理 JOURNAL 提交 `9b59265`。验收日期：2026-12-30。

## 1. 验收对象

- 报告：`docs/local/vcn-p0-hardware-report.md`（子代理 vcn-p0，只读）
- JOURNAL：`docs/JOURNAL.md` 条目 `vcn-p0`（提交 `9b59265`，仅该文件一行变更）
- 计划：`docs/local/vcn-plan.md`

## 2. 范围核对

| 检查项 | 结果 | 证据 |
|---|---|---|
| 分支/HEAD | 通过 | `wujie14-680m`，任务前 HEAD `dfc3b40`；子代理提交 `9b59265` 仅改 `docs/JOURNAL.md` |
| 未改源码/测试/配置 | 通过 | `git show --stat 9b59265` 只有 `docs/JOURNAL.md`；工作区仅有用户文件与两份 `docs/local/vcn-*` 新文档 |
| 未提交用户未提交文件 | 通过 | `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/` 未纳入提交 |
| 无硬件访问/无 sudo/无 kext/无重启 | 通过 | 报告声明只读；本阶段结论均可由静态文件复核；JOURNAL 条目只引用历史实测 |
| 未读 NootedRed/NootRX | 通过 | 报告未引用；旁证仅 660m-Metal 的 websearch 摘要，明确标注“未在本机验证” |

## 3. 交付物核对

| 交付 | 是否有 | 核对结论 |
|---|---|---|
| VCN IP 版本确认 | 有 | 报告 §6.1：VCN 3.1.1（discovery 表，JOURNAL:20-26），Linux `IP_VERSION(3,1,1)→FIRMWARE_YELLOW_CARP`，Apple 表 (3,1)→`ativvaxy_vcn3_1.dat`；三路互证。抽查公开事实属实 |
| 固件分析 | 有 | §6.2：`yellow_carp_vcn.bin` 的 `common_firmware_header` 打包、PSP 镜像布局（16B 前缀 + `$PS1`），Apple 内嵌 VCN3.0 `ativvaxy_vcn3.dat`（0x85980，sha256 `2b693b8d…da1f`）同构；仓库 `third_party/amd-fw` 无 `yellow_carp_vcn.bin`（已用 `ls` 复核） |
| Apple 固件加载路径 | 有 | §6.2.3：`AMDFirmwareDirectory` 为内存表，非文件目录；`AmdTtlServices` 默认 device type 9，`deviceTypeTable` 无 `0x1681`，type 9 无条目 → `getFirmware` 返回 NULL；两条日志字符串地址与 JOURNAL:12956-12957 吻合 |
| 寄存器映射表 | 有 | §6.3：每项带 Linux `vcn_3_0_0_offset.h` 行号与 BASE_IDX，明确“只读参考，不是写入白名单” |
| Linux amdgpu 参考位置 | 有 | §6.4：函数/文件/作用表，路径为 `vcn_v3_0.c`（无独立 vcn_v3_1.c），unified queue 仅 VCN ≥ 4.0.0 |
| Apple 符号 | 有 | §6.5：`AMDVCN3HWEngine`、`AMDVCN2Dec/EncChannel/Ring`、`allocateMemoryResources`、`configureDevice`、2cc stub 位置（`kern_start.cpp:26047-26056` 已抽查存在） |
| 决策门 | 有 | §6.6：路线 A（启用 Apple 栈）推荐，路线 B（自写栈）不推荐，理由与最小实验步骤清晰 |
| 未知清单/风险表 | 有 | §6.7 |
| 证据边界 | 有 | §6.8 区分静态(本机)/静态(Linux)/历史实测(JOURNAL) |

## 4. 静态/构建验证（总指挥复核）

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest 基线 | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`，无 FAIL 行 |
| 提交范围 | `git show --stat 9b59265` | 仅 `docs/JOURNAL.md`（82 行新增） |
| 系统版本 | `sw_vers` | macOS 26.7.4（25G429）——README 原记 26.7.3 已更新 |
| 2cc stub 存在性 | `grep kern_start.cpp` | `hooked_vcn2enc_alloc_2cc` 与路由存在 |
| 固件目录 | `ls third_party/amd-fw/` | yellow_carp_{ce,me,mec,pfp,rlc,sdma,toc}.bin + LICENSE.amdgpu；无 vcn.bin |

说明：本阶段无代码改动，故无 break-it、无新构建 UUID；hosttest 基线用于确认工作区未被破坏。

## 5. 决策门结论（总指挥裁定）

- 接受报告结论：**路线 A —— 启用 Apple 现有 `AMDRadeonX6000` VCN 栈**。
- 关键事实：
  1. VCN IP = 3.1.1（discovery 读数为历史实测，三路互证成立）。
  2. Apple 的 VCN 引擎/通道/ring 类已在（2 个 `AMDVCN3HWEngine`），缺的是 `AMDFirmwareDirectory` 中 device type 9 的 `ativvaxy_vcn3_1.dat` 条目，而它并非文件系统加载。
  3. `-rbgpuhevc` 已补齐两个 MM_ 布尔属性，实测仍停在 hardware HEVC session `-12903`，与 VCN 固件缺失一致。
  4. `AMDVCN3UnifiedChannel=0` 对 3.1.1 正常（unified queue 仅 VCN 4.0+），不再作为缺口追查。
- 接受路线 A 的 Phase 1 最小实验设计：
  1. 取 `amdgpu/yellow_carp_vcn.bin`（固定 linux-firmware commit），按 `common_firmware_header` 切出 PSP 镜像，记录大小与 SHA-256，随附 `LICENSE.amdgpu`；不反汇编固件、不把源码/解析写进代码。
  2. 在插件中对 `AMDFirmwareDirectory::getFirmware`（或 `AmdTtlServices::getFirmware` / `putFirmware`）加仅针对 `ativvaxy_vcn3_1.dat` 的注入路径，**必须 opt-in boot token、默认关闭、可回滚**。
  3. 先只读验证：启动后 `/usr/bin/log show` 不再出现两条 `ativvaxy_vcn3_1.dat` 缺失日志，并只读读取 `UVD_STATUS`（0x0080）/`UVD_POWER_STATUS`（0x0004）等，确认 VCPU 起动。
  4. 固件注入有效后，再评估 2cc stub（`src/plugin/kern_start.cpp:5651-5659`、`:26047-26056`）的有条件关闭与 `-rbgpuhevc` 下 HEVC session 是否脱离 `-12903`。
- 若 PSP 拒绝注入镜像，再转入路线 B 评估（届时报总指挥与用户批准）。

## 6. 风险与遗留（带入 Phase 1）

- `yellow_carp_vcn.bin` 尚未取回；Phase 1 第一步必须记录来源 commit、大小、SHA-256 与许可。
- PSP 是否接受 Linux 签名的 VCN 镜像未证；注入后必须用只读证据验证。
- 2cc stub 是否仅由缺固件引起未做对照；固件可用后先评估再决定是否关闭（关闭失败必须可回滚）。
- 任何新增硬件写：Phase 1 默认只读；若确需最小写入，必须先在阶段报告列寄存器白名单、Linux/Apple 来源证据、读写验证与回滚设计，并经用户批准。
- 现有显示/图形加速与 1440 合同不得回退；所有新路径 opt-in 默认关闭。
- README 原系统版本 26.7.3 与实测 26.7.4 不符，已在本次更新。

## 7. 结论

**Phase 0 验收通过。** 允许进入 Phase 1（路线 A：Apple 现有 VCN 栈固件注入与只读验证），进入前不得触碰任何现有默认路径。

签名：Particle-1（总指挥） 日期：2026-12-30
