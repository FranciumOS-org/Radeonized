# 总指挥验收报告 — HiDPI B1 实机运行时验证

日期：2026-12-25
验收对象：`docs/local/hidpi-b1-runtime-report.md`
实现提交：`210e5c1`（分支 `wujie14-680m`）
验证方式：只读根运行时命令；未修改源码、未安装、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数 | `nvram boot-args` 包含 `-rbgpufbtiming`；无旧 workaround token 残留 | 通过 |
| 安装 UUID | AuxKC 中 `RBAMDFramebuffer` 为 `F2F9DE60-08F5-3934-B0EC-4AC015C6EF9D`，与 B1 构建一致 | 通过 |
| B1 功能 | `RBFBTimingReady=Yes`、`ConvertWhy=0`、`Why=0`、`H=2560`、`V=1600`、`Clock=537000001 Hz`、`Asks=14`、`Valid=8` | 通过 |
| 模式不变 | CoreGraphics 枚举 7 档，全部 2560×1600，无新增 scaled 档 | 通过 |
| 回归检查 | `RBFBAtyShifted=Yes`、`RBFBAmtrSets=42862`、`RBFBHubpWrites=42864`、`RBFBPanelSizeW/H=300/190`、`RBFBCurState reserved=1 refused=0` | 通过 |
| 只读边界 | 本阶段代码仅读取 OTG0 并转换，无 DCN/HUBP/DPP/OTG 写入；运行时未见异常 | 通过 |
| 未越界 | 报告未宣称支持额外 HiDPI 档位；B2/B3 明确未实现 | 通过 |

## 2. 验收结论

**通过（B1 实机运行时验证）。** 本阶段只读 detailed timing 接口在实机被 OS
调用，返回与 native 面板一致的 2560×1600 时序；现有模式列表、
ATY/光标/显示管线及 EDID 尺寸修复均无回归。批准进入 B2 设计/实现。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
