# VCN Phase 1h 检查验收报告（vcn-p1h）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `9fbc0ad`，检查提交 `5c3f4a3`。
> 日期：2026-12-31。结论：**检查报告验收通过；Infuse 对照不是有效的懒上电测试；Phase 1 硬件侧仍未证。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`5c3f4a3` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过 |
| 未做硬件访问/未 sudo/未重启 | 通过 |

## 2. 证据核对

| 项 | 核对 |
|---|---|
| 用户回报前后对比 | `vcnst_samples` 560→584；`vcnst_ctl_gbaddr` 恒 578（0x242）；VCN base[0]/base[1] 全部 0xFFFFFFFF；`verdict=1`、`refusal=0`——与报告一致 |
| 用户已回滚 | 用户已删除 `-rbgpuvcnstat` 与 `-rbgpuvcnfw` 并重启（当前 boot 无探针） |
| 静态调用链 | `AMDFirmwareDirectory::getFirmware` 0xc31cab0 ← `AmdTtlServices::getFirmware` 0xc31efb0 ← `cosReadFirmware` 0xc320440；`vcn_sw_init` 0xc2f2c8b → `engine_sw_init` 0xc2f3778 → `engine_3_0_set_fw_entry_info` 0xc301008 → `internal_cos_read_fw` 0xc2f30f9，对应 boot 期 VCN 引擎 SW init 读一次固件（即 `vcnfw_hits=1`），不是 PSP 接受证据 |
| 上电路径 | `AMDHardware::init` → `initializeHWEngines` → VCN3 `init`（vtable +0x118）；`powerUpHWEngines` 的 VCN3 桩为空返回 1；`CreateVcnContext` → `startQueue` → `initHardware` 0xbe4a976 → HWLibs `engine_initialize` 0xc2f4521，说明上电/初始化在客户端路径 |
| 报告边界 | 正确：未把 Infuse 实验写成懒上电成功/失败定论，未把 `vcnfw_hits=1` 写成 PSP 接受 |

## 3. 结论

- **检查报告验收通过**。`vcnfw_hits=1` = boot 期 VCN 引擎 SW init 调用了 `cosReadFirmware` 并得到我们注入的对象；
  硬件（PSP/电源/寄存器）是否接受该固件仍无正面证据。
- 当前无 armed 探针 boot；Phase 1 硬件侧仍未证，阶段门不放开。

## 4. 下一步方案（报告 §…排序，供批准）

1. **A（最低风险，静态）**：确认 PSP NP fw 列表是否含 VCN 条目；必要时新增 opt-in 只读 PSP 固件状态键（无 mailbox 写）。
2. **B（低风险，只读）**：用 probe/MM_INDEX 只读路径直读 `0x1fa00`/`0x1e200`（对照 `0x98f8`）交叉验证。
3. **D**：经 Apple 真实 `CreateVcnContext`/`startQueue` 触发（当前无硬件 VT 会话，不可达）。
4. **C（最高风险，需用户批准）**：写 VCN 寄存器/调用 `initHardware` 使 VCN 上电（需列最小写集、来源、回滚）。

建议先做 A（静态、无硬件风险），再决定是否做 B。

## 5. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
