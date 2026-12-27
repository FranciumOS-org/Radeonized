# 总指挥验收报告 — 1440×900 ADDR_CONFIG 实验现场结果

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-addr-config-result-report.md`
构建 UUID：`0597886C-1B98-3944-83EA-AE22C19A390C`
基线：`wujie14-680m` @ `c2347d8`
范围：只读现场检查验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 实验写入 | `RBFBCapHubpAddrCfg=135170`（0x21002）、`CapWriteOk=1`、`CapReadbackOk=1`，说明 ADDR_CONFIG 已写入并读回 | 通过 |
| 结果 | 1440 仍然花屏；`Idx=0`、`Why=0`、`RestoreRetries=0` | 记录准确 |
| 假说判定 | `ADDR_CONFIG` 假说被正确排除；与前面排除的系数、DSCL_UPDATE、SURFACE/TILING 一致 | 通过 |
| 安全建议 | 建议移除 `-rbgpufb1440diag`，保持 1440 默认禁用、仅保留 1600 | 通过 |

## 2. 验收结论

**通过（实验现场报告验收）；1440×900 仍不可用。** 受控实验按设计执行且
ADDR_CONFIG 已成功写入 0x21002 并读回，但花屏未消失；该候选排除。后续
需转向 WindowServer/IOSurface 行距/布局及失败后合成器状态，当前继续保持
1440 禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
