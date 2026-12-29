# 总指挥验收报告 — 诊断发布修复实机复测运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-defer-publish-runtime-report.md` 及提交 `8d1c14e`
基线：`wujie14-680m` @ `51f8c1a`
运行构建：UUID `B7661C3D-C877-3105-9676-6CC13F964903`，boot-args 含 `-rbgpufb3defer`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 文件存在与顺序 | 总指挥确认 `/tmp/rb-defer-pub-after-1..4.txt` 存在，mtime 14:24–14:27 递增，与 4 次切换顺序一致 | 通过 |
| 逐次发布值 | 亲自抽取：after-1 `Active=Yes/Idx=1/Writes=2/CapPlan=3199/3200 Bad=0`；after-2 `Yes/0/3/2879/2880 Bad=0`；after-3 `No/0/3/Restores=1/2879/2560 Bad=1`；after-4 `Yes/0/4/2879/2880 Bad=0`，与报告一致 | 通过 |
| 发布修复验证 | 对比 3bnd-ix 修复前快照，`RBFBScaledActive/ActiveIdx/Writes` 现在每次切换后即时对应实际档位，无一次滞后 | 通过 |
| 计数对应 | Defer `Prepares 2→3→4→5`、`Commits 2→3→3→4`、`Restores 0→0→1→1`；RESTORE 只增 Restores 不增 Writes，符合 3bnd-iy 修正 | 通过 |
| 1280 `Bad=1` | 与 3bnd-ix 既有过渡一次性计数一致，切换 4 后归零，非本次回归 | 通过 |
| 结论边界 | 未覆盖睡眠/唤醒、无 flip、长时、逐帧录屏；未宣称完整验证 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`8d1c14e`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，含用户目视“4 次均无花屏”的实机观测 | 通过 |

## 2. 验收结论

**通过（3bnd-iz 运行时验证）。** 3bnd-iy 的 `b3Publish()` 修复在 4 次切换中
确认生效：`RBFBScaled*`/`RBFBCap*` 即时反映最近一次提交，无发布滞后；3 APPLY
+ 1 RESTORE 全部成功、`Aborts=0/Pending=0/Why=0`，pitch 合同正确，用户目视
4 次切换均无花屏。1280 的 `FlipPitchBad=1` 为已知 restore 过渡一次性计数，
非回归。`-rbgpufb3defer` 仍保持 opt-in；是否默认化待后续决定。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
