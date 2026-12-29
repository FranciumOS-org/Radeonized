# 总指挥验收报告 — 默认开启 deferred B3 写实机复测

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-defer-default-runtime-report.md` 及提交 `090b66a`
基线：`wujie14-680m` @ `f10d623`
运行构建：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`，boot-args 中无 `-rbgpufb3defer`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 默认开启证据 | 用户命令输出 `token removed`（正 token 不在 boot-args），AuxKC UUID 为新构建；重启后 `RBFB3DeferArmed=Yes`、`Prepares=1`、`Commits=1` | 通过 |
| 逐次快照 | 总指挥与子代理分别读取 `/tmp/rb-defer-default-after-{1..4}.txt`：1600 `Yes/1/3199/3200 Bad0`；1440 `Yes/0/2879/2880 Bad0`；1280 `No/0/2879/2560 Bad1/Restores1`；最终 1440 `Yes/0/2879/2880 Bad0`，与报告一致 | 通过 |
| 计数对应 | `Prepares 2→3→4→5`、`Commits 2→3→3→4`、`Restores 0→0→1→1`；全程 `Aborts/Pending/Why=0` | 通过 |
| 判读修正 | 报告采用 3bnd-iy/iz 修正后的口径（Writes 仅 APPLY 增；1280 CapPlan 保留 2879；Bad=1 为既有 restore 过渡计数） | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`090b66a`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 结论边界 | 保留未覆盖项（睡眠唤醒、无 flip、长时、逐帧/录屏）；未夸大 | 通过 |

## 2. 验收结论

**通过（3bnd-jb 实机复测）。** `-rbgpufb3defer` 默认开启在无正 token 下确认
生效（Armed=Yes，boot apply 命中）；4 次切换发布值/稳态与计数完全对应、无
abort/pending、pitch 合同正确，用户目视 4 次均无花屏。延迟 B3 写默认化验证
通过。仍为已知边界：1280 restore 过渡 `FlipPitchBad=1` 历史计数；睡眠唤醒、
无 flip、长时稳定性未验证；回滚仍可加 `-rbgpunofb3defer`。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
