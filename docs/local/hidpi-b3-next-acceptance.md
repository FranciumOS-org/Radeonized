# 总指挥验收报告 — HiDPI B3 下一步（启动预装与可见模式暴露）

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-next-report.md` 及提交 `964348d`
基线：`wujie14-680m` @ `3303563`
范围：B3 启动预装/枚举集成；不含实机选择 scaled 模式后的硬件写验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 阶段范围 | 新增 `b3Preinstall()` 及纯 helper；移除对基类空存根 `IOFramebuffer::setDetailedTimings()` 的无效调用；无新的硬件写路径 | 通过 |
| 默认边界 | 预装要求 `-rbgpufbscaledwrite`、`-rbgpufbscaledtiming`、B1 timing ready、`-rbgpufbscaler`；token 关闭时不预装，默认行为不变 | 通过 |
| 预装安全 | 启动预装只用 native V2 合成 2880×1800 候选并走现有 slot/plan 校验；不写任何寄存器；不覆盖 native 模式表 | 通过 |
| 校验语义 | 1:1 native 请求仍被 `validateDetailedTiming` 以 `Why=14` 拒绝；只有 B3 write arm 开启且 plan 有效才可成功 | 通过 |
| 诊断 | 新增 `RBFBPreinstallDone/Why`、`RBFBSetTimingBaseCalled`；既有 B3/B2 键保留 | 通过 |
| 测试/构建 | `make hosttest` all passed；break-it 出现 `FAIL b3:201 ... PREINSTALL_E_WRITE` 后恢复通过；`make fbkext` 成功 UUID `0CA9A228-B0B8-3CF0-8FD5-E72C0404F4DF` | 通过 |
| 未越界 | 报告未宣称实机可见或硬件可用；明确下一步先做只读枚举确认 | 通过 |

## 2. 验收结论

**通过（启动预装实现/静态验收）。** 预装逻辑修复了“迟到 `setDetailedTimings`
不会被枚举”的路径，且不写硬件。仍必须在实机重新安装新 UUID，确认
`RBFBPreinstallDone=Yes`、CoreGraphics 出现 2880×1800/1440×900 逻辑档位，
再做模式选择与硬件写读回；在此之前保持默认（移除 B3 token）或仅做只读检查。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
