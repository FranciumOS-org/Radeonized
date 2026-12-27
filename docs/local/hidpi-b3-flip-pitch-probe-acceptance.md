# 总指挥验收报告 — 只读 flip pitch 探针（3bnd-ii）

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-flip-pitch-probe-report.md` 及提交 `134199f`
基线：`wujie14-680m` @ `db8ee68`
范围：只读探针实现/静态验收；不含实机读数。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 探针范围 | 只在 `setAttribute('amtr')` 取得 `_AMD_PIPE_FLIP` 指针后读取 `+0x14`；不写寄存器、不改 flip 语义 | 通过 |
| 判定逻辑 | 期望宽度：scaledActive 时为 scaled slot backing（2880/3200），否则 geoW；不一致计数 | 通过 |
| 诊断 | 发布 `RBFBAmtrFlipPitch/PitchExp/PitchSets/PitchBad`，未捕获时 `Sets=0` 可读 | 通过 |
| 默认安全 | 未启用 1440，未改默认 token/显示路径；hosttest 全通过；`make fbkext` UUID `83AEA7DA-2BF4-3E4A-8124-C09FEC58AD3F` | 通过 |
| 边界 | 明确未实机验证，未宣称修复 1440 | 通过 |

## 2. 验收结论

**通过（只读探针实现/静态验收）。** 新诊断可量化 WindowServer 实际翻转
资源 pitch 是否等于 2880/3200；待用户安装后采集 `RBFBAmtrFlipPitch*` 判断
1440 行距假说。1440 仍保持禁用。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
