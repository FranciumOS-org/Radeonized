# 总指挥验收报告 — 切换过渡最小安全修复原型（opt-in 延迟写）

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-switch-fade-fix-report.md` 及提交 `5bc184b`
基线：`wujie14-680m` @ `34347d4`
范围：代码/静态验收 + 用户 opt-in 实机验证准备；不含用户实机视觉观测。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 方案与用户观察对应 | 针对“正规 Mac 变暗再变亮；本机花屏后切换”，选择延迟 B3 写到 setDisplayMode 后首个 `amtr` flip，与主面地址同锁提交，消除“新 pitch 扫描旧 surface”窗口 | 通过 |
| 写集安全 | 延迟提交只复用既有 HUBP0/DPP0 DSCL 寄存器 + OTG master lock + `hubpProgram(mc)` 地址写；未写 `HUBP_BLANK_EN`、OTG 时钟/光栅、PHY、DP link、背光、电压、gamma LUT | 通过 |
| 默认路径不变 | 新 token `-rbgpufb3defer` 默认关闭，且需 `scaledWriteArmed && amtrArmed && hubpArmed`；未启用时 `b3ApplySlot`/`b3RestoreNative` 原路径不变；1440/1600 合同未改 | 通过 |
| token 前缀检查 | defaults_test 已加入 known 表并断言 opt-in、无前缀冲突 | 通过 |
| hosttest | 总指挥复跑：`hosttest: all passed` | 通过 |
| break-it | 总指挥独立破坏边界守卫（放宽 slot/count、去掉 MAX_MODES 兜底）后出现真实 `FAIL b3:698: !rb_b3_defer_begin_apply(&d, 4u, 4u)`、`hosttest: 1 FAILED`；恢复后全通过（注：仅放宽 `slot>=count` 不触发，因为 `slot>=RB_B3_MAX_MODES` 兜底仍拒绝 slot=4；已确认边界测试有效） | 通过 |
| fbkext 构建 | `make fbkext` 成功；UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185` 与报告一致 | 通过 |
| 风险披露 | 报告明确：首个新档 `amtr` 未到来则 pending；`amtr` 路径无等待循环、读回弱于原路径；不产生变暗/淡入淡出；失败路径可能停留 pending，仅 opt-in 实验 | 通过 |
| 报告格式 | 符合模板，包含用户步骤、判读表、回滚路径；未把预测写成实测 | 通过 |

## 2. 验收结论

**通过（3bnd-iv 原型实现/静态验收）。** 原型为默认关闭的 opt-in 延迟写，
不改变现有 1280/1440/1600 默认行为与 1440 成功合同，写集未越界。批准用户按
报告 5.1–5.2 安装 UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`，先无 token
对照再添加 `-rbgpufb3defer` 做 1440↔1600↔1280 切换与目视验证。
在用户目视确认前不宣称修复成功、不宣称已实现“正规 Mac 的变暗过渡”
（本原型只消除错配窗口；真正 blank 需另行批准 `HUBP_BLANK_EN` 或 gamma 方案）。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
