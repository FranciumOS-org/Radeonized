# 总指挥验收报告 — 切换“变暗过渡”只读实验运行时分析

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-mode-fade-runtime-report.md` 及提交 `a1764a3`
基线：`wujie14-680m` @ `3f13c34`
运行构建：UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 6 份文件核对 | 总指挥复核：`before==idle`、`after-1600==idle-1600`、`after-1440==idle-1440`；`RBFBGammaCalls` 全程 0；`BlParmSets 213→221→229`、`BlSets 215→224→233`、`HistCount 216→225→234`、`LastLevel=24576`；与报告一致 | 通过 |
| Ring 解码 | 报告给出 16 字节条目格式（ms/key/asked/applied），用启动 ramp 验证格式；两次切换各新增 9 条全部 `asked=applied=24576`，未见过渡性低值；总指挥抽检 blob 末段与描述一致 | 通过 |
| H1/H2 判定 | 判定正确：H1（gamma）不支持；H2 仅证实背光参数在切换后被同值重新应用，不能证明 fade | 通过 |
| 结论边界 | 未把“没有 fade 请求”等同于“真 Mac 无 fade”；保留 H3 HUBP0 blank/H4 完整 modeset 方向；未宣称实现过渡 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`a1764a3`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板，含用户实机观测/文件读数/分析判读 | 通过 |

## 2. 验收结论

**通过（3bnd-jf 运行时分析）。** 本次只读实验排除了 gamma 调用和背光调暗
fade 两条路径：切换时 CoreBrightness/AppleBacklightDisplay 仅以原值（24576）
重新写背光参数，`RBFBGammaCalls` 始终为 0，因此驱动现有接口没有收到变暗
请求。若要实现“先暗再亮”，下一步需批准方案 B（HUBP0 `HUBP_BLANK_EN`
opt-in + 不依赖 flip 的 fail-safe unblank，扩展写集）或接受当前无过渡；
不依赖睡眠。可选的只读复核：在 50% 亮度下重跑切换 A/B 确认同值重写结论。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
