# VCN Phase 1 首 boot 检查验收报告（vcn-p1c）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，HEAD `17be143`。
> 验收对象：`docs/local/vcn-p1c-boot-check-report.md`（子代理 vcn-p1c，JOURNAL 提交 `8c30539`）。
> 日期：2026-12-30。结论：**检查报告通过验收；Phase 1 注入路径实机证实，硬件加载仍未证实（阶段门不放开）。**

## 1. 验收范围

- 用户回报的 boot（`kern.boottime` 2026-12-30 21:22:46 CST，`rbgpu-boot=1`，
  `rbgpu-safe=0`，boot-args 含 `-rbgpuvcnfw`）。
- 子代理检查报告 + JOURNAL `vcn-p1c` 条目（`8c30539`，仅 `docs/JOURNAL.md`）。
- 本验收无源码改动。

## 2. 总指挥独立复核（同一 boot 只读命令）

| 读数 | 命令 | 实测 |
|---|---|---|
| 已加载插件 UUID | `kmutil showloaded \| grep com.rembrandtgpu` | `183780D7-C950-3033-A571-6AF07B7FFCD6`（vcn-p1 dev 构建）；fb `8942657C…` |
| 注入路径状态 | `ioreg -rl -c RembrandtGPUPeer` 诊断键 | `armed=1 arm_why=0 vcnfw_on=1 vcnfw_hooked=1 vcnfw_hits=1 vcnfw_refusal=0 vcnfw_size=574800`；`hwlibs_gate_ok=1 hwlibs_gate_ms=11775` |
| VCN 实例计数 | `ioreg -l -w0 -c IOKitDiagnostics \| tr ',' '\n' \| grep AMDRadeonX6000_AMDVCN` | `AMDVCN3HWEngine=2`（head 截断，其余同报告）；`DecChannel=2`、`EncChannel=3`、`EncRing=2`、`UnifiedChannel=0` 与 3ftp-b 基线一致 |
| 本 boot 身份 | `nvram rbgpu-boot` / `rbgpu-safe` / `sysctl kern.boottime` | 1 / 0 / 21:22:46，与用户回报同 boot |
| 显示合同 | 用户回报 | `RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=0`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`，未回退 |

## 3. 报告要点核对

| 报告结论 | 核对 |
|---|---|
| `ioreg -c RembrandtGPU` 无输出是类名错误 | 通过：`Info.plist` IOClass=`RembrandtGPUPeer`；`ioreg -rl -c RembrandtGPUPeer` 有节点 |
| `vcnfw_obj=0` 为指针脱敏 | 通过：`RembrandtGPUPeer.cpp:492` / `rb_authz.h:33` 依据；`hits=1` 仅对象非空时递增（`kern_start.cpp:20753-20757`） |
| `grep -c IORegistryEntryName` 恒 0（对照 `IOPCIDevice` 也 0） | 通过：3ftp-b 的“2”来自 IOKitDiagnostics Classes 计数，正确命令已复核为 2 |
| `log show` 不承载插件/早期 HWLibs 行（`--info --debug` 仍 0） | 通过：与 JOURNAL 68279-68282、74595-74596、77350-77367 一致；本 boot 复核 `Radeonized:` 0 行 |
| 日志缺失不能证明 hook 生效；`vcnfw_hits=1/refusal=0` 才是证据 | 通过 |
| 未验证：PSP 是否接受 Linux 签名镜像、VCPU 是否起动 | 通过：报告未把它写成已完成 |

## 4. 结论与阶段门

- **检查报告验收通过**：事实与总指挥独立复核一致，未越界，未伪造读数。
- **Phase 1 状态：注入路径已实机证实（目录查询命中一次、返回我们构造的对象）；
  “固件真正进入硬件 / PSP 接受 / VCPU 起动”仍未证实。**
  - 已完成证据：`vcnfw_on=1`、`vcnfw_hooked=1`、`vcnfw_hits=1`、`vcnfw_refusal=0`、
    显示合同与 VCN 实例计数未回退。
  - 缺失证据：VCN 硬件侧读数（如 `UVD_STATUS` 0x0080 / `UVD_POWER_STATUS` 0x0004
    或等效的只读状态）或 Apple 自身产生的可观测日志。
- **阶段门：不放开到 Phase 2 / 2cc 试验**，直到获得硬件侧只读证据。
- 下一步（下一子代理，`vcn-p1d` 建议）：设计并实现**只读** VCN 状态探针（opt-in，
  默认关；仅 `MM_INDEX/MM_INDEX_HI` 只读、不写寄存器），或从 Apple 驱动侧找到只读
  观测点；任务需先列寄存器来源（Linux `vcn_3_0_0_offset.h` + VCN 实例基址来源）与
  安全约束，再给用户只读采集步骤。
- 用户当前 boot 仍武装 `-rbgpuvcnfw`；无需重启即可采，完成后按
  `sudo tools/efi.sh bootarg remove -rbgpuvcnfw` 回滚。

## 5. 签名

签名：Particle-1（总指挥） 日期：2026-12-30
