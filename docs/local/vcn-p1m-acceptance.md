# VCN Phase 1m 检查验收报告（vcn-p1m）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `5c61195`，检查提交 `67b9742`。
> 日期：2026-12-31。结论：**检查报告验收通过；本 boot 未观察到 PSP 提交 VCN 固件，PSP 接受状态仍 UNKNOWN，且出现仪器疑点。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`67b9742` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过 |
| 未做硬件访问/未 sudo/未重启 | 通过 |

## 2. 证据核对（用户回报 + 总指挥同 boot 复核）

- 用户回报：`pspnp_in_count=0`、`pspnp_out_count=0`、id14/42 条目均不存在、
  `pspstat_count=0`、`pspstat_status=0`、`pspstat_verdict=4`；显示合同正常。
- 总指挥同 boot 读取已有键：`psp_hw_init_calls=1`、`psp_hw_init_ret=2621441`（0x280001）、
  `psp_hw_sub_calls=1`、`psp_hw_sub_ret=0`、`psp_np_fw_load_calls=1`、`psp_np_fw_load_ret=0`、
  `psp_sw_init_calls=1`、`psp_sw_init_ret=2097153`（0x200001）、`psp_sw_init_sub_calls=1`、
  `psp_sw_init_sub_ret=0`。
- 报告结论核对：`_psp_np_fw_init`（0xc2c0a98）唯一调用点 0xc2bc3c7（`_psp_hw_init` 内），
  init 会把全部 0x37 状态写 2（0xc2c0b6d..0xc2c0b96）；`in_status14=0` 反证该 PSP 对象
  未执行过 `_psp_np_fw_init`；`count==0` 时 `_psp_np_fw_load` 早退（0xc2c1483）未提交 cmd 6；
  `vcnfw_hits=1` 仅是 VCN SW init 读入 `engine_impl+0x270`。
- 报告表格指出：若 `psp_hw_sub_calls>0 且 sub_ret=0` 与 `in_status14=0` 冲突，按规则 16
  先怀疑仪器（offset 0x106c、对象身份、快照时机）。总指挥实测正是这个组合 →
  **仪器疑点成立**；同时 `psp_hw_init_ret=0x280001` 非 0 需解释。

## 3. 结论与下一步

- **检查报告验收通过**。结论：本 boot 的 `_psp_np_fw_load` 入口列表为空、未提交 cmd 6；
  VCN 固件未通过该路径被 PSP 接受；`pspstat_status=0` 只是零初值，不能当成功证据。
  报告未越界。
- 下一步（按报告排序 + 仪器疑点）：
  1. 核对 `pspstat/pspnp` 状态记录偏移（0x106c = 0xb58+0x64*13）与对象身份：例如把
     `_psp_np_fw_init` 调用/入参也作为只读 hook 记录（`count`/源表条目），并记录 PSP 指针
     （脱敏前非零计数）与 `_psp_hw_init` 时序。
  2. 解释 `psp_hw_init_ret=0x280001`、`psp_sw_init_ret=0x200001` 的语义。
  3. 建议下一步 tag `vcn-p1n`（只读 hook `_psp_np_fw_init` + 时序快照）。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
