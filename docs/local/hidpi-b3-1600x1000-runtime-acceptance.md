# 总指挥验收报告 — B3 1600×1000 硬件写路径检查

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-1600x1000-runtime-report.md`
构建 UUID：`E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1`
基线：`wujie14-680m` @ `9413094`
验证方式：只读运行时检查；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动配置 | 四个 opt-in token 在；UUID 正确；目标 `1600×1000 pixel 3200×2000 120Hz` 可枚举 | 通过 |
| 预装状态 | `PreinstallDone=Yes`、`ScaledCount=2`、ID 200/201 | 通过 |
| B3 写入结果 | `RBFBScaledWrites=1`、`WriteOk=0`、`ReadbackOk=0`、`Active=No` | **未通过** |
| 回滚状态 | `RBFBScaledWhy=9`（`RB_B3_E_RESTORE`）、`RollbackFailures=2`、`Rollbacks=0` | **未通过** |
| 当前显示 | 1280×800 / 2560×1600 @120，Main Display Online；未黑屏、开销正常 | 通过 |
| 回归 | `RBFBAtyShifted=Yes`、`RBFBCurState refused=0`、`PanelSize=300×190`、`AmtrSets/HubpWrites` 正常 | 通过 |

## 2. 验收结论

**未通过（B3 1600×1000 硬件写路径验收）。** 模式切换尝试未成功，读回校验失败，
且回滚校验也未通过；虽然当前显示仍停留在 native 1280×800 且桌面可用，
但 `RBFBScaledRollbackFails=2` 表明恢复路径需要先修正。按安全规则停止
模式切换，禁止继续尝试其他 scaled 档位或进入下一阶段，直至子代理修复读回/
恢复逻辑并重新验收。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
