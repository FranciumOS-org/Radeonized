# VCN Phase 1i 静态分析验收报告（vcn-p1i）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `c1ab7aa`，提交 `d28174a`。
> 日期：2026-12-31。结论：**静态分析验收通过；VCN 固件进入 PSP 加载列表的链路已确证，PSP 是否接受仍未证。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 纯静态、无源码改动 | 通过：`d28174a` 仅 `docs/JOURNAL.md` |
| 未做硬件访问/未 sudo/未重启 | 通过 |
| 未提交用户文件 | 通过 |

## 2. 关键结论核对

- `psp_np_fw_load`（0xc2c1404）是通用列表提交器：遍历 `psp+0x2c08` 的 0x28 字节记录
  （id+0x04、ptr+0x10、size+0x18、计数 psp+0x34a0），cmd 6 提交（0xc2c1679）；失败信息
  id 14=`VCN0 FW failed to load`、id 42=`VCN1 FW failed to load`。
- 列表由 `_IpiSetFwEntry`（0xc30d6cf，ttl+0xa8）构建，`_ipi_vcn_sw_init_instance`
  （0xc318daf）注册 CGS id 0x14/0x15；`engine_3_0_set_fw_entry_info` 存
  engine_impl+0x278/+0x280/+0x288/+0x290，`engine_hw_init` 复用为 VCPU cache。
- 映射：0xc77c5ec（20→14、21→42）、0xc637614（14→13、42→58）。
- 结论：boot 期 `vcnfw_hits=1` **不只是**引擎本地登记——同一次 VCN SW init 注册的条目会
  进入 `psp_np_fw_load` 的列表，由 boot PSP HW init 以 cmd 6 提交（倾向高）；PSP 是否
  接受/loaded 未知。Linux 对照：`amdgpu_vcn_setup_ucode` → `AMDGPU_UCODE_ID_VCN` →
  `GFX_FW_TYPE_VCN` → `psp_execute_ip_fw_load`；`yellow_carp_toc.bin` 无 VCN（VCN 不是
  TOC autoload 条目，而是 IP fw load）。报告边界正确。

## 3. 下一步（报告建议，只读）

- 优先读已有 `psp_np_fw_load_ret`/`psp_np_fw_load_calls` 等已有诊断键（看是否已在
  RBGPUDiag 里）；或新增 opt-in 只读查询：`psp_get_firmware_load_status`（0xc2bcb84）
  → `_psp_np_fw_load_wait_and_get_status`（0xc2c18ba），查 id 14（读
  `psp+0xb58+0x64*(id-1)`、完成槽 `psp+0x2b28+id*4`），**不写 mailbox**、不写寄存器。
- 建议下一步 tag `vcn-p1j`：实现只读 PSP fw 状态查询（opt-in、默认关），用户实机采集。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
