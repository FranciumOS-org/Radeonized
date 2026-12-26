# 总指挥验收报告 — B3 可见性修复后只读运行时验证

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-visible-fix-runtime-report.md`
实现提交：`ab387d0`
基线：`wujie14-680m` @ `c650adb`
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数/UUID | 四个 opt-in token 在；UUID `E19B7214-3B7E-349E-B5C3-C2CAC2CC01A1` 与修复构建一致 | 通过 |
| 预装内部 | `RBFBPreinstallDone=Yes`、`Tiers=4`、`Why0/1=0`、`ScaledCount=2`、`Id0=200`、`Id1=201` | 通过 |
| 可见性结果 | `CGDisplayCopyAllDisplayModes` 仍只有 7 个 native 2560×1600 模式；未出现 1440×900/1600×1000 scaled 模式 | **修复未生效** |
| flags 改动 | native flags 已是 0x3；NotPreset 已从 B3 flags 移除 | 记录准确 |
| 启动安全 | `RBFBScaledWrites=0`、`RBFBScaledActive=No`、`ReadbackOk=0`、回滚计数 0 | 通过 |
| 回归 | `RBFBTimingReady=Yes`、`RBFBAtyShifted=Yes`、`AmtrSets=HubpWrites=29868`、`RBFBCurState refused=0`、`PanelSize=300×190`、显示在线 | 通过 |

## 2. 验收结论

**通过（只读验证报告），但 B3 可见性修复未达成。** 去掉 NotPreset 后 CG
仍只列 7 档 native 模式；`RBFBScaledCount=2` 只在 kext 内部。启动没有硬件写入，
无回归。下一步应针对 CoreGraphics 模式枚举/过滤继续定位，当前不得进入模式选择
或宣称支持额外 HiDPI 档位。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
