# VCN Phase 1k 检查验收报告（vcn-p1k）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `d010dea`，检查提交 `6cdad80`。
> 日期：2026-12-31。结论：**检查报告验收通过；本 boot 读数自相矛盾，PSP 接受状态仍 UNKNOWN。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`6cdad80` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过 |
| 未做硬件访问/未 sudo/未重启 | 通过 |

## 2. 证据核对

- 用户回报：`pspstat_calls=1`、`pspstat_count=0`、`pspstat_entry_ok=0`、`pspstat_status=0`、
  `pspstat_slot=0xFFFFFFFF`、`pspstat_verdict=4`（NO_ENTRY）；vcnfw 注入键同前；显示合同正常。
- 总指挥同 boot 复核已有诊断键：`psp_np_fw_load_calls=1`、`psp_np_fw_load_ret=0`、
  `psp_hw_sub_calls=1`、`psp_hw_sub_ret=0`、`psp_hw_init_ret=0x280001`、
  `psp_sw_init_ret=0x200001`、`pspstat_count=0` —— 与报告一致。
- 报告反汇编要点：`psp+0x34a0` 列表计数在 `_psp_np_fw_init`（0xc2c0a98）唯一写入；
  `count==0` 时 `_psp_np_fw_load` 直接返回（不提交）；`psp_np_fw_init` 无条件把所有状态记录写 2；
  `status=0` 只可能来自成功响应。故 `count=0` 与 `status=0` 不可能同源于正常流程 →
  最可能是采样对象未经过 `_psp_np_fw_init` 或对象身份/生命周期问题。
- 报告边界正确：不把 `calls=1` 当提交证据，不把 `status=0` 当成功。

## 3. 结论与下一步

- **检查报告验收通过**。本 boot 不能证明 PSP 已加载 VCN，也不能证明未加载/拒绝；仍 UNKNOWN。
- 下一步（推荐顺序）：
  1. 零代码/零重启：读已有 `psp_hw_sub_calls`/`psp_np_fw_load_ret`/hook 日志（已在总指挥复核中读到
     `psp_np_fw_load_calls=1, ret=0`、`psp_hw_sub_calls=1, ret=0`，未解释矛盾）。
  2. 新代码 + 重启（推荐下一步 `vcn-p1l`）：在既有 `hooked_psp_np_fw_load` 入口/出口快照
     （count、id14/42 条目与 status），判 `in_count>0 && in_ok14`；只读。
  3. 仍不决：hook `_psp_np_fw_init` 记录 count/源列表。
- 禁止：调用 `_psp_get_firmware_load_status`（会写记录/槽）、VCN MMIO 推断、任何 mailbox/寄存器写。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
