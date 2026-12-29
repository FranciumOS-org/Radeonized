# 总指挥验收报告 — 切换分辨率后菜单栏亮度显示 100% 诊断

日期：2026-12-29
验收对象：`docs/local/hidpi-b3-switch-brightness-sync-diagnosis-report.md` 及提交 `d8a0031`
基线：`wujie14-680m` @ `932eb65`
范围：只读诊断/采集方案评审；无源码/测试/硬件改动；尚无 30% 场景实机读数。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 现象记录 | 用户报告：1440 调至约 30% → 切 1600 → 实际亮度仍 30%、系统设置滑块约 30%、顶部菜单栏 100%；报告如实记录 | 通过 |
| 静态梳理 | 报告梳理 driver 亮度路径（`blSetLevel`、`RBFBBl*`、`publish()`）、3bnd-jf 的切换时背光参数重写来自外部客户端 `doIntegerSet()` 重新同步，`doUpdate()`/`publish()` 只发布不写硬件 | 通过 |
| 候选与边界 | 候选 C1–C6 均为待验证假设并注明依据；未预设 100%==65536（3bnd-jf 在 100% 时读 24576）；未下结论 | 通过 |
| 采集步骤 | 给出基线 → 切到 1600（early + 10s）→ 对比 `AppleBacklightDisplay`/`AppleDisplay` 的 `IODisplayParameters`、`RBFBBl*`、`RBFBBlHistRing` Python 解码、可选日志、判读表、只读回滚 | 通过 |
| 改动范围 | 仅提交 `docs/JOURNAL.md`（`d8a0031`）；未改源码/测试/硬件；未提交 docs/local 报告（由总指挥提交） | 通过 |
| 报告格式 | 符合模板；未把未采集归因写成结论 | 通过 |

## 2. 验收结论

**通过（3bnd-jg 诊断与采集方案）。** 该问题需用户按报告第 4 节在 30% 亮度
下采集前后 `RBFBBl*`、`AppleBacklightDisplay`/`AppleDisplay` 字典与
`RBFBBlHistRing` 才能定位是驱动发布值、消费者缓存还是参数重写。本阶段不改
代码/硬件；若后续需在切换/`publish()` 路径同步亮度，仅涉及只读发布逻辑时
仍须另开修复阶段评审。

**总指挥签名：Particle-1（总指挥） 2026-12-29**
