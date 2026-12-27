# 总指挥验收报告 — 1440×900 HUBP ADDR_CONFIG 受控实验

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-addr-config-test-report.md` 及提交 `a9f3b67`
基线：`wujie14-680m` @ `358c0c4`
范围：受控实验实现/静态验收；不含实机验证。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 实验范围 | 仅在 `b3Diag1440` 且 2880×1800 slot 时写 HUBP0 `DCSURF_ADDR_CONFIG=0x21002`；`b3RestoreNative` 恢复 snapshot 值 | 通过 |
| 默认安全 | 1440 默认禁用，1600 路径未改；未新增 OTG/PHY/链路/背光/电压写 | 通过 |
| 构建/测试 | `make hosttest` 全通过；`make fbkext` 成功 UUID `0597886C-1B98-3944-83EA-AE22C19A390C` | 通过 |
| 判定方法 | 明确 `RBFBCapHubpAddrCfg=0x21002` 读回判读与失败回滚步骤 | 通过 |
| 未越界 | 未安装/加载 kext；未宣称 1440 已修复 | 通过 |

## 2. 验收结论

**通过（受控实验实现/静态验收）。** 作为 1440 根因研究的最具体候选，
HUBP `DCSURF_ADDR_CONFIG=0x21002` 实验已按安全边界实现并保留 opt-in
控制；待用户安装后按报告判读结果，再决定是修复还是排除该假说。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
