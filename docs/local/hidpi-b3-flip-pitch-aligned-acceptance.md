# 总指挥验收报告 — flip pitch 探针按对齐 stride 比较（3bnd-im）

日期：2026-12-28
验收对象：`docs/local/hidpi-b3-flip-pitch-aligned-report.md` 及提交 `d2bbc9c`
基线：`wujie14-680m` @ `0021847`
范围：只读探针期望值修正/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 探针修正 | `scaledActive` 时 `PitchExp = rb_dscl_aligned_stride_px(scaled_w)`，1600 得 3200、1440 得 2944；native 仍 geoW=2560 | 通过 |
| 仅只读 | 仅改 `setAttribute('amtr')` 期望值与 hosttest 断言；无寄存器写、无默认 token 改动 | 通过 |
| 测试/构建 | `make hosttest` 全通过；break-it 出现 3 个真实 FAIL 后恢复；`make fbkext` UUID `D1225267-73E7-3670-99A9-33FD2666D561` | 通过 |
| 边界 | 1440 仍默认禁用；未宣称 1440 修复 | 通过 |

## 2. 验收结论

**通过（探针期望值修正实现/静态验收）。** 新期望值可正确区分 1440 的
对齐 stride 2944 与原生 2880；待用户安装后采集 `RBFBAmtrFlipPitch*`，
以确定 WindowServer 是否按对齐面提交翻转以及是否还需要调整 DPP 缩放宽度。

**总指挥签名：Particle-1（总指挥） 2026-12-28**
