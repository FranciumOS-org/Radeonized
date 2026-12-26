# 总指挥验收报告 — B3 多档预装只读运行时验证

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-tiers-runtime-report.md`
实现提交：`753dcd4`
基线：`wujie14-680m` @ `78f1764`
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数 | 四个 opt-in token 全在；`rbgpuvblhz=119854` 保留 | 通过 |
| 加载 UUID | `B97A4506-A163-3DA2-AE3B-D6AB089DEE4C` 与多档预装构建一致 | 通过 |
| 预装内部状态 | `RBFBPreinstallDone=Yes`、`Tiers=4`、`Why0/1=0`、`Why2/3=4`、`ScaledCount=2`、`Id0=200`、`Id1=201` | 通过 |
| 启动安全 | `RBFBScaledWrites=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`、`Rollbacks=0`、`RollbackFails=0` | 通过 |
| 枚举可见性 | CoreGraphics 只枚举 7 个 2560×1600 原生模式，未出现 1440×900 / 1600×1000 等 scaled 模式 | **未达成**（记录属实） |
| 回归 | `RBFBTimingReady=Yes`、`RBFBAtyShifted=Yes`、`AmtrSets/HubpWrites` 增长、`RBFBCurState refused=0`、`PanelSize=300×190`、显示在线 | 通过 |
| 边界 | 未宣称 B3 可用；硬件写路径未执行 | 通过 |

## 2. 验收结论

**通过（只读验证报告本身），但 B3 多档可见性未达成。** 预装在 kext 内部成功
注册 2 个 scaled 模式（ID 200/201），但 CoreGraphics 仍只列出 7 个原生模式，
且启动时无任何 B3 寄存器写入。当前不能宣称支持 1440×900 / 1600×1000 等额外
HiDPI 档位。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
