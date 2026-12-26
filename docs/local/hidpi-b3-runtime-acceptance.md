# 总指挥验收报告 — HiDPI B3 实机只读运行时验证

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-runtime-report.md`
实现/安全修复提交：`c1d5c5f`、`0f16e92`
分支：`wujie14-680m`
验证方式：只读运行时命令；未修改源码、未安装、未改 boot-args、未切换模式。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 启动参数 | 含 `-rbgpufbtiming`、`-rbgpufbscaledtiming`、`-rbgpufbscaler`、`-rbgpufbscaledwrite` 与 `rbgpuvblhz=119854` | 通过 |
| 加载 UUID | AuxKC 中 framebuffer UUID 为 `17282481-AA65-3456-B3AB-45F099F8D685`，与安全修复构建一致 | 通过 |
| setDetailedTimings 入口 | 被调用 1 次、1 个 timing、B3 层 Why=0；内部 `IOFramebuffer::setDetailedTimings` 返回 `0xE00002C7`（Unsupported） | 记录准确 |
| B3 写入路径 | `RBFBScaledWrites=0`、`RBFBReadbackOk=0`、`RBFBScaledActive=No`、`RBFBScaledRollbacks=0`、`RollbackFails=0`：**未执行任何 B3 寄存器写入/读回/回滚** | 通过（未触发） |
| 可见模式 | CoreGraphics 仍枚举 7 档，全部 2560×1600；无新 scaled 模式 | 通过 |
| 回归 | `RBFBAtyShifted=Yes`、`RBFBCurState refused=0`、`RBFBPanelSizeW/H=300/190`、`RBFBTimingReady=Yes`、显示在线 | 通过 |
| 边界诚实性 | 报告明确 B3 硬件路径未验证，未宣称支持 1440×900/2880×1800 等额外档位 | 通过 |

## 2. 关键发现与尚未闭合项

1. B3 的 `setDetailedTimings` 入口已收到 OS 提交（`SetTimingCalls=1`、`Modes=1`），
   但基类 `IOFramebuffer::setDetailedTimings` 返回 `kIOReturnUnsupported`
   （`RBFBSetTimingBaseRet=0xE00002C7`），因此 OS 未采纳新模式；CoreGraphics
   仍只显示 7 个 2560×1600 模式。
2. `RBFBValidateWhy=14`（`RB_B3_VALIDATE_E_PLAN`）对应 OS 送来的
   2560×1600 1:1 请求，plan 因 `src <= dst` 被拒绝，未安装。
3. 因为没有任何 scaled 模式被系统接受并选中，`b3ApplySlot` 从未执行，
   **HUBP/DPP 写入、读回与回滚仍未在硬件上验证**。

## 3. 验收结论

**通过（只读运行时检查阶段），但不批准宣称 B3 已可用。** 本次启动没有触发
B3 寄存器写入，显示与既有修复无回归；同时确认 OS 尚未接受 scaled timing。
下一步需要先解决 `RBFBSetTimingBaseRet=Unsupported`（基类拒绝）以及真实的
scaled 请求（例如 1440×900 / 2880×1800）路径，才能进行 B3 硬件验证；
在此之前维持 `-rbgpufbscaledwrite` 关闭作为日常配置。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
