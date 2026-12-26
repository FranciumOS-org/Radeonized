# 总指挥验收报告 — HiDPI B2 实机运行时验证

日期：2026-12-26
验收对象：`docs/local/hidpi-b2-runtime-report.md`
实现提交：`79934a5`（分支 `wujie14-680m`）
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数 | `nvram boot-args` 含 `-rbgpufbtiming`、`-rbgpufbscaledtiming`、`-rbgpufbscaler` | 通过 |
| 安装 UUID | AuxKC 中 `RBAMDFramebuffer` 为 `579AD91A-8098-34C8-99C2-65CD408F0026`，与 B2 构建一致 | 通过 |
| B2 是否被执行 | `RBFBValidateCalls=2`、`DryRuns=2`、`Layout=2`、`Why=101`、`Install=0`，证明 OS 发起 preflight 且纯校验全部通过但未安装 | 通过 |
| 请求几何 | `ReqW/H=2560/1600`、`ScaledW/H=2560/1600`、insets 0、flags 0 | 通过 |
| 无新档位 | CoreGraphics 枚举仍为 7 档，全部 2560×1600；未见 1440×900 等 scaled 档 | 通过 |
| 回归 | `RBFBAtyShifted=Yes`、`RBFBAmtrSets=15465`、`RBFBHubpWrites=15466`、`RBFBPanelSizeW/H=300/190`、`RBFBCurState refused=0` | 通过 |
| 只读边界 | B2 未实现任何缩放/DCN/HUBP/DPP 写入；`Install=0` 且始终返回 unsupported | 通过 |
| 未越界 | 报告明确 `ScaledW/H=2560/1600` 不是实际缩放请求，未宣称支持额外 HiDPI 档位 | 通过 |

## 2. 验收结论

**通过（B2 实机运行时验证）。** B2 的 `validateDetailedTiming` 已被系统实际调用，
传入完整的 0xcc 描述且纯校验通过；系统按预期拒绝安装（`Why=101`、`Install=0`），
模式列表和既有 ATY/光标/显示管线/EDID 修复均无回归。B3 尚未实现，需先解决
真实 scaler 写入路径、HUBP/DPP 字段与回滚问题后再立项。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
