# 总指挥验收报告 — 延迟 B3 写 `-rbgpufb3defer` 默认开启

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-defer-default-report.md` 及提交 `ba5b2a1`
基线：`wujie14-680m` @ `f6fc704`
范围：源码/静态验收 + 用户默认化实机验证准备；不含用户实机读数。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 默认表提升 | `rb_default_on_tokens[]` 加入 `-rbgpufb3defer`（60→61），派生负 token 为 `-rbgpunofb3defer`；`argOn()`/`b3DeferArmed` 门控表达式未改 | 通过 |
| 默认生效条件 | 仍需 `scaledWriteArmed && amtrArmed && hubpArmed`；B3 档位 4 个 opt-in token 未默认化；正 token 冗余存在仍可用；`-rbgpustock`/`-rbgpuoff` 下关闭 | 通过 |
| 默认路径与写集 | 未改硬件写逻辑、未新增硬件写、未改默认路径/1440/1600/1280 行为 | 通过 |
| hosttest | 总指挥复跑：`hosttest: all passed` | 通过 |
| break-it | 总指挥独立把默认表项改名后出现真实 `FAIL 3bnd-ja: -rbgpufb3defer is default-on and disarmed by -rbgpunofb3defer`、`hosttest: 1 FAILED`；恢复后全通过 | 通过 |
| fbkext 构建 | `make fbkext` 成功；UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613` 与报告一致 | 通过 |
| 报告判读表 | **两处沿用旧错误需修正（非阻塞）**：`RBFBScaledWrites` 只在 APPLY 增加（RESTORE 只增 `ScaledRestores`）；原生 1280 `RBFBCapPlanHubpPitch` 保留上次 APPLY 的 2879。实机判读以 3bnd-iy/iz 修正为准 | 需注意 |

## 2. 验收结论

**通过（3bnd-ja 默认化实现/静态验收）。** 默认开启改动最小且不影响 B3
opt-in 门控，回滚路径明确（`-rbgpunofb3defer` 或移除 B3 token）。批准用户
安装 UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`，重启前移除冗余正 token
`-rbgpufb3defer`，重启后确认 `RBFB3DeferArmed=Yes`，并复测 4 次切换无花屏、
发布值即时正确。用户实测前不宣称默认化已实机验证。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
