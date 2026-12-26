# 总指挥验收报告 — 回退 3bnd-hy 逻辑尺寸元数据修改

日期：2026-12-26
验收对象：`docs/local/hidpi-b3-logical-revert-report.md` 及回退提交 `a13fe11`
基线：`wujie14-680m` @ `1c37688`
范围：回退一项不正确的元数据修改；不含后续光标诊断。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 回退范围 | `git revert f1f8b97` 只还原 `RBAMDFramebuffer.cpp` 的 scaled nominal/flags，其他 B3/光标/文档提交未动 | 通过 |
| 恢复内容 | `getInformationForDisplayMode`/`validateDetailedTiming` 已恢复 `nominal=scaled_w/h` 与 `hidpiArmed` 门控 flags | 通过 |
| 构建/测试 | `make hosttest` 全部通过；`make fbkext` 成功 UUID `6FD45046-6349-3C7A-A976-7664177CA9B1` | 通过 |
| 边界 | 报告明确未实机验证；光标范围/点击错位问题仍作为独立问题保留 | 通过 |
| 安全 | 未改硬件写路径、未安装/加载 kext、未改 boot-args | 通过 |

## 2. 验收结论

**通过（回退验收）。** 3bnd-hy 的 nominal/HiRes 元数据改动已撤回，恢复到
之前能正常显示 1600×1000 的版本；下一步由用户安装新构建确认显示恢复，
然后按已验收的 mismatch 分析继续以 raw cursor 坐标诊断方式处理光标范围问题，
不再修改模式元数据。

**总指挥签名：Particle-1（总指挥） 2026-12-26**
