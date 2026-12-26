# 总指挥验收报告 — HiDPI B2（validateDetailedTiming dry-run）

日期：2026-12-25
验收对象：`docs/local/hidpi-b2-report.md` 及对应工作树实现
基线：`wujie14-680m` @ `7b751c2`
范围：B2 只读校验/干跑；不含 B3 缩放写入与模式安装。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 阶段边界 | 只新增 B2 纯校验与 `validateDetailedTiming`；未实现 `setDetailedTimings` 成功、模式表扩展、HUBP/DPP/DCN 写入 | 通过 |
| 布局校验 | 编译期断言证明 `IODetailedTimingInformationV2` 0xa0、`IODisplayModeInformation` 0x24、`IOFBDisplayModeDescription` 0xcc；V2 偏移 0x2c 与常量一致 | 通过 |
| 校验语义 | B2 接受 0xa0/0xcc；非缩放字节必须与 native 一致；scaled 0/越界/小于 native/比例 >4x 均有独立拒绝码；NULL/错误 size/未 armed/无 base 各自拒绝；策略强制 `install_decision=0` | 通过 |
| 强制拒绝安装 | `validateDetailedTiming` 任何路径都返回 `kIOReturnUnsupported`，`RBFBValidateInstall` 发布 0；即使全部检查通过也只发布 `RB_B2_DRY_RUN=101` | 通过 |
| 硬件边界 | 无寄存器写；`kIOFBScalerInfoKey` 仅在 `-rbgpufbscaler` 开启时作为声明发布，且显式标注 declaration-only | 通过 |
| 构建/测试 | `make hosttest` 全部通过；break-it 禁用 base-field 比较后出现 2 项 FAIL，恢复后通过；`make fbkext` 成功 UUID `579AD91A-8098-34C8-99C2-65CD408F0026` | 通过 |
| 文档/追溯 | 执行报告按模板落盘；JOURNAL 增加 3bnd-hq；报告未宣称已支持额外 HiDPI 档位 | 通过 |

## 2. 验收结论

**通过（B2 阶段）。** B2 校验链路与诊断已具备，且在任何输入下都不会授权安装
模式或写寄存器；默认路径与 B1 行为不变。B3（真实 HUBP/DPP 缩放、模式表和
回滚）仍未实现，需在解决设计文档中的未知项后另行立项、由用户实机验证。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
