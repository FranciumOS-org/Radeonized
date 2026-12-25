# 2.0.1 完整 HiDPI 缩放档位 — 总指挥验收报告

日期：2026-12-25
验收对象：
- `docs/local/hidpi-scaled-tiers-feasibility.md`
- `docs/local/hidpi-scaled-tiers-design.md`
基线：`wujie14-680m` 当前分支（3bnd-ho 完成后）
范围：仅验收研究/设计文档，不包含代码实现、安装或运行时验收。

## 1. 事实核对

| 核对项 | 复核结果 | 结论 |
|---|---|---|
| 当前 2.0.1 是否缺少三个 detailed-timing 方法 | 当前 `src` 无 `getTimingInfoForDisplayMode`/`validateDetailedTiming`/`setDetailedTimings` 实现；无 `kIOFBScalerInfoKey` 发布 | 报告事实正确 |
| 现有 HiDPI 来源 | `getInformationForDisplayMode()` 仅用 `kDisplayModeValidForHiResFlag` 让 CoreDisplay 将 nominal 减半；mode list 仍只有 2560×1600 的 7 档刷新率 | 报告对 1280×800 的解释正确 |
| 已有资产 | `rb_otg.h:143` 的 `rb_otg_to_v2()`、`rb_hidpi.h`、`getPixelInformation()` 始终返回 `geoW×geoH` | 报告识别正确 |
| 旧分支证据 | 旧分支文档/代码确认 42" 源于 `imageWidth/Height=0`、Stage A 仅声明无效、1440×900 未闭合到可用状态 | 报告没有把旧分支未验证项当成已完成 |
| 候选档位分析 | 区分 2560×1600、1280×800、1440×900、1600×1000、1920×1200，列出 backing store 面积与所需阶段 | 通过 |
| 风险/安全边界 | B1/B2 不写 DCN；B3 仅允许 HUBP/DPP DSCL，禁止动 OTG/PHY/link/背光；默认 native、opt-in、保存/读回/回滚、黑屏即停 | 通过 |
| 设计可执行性 | 给出三个 SDK 方法签名/布局、纯 helper、hosttest 用例、B1→B2→B3 阶段与每阶段验收条件、未知项 | 通过 |
| 不越界 | 未混入 42" 物理尺寸/ATY/光标/DMCUB 改动；明确不伪装 `validateDetailedTiming` 成功 | 通过 |

## 2. 必须遵守的实现前置条件

1. 不把本文档当作实现完成；B1/B2/B3 每一步都要独立 boot 验收。
2. `validateDetailedTiming` 在没有真实 scaler 写入路径前必须拒绝，且每个拒绝码可读；
3. DPP DSCL/HUBP 的 offset/mask 必须来自本仓库固定的 linux-ref DCN3.1.2 表并
   进入 hosttest，不得凭记忆写；
4. 进入 B3 前必须先验证三个未决项：OS 实际传入长度（0xa0/0xcc）、
   scaled/backing 尺寸在 getter 的期望、DPP DSCL 在 680M 上的可用性；
5. 默认必须保持 2560×1600 @ 120Hz 与 1280×800 HiDPI 不变；缩放档必须 opt-in。

## 3. 验收结论

**通过（研究/设计阶段）。** 可行性报告与设计报告覆盖了当前状态、macOS 接口链、
旧分支证据与未闭合项、候选档位、风险和分阶段实现方案；结论清晰：
1440×900 等在技术上可行，但必须经过 B1/B2 只读验证与 B3 的 HUBP/DPP 缩放
闭环，当前不承诺已支持额外 HiDPI 档位。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
