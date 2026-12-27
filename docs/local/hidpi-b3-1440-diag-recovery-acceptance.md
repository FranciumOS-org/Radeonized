# 总指挥验收报告 — 1440×900 诊断采集与恢复兜底

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-diag-recovery-report.md` 及提交 `209da88`
基线：`wujie14-680m` @ `29f8f7c`
范围：诊断采集/恢复兜底实现与静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 根因复核 | 报告正确排除 `Write/Readback/Why` 失败、`_116` 9:8 系数缺失、DSCL_UPDATE 假说；指出旧 `RBFBHubp*` 缓存读数不能证明活配置，并保留 HUBP 活面/行距/DMUB/WindowServer 候选 | 通过 |
| 默认安全 | 1440 仍默认禁用；仅 `-rbgpufb1440diag` + `-rbgpufbscaledwrite` 同时存在才临时进入诊断 tier | 通过 |
| 恢复兜底 | `b3RestoreNative` 最多重试 2 次并记录 retries；无论成败清除 `scaledActive/ActiveSlot`，不留下“看似 active”的驱动状态 | 通过 |
| 诊断键 | `RBFBCap*` 持续保留最近一次 scaled 尝试的 HUBP/SURFACE_CONFIG/ADDR_CONFIG/TILING/pitch/viewport 与完整 DSCL plan/actual words，切回 native 后仍可读 | 通过 |
| 硬件边界 | 写集仍仅 HUBP0/DPP0 DSCL + 既有 OTG master lock；未新增 OTG 时钟/光栅/PHY/链路/背光/电压写 | 通过 |
| 测试/构建 | `make hosttest` 665 ok / 0 FAIL；break-it 真实 `FAIL b3:595` 后恢复通过；`make fbkext` 成功 UUID `52D64E5C-F186-3E2C-8440-21B11BF223E0` | 通过 |
| 诚实边界 | 未宣称修复 1440；明确恢复兜底只保证驱动状态可逆，不承诺 WindowServer 冻结恢复 | 通过 |

## 2. 验收结论

**通过（诊断采集与恢复兜底实现/静态验收）。** 1440 根因仍未定位，但已具备
opt-in 现场采集完整 HUBP/DSCL 数据的诊断构建，并改进了失败后恢复驱动的
确定性。下一步由用户启用诊断 token 重现 1440，并通过 `RBFBCap*` 与
`RBFBScaledRestoreRetries` 采集现场后再决定根因修复；当前默认仍只保留
已验证的 1600×1000 档。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
