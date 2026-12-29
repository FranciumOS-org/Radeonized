# 总指挥验收报告 — deferred B3 逐次切换快照只读分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-switch-defer-snapshots-report.md` 及提交 `54b939d`
基线：`wujie14-680m` @ `60a5a92`
运行构建：UUID `5C1A480E-86EA-3D64-BAA4-16D063CD4185`，boot-args 含 `-rbgpufb3defer`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 快照文件 | 总指挥确认 `/tmp/rb-defer-before/after-1..4.txt` 8 个文件均存在，mtime 13:17–13:24 与切换顺序一致；先前 3bnd-iw 的“未找到”由本次分析覆盖修正 | 通过 |
| 逐次稳态 | 总指挥抽检 after-3/before-4：`FlipPitch=2560`、`Exp=2560`、`Bad=1`、`Sets=615→679`（不增长），报告正确；1600/1440/最终 1440 为 3200/2880/2880 且 `Bad=0` | 通过 |
| 计数核对 | 逐次增量对应 3 APPLY + 1 RESTORE（另含 boot 首次 APPLY）；`Pending=0`、`Aborts=0`、`Why=0` 全程 | 通过 |
| 诊断发布缺口 | 逐次快照证实 `b3DeferCommitWithFlip()` 未 `b3Publish()`，`RBFBScaled*`/`Cap*`/`Switch*` 落后于实际；`Exp` 与 CG 用来推断内存真实状态 | 通过 |
| 结论边界 | 明确保留未验证项（睡眠/无 flip/长时/逐帧视觉/读回弱化），未把目视无花屏夸大为完整验证 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`54b939d`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，区分用户实机观测与文件实测读数/分析判读 | 通过 |

## 2. 验收结论

**通过（3bnd-ix 逐次快照分析）。** 4 次切换逐次确认稳态 pitch 合同；
`-rbgpufb3defer` 下 3 APPLY + 1 RESTORE 全部成功、无 abort/pending，用户目视
均无花屏。新发现：1440→1280 restore 后 `RBFBAmtrFlipPitchBad=1`（过渡一次性
计数，稳态不增长，切换 4 后归零），诊断发布陈旧仍存在。功能结论仍成立，
但保持 opt-in，不建议在补诊断发布补丁及补充睡眠/无 flip/长时验证前默认化。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
