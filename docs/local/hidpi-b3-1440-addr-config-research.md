# 子代理研究报告 — 1440×900 后续研究：HUBP DCSURF_ADDR_CONFIG 候选

> 说明：子代理因上游免费模型限流未能启动，本报告由总指挥按同一任务清单代行完成。
> 只读研究：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 1440×900 后续根因研究
- 基线：`wujie14-680m` @ `f23cb10`
- 对应现场：`docs/local/hidpi-b3-1440-diag-runtime-report.md`

## 2. 既有现场证据（3bnd-ig 诊断）

1440 失败时 `RBFBCap*` 已经给出：

- 计划/实际 DSCL words 一致：`HRatio/VRatio/HInit/VInit/VInitBot/TapCtl/
  RecoutSize/MpcSize` 等逐项相同；
- HUBP `SURFACE_CONFIG=8`、`TILING_CONFIG=128`、`ADDR_CFG=0`；
- `WriteOk=1`、`ReadbackOk=1`、`Why=0`、`RollbackFails=0`；
- 因此不是“写不进去/读回不一致”；花屏发生在已一致写入的硬件状态上。

## 3. 旧分支文献中的关键差异

`/Users/monoku/Desktop/Radeonized copy/docs/local/b3-hubp-tiling-report.md`
给出 A 级 Linux v6.6 推导：对 2880×1800 ARGB8888 线性面，HUBP
`DCSURF_ADDR_CONFIG` 的需求值为 **`0x21002`**（由 `GB_ADDR_CONFIG=0x242`
推出），而本机实测 live 值为 **`0`**；`TILING_CONFIG`（0x80）和
`SURFACE_CONFIG`（8）与需求一致。该报告明确把 `ADDR_CONFIG` 列为唯一
A 级字面差，但尚未做运行时因果实验。

本次现场 `RBFBCapHubpAddrCfg=0` 与上述文献一致：B3 写入的 HUBP 寄存器集
一直不包含 `DCSURF_ADDR_CONFIG`，因此无论 1600 还是 2880 档，field 都
保持启动值 0。**下一步应把“写入 0x21002 后 1440 是否恢复”作为可证伪
实验，而不是继续改 DSCL 系数或 nominal。**

## 4. 建议实验设计

1. 在 `b3ApplySlot` 写入 HUBP pitch/viewport 的同时，增加对
   `DCSURF_ADDR_CONFIG` 的写入：
   ```
   regs[seg + rb_hubp_dw(0, RB_HUBP_REG_ADDR_CFG)] = 0x21002;
   ```
   并在 `b3RestoreNative`/`rb_dscl_snapshot` 中纳入该字的快照与恢复
   （当前已有 `hubp_addr_config` 快照字段，但 apply 未写该字）。
2. 先只在 `-rbgpufb1440diag` + 1440 诊断路径上启用该写入，避免对已
   工作的 1600 档引入未验证变化；若实验成功，再评估是否给 1600 也
   固定写入 0x21002。
3. 每次 apply 后在 `RBFBCapHubpAddrCfg` 读回确认 = 0x21002；失败时仍
   由现有 rollback 恢复 snapshot。
4. 若写入 0x21002 后 1440 仍花屏，则 `ADDR_CONFIG` 出局，下一步转向
   IOSurface 行距/tiling 与 WindowServer 状态（现场已确认 cut-back
   到 native 后合成器可能冻结，需重启）。
5. 该实验仍保持 1440 默认禁用；不触碰 OTG 时钟/PHY/链路/背光/电压，
   仅新增 HUBP0 的既有 surface-config 字段写入。

## 5. 结论

当前最具体、证据最强的 1440 候选是 **HUBP `DCSURF_ADDR_CONFIG` 未写入
（需求 0x21002，live 0）**。建议按上述受控实验验证；在实验确认前，
1440 仍保持禁用，1600 档不变。
