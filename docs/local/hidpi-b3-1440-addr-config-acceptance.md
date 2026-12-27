# 总指挥验收报告 — 1440×900 后续研究（ADDR_CONFIG 候选）

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-addr-config-research.md`
基线：`wujie14-680m` @ `f23cb10`
范围：只读研究验收；未修改源码/安装/改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 证据基础 | 引用 3bnd-ig 现场 `RBFBCap*` 计划/实际一致、WriteOk/ReadbackOk=1、AddrCfg=0 | 通过 |
| 新候选 | 旧分支 A 级 Linux v6.6 推导 `DCSURF_ADDR_CONFIG=0x21002` 与 live `0` 一字差，且当前 `b3ApplySlot` 未写该字 | 通过（这是下一可证伪实验） |
| 安全边界 | 实验只新增 HUBP0 既有 surface-config 字段写，保持 1440 默认禁用、1600 不变；未触碰 OTG/PHY/链路/背光/电压 | 通过 |
| 未越界 | 未做代码实现/安装；未宣称 1440 已修复；失败后仍要求停止并保留回滚 | 通过 |

## 2. 验收结论

**通过（后续研究报告验收）。** `DCSURF_ADDR_CONFIG`（需求 `0x21002`、现场
live `0`）是当前最具体的 1440 候选，建议按报告做 opt-in 受控实验；若实验
仍花屏，则排除该候选并转向 IOSurface/WindowServer 方向。1440 当前仍按默认
禁用，1600×1000 保持不变。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
