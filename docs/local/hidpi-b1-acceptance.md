# 总指挥验收报告 — HiDPI Phase 0 + B1

日期：2026-12-25
验收对象：`docs/local/hidpi-b1-report.md` 及对应实现提交
基线：`wujie14-680m` 本地分支（未推送）
范围：Phase 0 纯辅助层 + B1 只读 native detailed timing；不包含 B2/B3。

## 1. 严格核对

| 验收项 | 核对结果 | 结论 |
|---|---|---|
| 阶段范围 | `d75cf18` 之后仅新增 `rb_timing.h`、`timing_test.c`、注册与 B1 只读代码；未实现 `validateDetailedTiming`、`setDetailedTimings`、scaler/HUBP/DPP 写路径 | 通过 |
| 硬件写边界 | 新增路径只读取 BAR5 OTG0 寄存器并调用纯转换；没有 DCN/HUBP/DPP/OTG 写入 | 通过 |
| 默认路径 | `-rbgpufbtiming` 不在默认 token 表，token off 时不进入采样/转换；mode list、getPixelInformation、现有 HiDPI 1280×800 未改 | 通过 |
| API/布局 | `getTimingInfoForDisplayMode` override 签名正确；`sizeof(IOTimingInformation)==0xa8`、`sizeof(IODetailedTimingInformationV2)==0xa0` 已编译期断言 | 通过 |
| 拒绝语义 | `rb_timing_fill` 对未 armed/无 base/非 native/参数错误分别返回独立 code，拒绝时输出 buffer 不变；hosttest 覆盖 | 通过 |
| 构建/测试 | `make hosttest` 全部通过；break-it 把 `E_MODE` 改为成功可复现 `FAIL timing: non-native mode refuses and leaves output untouched`，恢复后通过；`make fbkext` 成功 UUID `F2F9DE60-08F5-3934-B0EC-4AC015C6EF9D` | 通过 |
| 文档/追溯 | `docs/JOURNAL.md` 新增 3bnd-hp；执行报告按模板记录改动、验证、未完成项 | 通过 |
| 未越界 | 没有宣称已支持额外 HiDPI 档位；B2/B3 仍明确未实现 | 通过 |

## 2. 验收结论

**通过（Phase 0 + B1 阶段）。** 本阶段只读详细时序路径、拒绝语义和 hosttest
验证均已具备；没有改变默认显示行为，也没有引入任何缩放硬件写入。下一步
B2 需先处理设计文档中的未知项（OS 传参长度、getter/backing 期望、DPP DSCL
可用性），再另行派任务与验收。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
