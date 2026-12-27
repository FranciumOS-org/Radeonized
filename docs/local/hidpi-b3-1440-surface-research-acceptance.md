# 总指挥验收报告 — 1440×900 IOSurface 行距/布局研究

日期：2026-12-27
验收对象：`docs/local/hidpi-b3-1440-surface-research.md`
基线：`wujie14-680m` @ `457c414`
范围：只读研究报告验收；未修改源码、未安装/加载 kext、未改 boot-args。

## 1. 严格核对

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 研究结论 | 报告确认 IOSurface 创建侧行距按 2880×4=11520、线性面；HUBP pitch 2879 与宽度一致；SURFACE_CONFIG=8/TILING_CONFIG 写入字段与 1600 相同；未发现行距公式层面的错配 | 通过 |
| 未闭合读数 | 关键未知被准确指出：WindowServer 实际翻转资源 pitch（`_AMD_PIPE_FLIP+0x14`）当前驱动未读取，公共 API/ioreg 不暴露实际 stride/tiling/address | 通过 |
| 旧证据对照 | 引用 `b3-pool-format-report`、`b3-flip-pitch-report`、`b3-hubp-tiling-report`、`b3-windowserver-fill-report`，未把 `TILING_CONFIG=128` 误读为 128B tiling | 通过 |
| 下一步可行性 | 提出只读 `RBFBAmtrFlipPitch` 探针，读 `flip+0x14` 并对比 2880/1920/期望宽度，无需写寄存器；1440 保持禁用 | 通过 |
| 安全边界 | 未修改硬件写集；未宣称 1440 已修复 | 通过 |

## 2. 验收结论

**通过（IOSurface 行距/布局研究报告验收）。** 当前可确认 1440 的实际 IOSurface
创建行距预期为 11520、线性、与驱动 pitch 一致；唯一未闭合的关键读数是
WindowServer 实际翻转资源 pitch。下一步建议实现只读 `RBFBAmtrFlipPitch`
探针（不改写寄存器），在 enabled 的 1440 诊断路径或真实 flip 时采集该字段，
再决定是否继续 1440 根因定位。当前默认仍只保留 1600×1000 缩放档。

**总指挥签名：Particle-1（总指挥） 2026-12-27**
