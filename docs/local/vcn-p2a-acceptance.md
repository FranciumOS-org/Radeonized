# VCN Phase 2a 静态复核验收报告（vcn-p2a）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `563d75a`，提交 `99d23fd`。
> 日期：2026-12-31。结论：**静态复核验收通过**；需撤回 X6000 旧结论清单已列入 p2a 报告。

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`99d23fd` 仅 `docs/JOURNAL.md`；`build/` 产物不提交 |
| 只读解压/反汇编 | 通过：X6800 提取物 UUID C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1 与已加载一致 |
| 未越界/未提交用户文件 | 通过 |

## 2. 复核要点核对

- X6800 重新生成 `build/re/hwlibs-x6800.dis`（609,311 行）；重核地址：`getFirmware` 0x125b3260、
  `AmdTtlServices::getFirmware` 0x125b5760、`cosReadFirmware` 0x125b6bf0、`createFirmware` 0x125b3350；
  `_psp_np_fw_init` 0x125a5c0c、`_psp_np_fw_load` 0x125a6578、`_psp_np_fw_load_wait_and_get_status`
  0x125a6a2e、`_psp_hw_init` 0x125a1158；偏移与 p1q/p1p 一致。
- VCN 链：`vcn_sw_init` 0x1257424b → `engine_sw_init` 0x12574f5a → `engine_3_0_set_fw_entry_info`
  0x125827ec → `internal_cos_read_fw` 0x1257472d；engine_impl 字段整体 −0x50；映射表
  0x1283d6b0 仍 3.1→`ativvaxy_vcn3_1.dat`。
- 主 kext `AMDRadeonX6000`：`CreateVcnContext` 0xbde2090、`startQueue` 0xbe48c4c、`initHardware`
  0xbe4a976、VCN3 空桩 0xbe4aa2e/36/3e 不变；2cc 目标 `AMDVCN2EncChannel::allocateMemoryResources`
  0xbe4ae62（首五字节 `55 48 89 e5 53`）；当前行号 `kern_start.cpp:5772-5780`、`:26602-26611`
  （旧验收行号漂移）。
- 撤回清单正确：p1h/p1i 的 X6000 HWLibs 地址与偏移、p1j 的 X6000 PSP 偏移、p1k/p1m/p1n 旧偏移
  结论（p1o 已撤回）；保留 p1q 的 PSP 接受结论与 p1h 主 kext 地址。

## 3. 下一步（Phase 2/3，报告建议）

1. 只读触发：保持 `-rbgpuvcnfw -rbgpuvcnstat -rbgpupspstat`，用硬件要求的 H.264 解码会话触发，
   判据：`vcnst_verdict` 离开 1、`status`/`power` 离开全 1、`vcnst_ctl_gbaddr=0x242`、
   `pspstat_loaded=1`、显示键不回退。
2. 2cc 有条件关闭设计（`-rbgpuvcn2ccreal`，默认关、需 `-rbgpuvcnfw`；hook 调
   `orig_vcn2enc_alloc_2cc` 并发布 `vcn2cc_real/calls/ret`）——待批准后实现。
3. `-rbgpuhevc` 仅在上电证据成立后重试。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
