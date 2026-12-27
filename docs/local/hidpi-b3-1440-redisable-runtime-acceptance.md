# 总指挥验收报告 — 1440×900 重新禁用后的启动检查

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-redisable-runtime-report.md`
实现提交：`d1249c1`
基线：`wujie14-680m` @ `a1b5e19`
范围：只读运行时验收；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 加载 UUID | `5C02C8F2-9D00-33BF-A4A5-A88DD4195419` 与禁用构建一致 | 通过 |
| 预装状态 | `PreinstallTiers=3`、`Why0=0`、`Why1=4`、`Why2=4`、`ScaledCount=1`、`ScaledId0=200` | 通过 |
| 设置列表 | 用户肉眼与 CoreGraphics 未过滤枚举一致：仅 `1280×800` 与 `1600×1000`，无 `1440×900` | 通过 |
| 1600 档 | activeIdx=0、`WriteOk=1`、`ReadbackOk=1`、`ScaledWhy=0` | 通过 |
| 回归 | `TimingReady=Yes`、`AtyShifted=Yes`、`CurState refused=0`、`PanelSize=300×190` | 通过 |

## 2. 验收结论

**通过（安全禁用后的运行时验收）。** 1440×900 已从系统设置与预装中移除，
1600×1000 保持正常工作，既有修复无回归。1440 根因未闭合，保持禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
