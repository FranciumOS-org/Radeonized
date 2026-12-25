# 2.0.1 完整 HiDPI 缩放档位 — 可行性分析

日期：2026-12-25
基线：`wujie14-680m` 当前分支，EDID 尺寸修复之后（`d75cf18` 及后续文档提交）
机器：MECHREVO WUJIE 14 2023 / Ryzen 7 7735H / Radeon 680M（1002:1681 rev 06）
面板：BOE NE140QDM-NX2，2560×1600 @ ~119.85 Hz，30×19 cm
范围：分析可行性与边界，不写代码、不安装、不重启。

## 1. 结论先行

- **当前只有 1280×800 一档 HiDPI，这是 `kDisplayModeValidForHiResFlag` 的
  “nominal 减半”效果，不是缩放档位**。原生的 2560×1600 光栅仍是扫描输出；
  没有第二块 backing store，也没有 DPP DSCL 缩放。
- **1440×900、1600×1000、1920×1200 等额外 HiDPI 缩放档在技术上可行，
  但不是配置修复**：必须实现 IOFramebuffer 的三个 detailed-timing 接口、
  模式/时序表，以及真正的 HUBP viewport/pitch 与 DPP DSCL 编程。
- 风险分级：
  - P0（物理尺寸）已完成且只改元数据；
  - B1/B2（detailed timing 的只读/校验）不写硬件，可安全推进；
  - B3（真正缩放的 HUBP/DPP 写路径、原子切换、回滚）是显示引擎功能，
    当前 2.0.1 完全没有代码，必须单独立项并具备完整回滚验证后才可承诺。
- **不能把“增加 HiDPI 档位”当作 `scale-resolutions` / EDID / `kIOFBScalerInfoKey`
  的配置问题**：旧分支已经实测排除了这些捷径。

## 2. 当前 2.0.1 状态（源码事实）

在当前树中：

- `RBAMDFramebuffer.cpp:1715` `getDisplayModeCount()` 只返回 `modeArmed ? modeCount : 1`；
  `getDisplayModes()` (`:1721`) 只返回原生 mode ID；没有额外 scaled mode。
- `getInformationForDisplayMode()` (`:1728`) 只填 nominal/refresh/flags 与 EDID 物理尺寸；
  没有 per-mode backing store 信息；HiDPI flag 只让 CoreDisplay 把 nominal 减半，
  不产生新 mode ID，也不产生缩放。
- `getPixelInformation()` (`:1773`) 总是返回 `geoW×geoH` 和 `geoRow`，
  没有 per-mode 的 backing raster。
- 当前源码 **没有** `getTimingInfoForDisplayMode`、`validateDetailedTiming`、
  `setDetailedTimings` 的实现（grep 只有插件里对 Apple 方法的观察与日志）
  也没有 `kIOFBScalerInfoKey` 的发布；这些在旧分支存在过，但未被移植到
  2.0.1 基线。
- 已有可复用资产：
  - `src/common/rb_otg.h:86` `struct rb_otg_timing`；
    `rb_otg_to_v2()` (`src/common/rb_otg.h:143`) 把 OTG live timing 转成
    0xA0 字节 `IODetailedTimingInformationV2`；
  - `rd_otg_to_v2` 已被 hosttest 覆盖（旧分支 evidence，当前树仍需复核）；
  - `src/common/rb_hidpi.h` 的 `rb_hidpi_mode_flags` 和 `-rbgpufbhidpi` 逻辑；
  - `docs/local/edid-panel-size-2.0.1-runtime-report.md` 已确认物理尺寸链路正常。
- 硬件事实：680M 属于 DCN 3.1.2；旧分支的可行性报告记录了 Linux v6.6
  DCN3.1.2 源码中的 DPP DSCL（`dpp1_dscl_set_scaler_manual_scale`）和
  HUBP viewport/pitch 路径；当前树没有相应寄存器 plan/写路径，需先重新
  核验 pinned Linux v6.6 的 offset/mask 表（`third_party/linux-ref`）。

## 3. macOS 要求的完整链路（按旧分支证据链）

旧分支已建立的调用链（`docs/local/scaled-hidpi-detailed-timing.md`、
`feasibility-42in-1440x900.md`）：

```
IOFBBuildModeList
  -> IOFBLookScaleBaseMode
       -> getTimingInfoForDisplayMode(native)    [当前缺失]
  -> IOFBInstallScaledModes / _IOFBInstallScaledResolution(backing)
       -> IOFBDriverPreflight
            -> validateDetailedTiming(...)       [当前缺失]
       -> IOFBInstallMode
            -> setDetailedTimings(array)         [当前缺失]
setDisplayMode(scaledID)
  -> HUBP viewport/pitch + DPP DSCL              [当前缺失]
```

四个环节缺一不可：

1. **getTimingInfoForDisplayMode** 交出原生 `IODetailedTimingInformationV2`
   （`IOTimingInformation` 为 0xA8，V2 为 0xA0；`IOFramebuffer.h:755-766`）。
   OS 需要它作为 base；没有它就不会生成任何 scaled mode。
2. **validateDetailedTiming**（`IOFramebuffer.h:777`）对 OS 构造的 scaled
   timing 做校验；基类返回 `kIOReturnUnsupported`，所以 preflight 拒绝。
3. **setDetailedTimings**（`IOFramebuffer.h:787`）接收并保留 OSData 数组，
   把这些 timing 变成可用的 mode ID 和模式表项。
4. **真正的缩放硬件**：HUBP 只负责取哪块内存/视口/pitch；
   **DPP DSCL** 负责将 2880×1800 等 backing 降采样到 2560×1600 扫描。
   Stage A 实测已证明只发布 `kIOFBScalerInfoKey`（48 字节，features=0x4，
   maxH=5120，maxV=3200）**不会**产生档位；它只是允许 OS 安装 scaled
   detailed timing 的声明。

## 4. 旧分支已证实/未证实（避免重复踩坑）

### 已证实

- 42" 是 `imageWidth/imageHeight=0` 的 72 DPI 回退；已在当前 2.0.1 通过
  EDID 尺寸修复验证消除（300×190 mm → `CGDisplayScreenSize` ≈ 14"）。
- 仅靠 `scale-resolutions`、override、`DisplayHorizontalImageSize` 或
  `kIOFBScalerInfoKey` 都无法生成 1440×900。
- OTG→V2 转换器、0xA0 V2 布局、HiDPI 半尺寸 flag 等零件已存在。
- 旧分支的 B1/B2（读取/校验）证明过 OS 确实会走 detailed-timing 接口；
  但**没有把 1440×900 真正做出来并稳定使用**（旧仓库 commit 说明
  `detailed-timing 未解决`）。
- 旧分支对 B3 的 HUBP viewport/pitch、DPP DSCL 寄存器写、原子切换和回滚
  做了大量实验，但没有得到可默认启用的、可重复的硬件验证闭环。

### 必须重新核验 / 仍未闭合

- 当前 2.0.1 的 OS（Tahoe 26.7.3）是否仍按旧分支观测的相同顺序调用三个方法；
- `validateDetailedTiming` 实际收到的结构布局（直接 V2 0xA0 还是
  `IOFBDisplayModeDescription` 0xCC）在当前 SDK/运行时的值；
- 当前 DCN3.1.2 的 DPP DSCL / HUBP 字段与 mask 必须来自同一版本
  linux-ref，不能凭记忆写；
- HUBP viewport/pitch 与 DSCL 的 vblank 原子更新是否能可靠完成；
- 写后读回失败时是否能完全回滚到 native 模式，不留下坏状态；
- 各种 backing 分辨率的内存/带宽与 DPP 能力边界（旧报告给出 max 5120×3200
  的 Stage A 声明，但库表并不等于硬件实际可用）。

## 5. 候选档位可行性

| 逻辑档位 | Backing raster | 与 native 相对面积 | 需要的步骤 | 可行性 |
|---|---:|---:|---|---|
| 2560×1600 | 2560×1600 | 1.00x | 现有 | 已可用 |
| 1280×800（现有 HiDPI） | 2560×1600 | 1.00x | 现有 HiDPI 半尺寸 flag | 已可用（非缩放） |
| 1440×900 | 2880×1800 | 1.27x | B1+B2+B3 | 技术上可行；需实机验证 |
| 1600×1000 | 3200×2000 | 1.56x | B1+B2+B3 | 需确认 DPP DSCL 范围/带宽 |
| 1920×1200 | 3840×2400 | 2.25x | B1+B2+B3 | 上限附近；必须先做能力与稳定性验证 |
| 更高档位 | >3840×2400 | >2.25x | 取决于硬件/DSCL | 不在首期承诺范围 |

关键说明：

- 这些都是**降采样**：扫描输出仍保持 2560×1600 @ ~119.85 Hz，link/PHY 不变；
  变的是 HUBP 取图尺寸与 DPP DSCL 缩放。内存占用和渲染带宽随 backing 增大，
  必须验证系统稳定性；显示链路的像素时钟不应被改变。
- 逻辑尺寸能否被 CoreDisplay 接受还依赖其缩放比例策略与 `scale-resolutions`
  等用户态规则；OS 是否自动生成每一档，需要 boot 后实际枚举确认，不能仅靠
  我们“希望”列出全部档位。
- 最小可靠起点是 **1440×900**（旧分支已经以此为目标收集了证据链），
  成功后再扩展 1600×1000、1920×1200。

## 6. 风险与安全边界

1. **不写 DCN 的阶段（B1/B2）**：只捕获 native V2、返回给 OS、校验 OS 送来
   的 scaled timing；必须保证 mode list、当前扫描、刷新、ATY/HUBP/VBL 都不变。
2. **B3 才碰硬件**：仅允许 HUBP viewport/pitch 与 DPP DSCL 像素数据路径；
   禁止改 OTG 时钟、PHY、DP link、背光、面板电压；否则会把可逆缩放变成
   不可逆黑屏。
3. **默认 native**：缩放档位必须 opt-in；默认保持 2560×1600 @120Hz 与现有
   1280×800 HiDPI。无 token 时所有新路径必须完全关闭。
4. **先读后写、保存后写、读回算成功**：寄存器写入前读、写后读回、失败回滚；
   每步发布诊断计数，不依赖 IOLog 叙事。
5. **黑屏/花屏即停止**：用 token 关闭/重启恢复，不继续试验；
   `setDetailedTimings` 成功前必须证明 `validateDetailedTiming` 不会让
   OS 安装不可用模式。
6. **不无条件返回 success**：没有真正的 scaler plan/硬件路径之前，
   `validateDetailedTiming` 必须拒绝（有明确 code），不能把“未实现”伪装为
   “支持”。
7. **一次只推进一阶段**：B1（只读）→ B2（校验/干跑）→ B3（硬件缩放与回滚），
   每一阶段需独立 boot 验收；前一阶段失败不得进入下一阶段。

## 7. 建议的立项顺序

1. **P0 已完成**：14" 误报为 42" 的物理尺寸问题已闭环，不在本议题内重做。
2. **B1**：捕获 native OTG V2 + 实现 `getTimingInfoForDisplayMode`（只读返回），
   观察 OS 是否真的询问、是否形成 base；验收要求：模式列表不变、无寄存器写入。
3. **B2**：实现 `validateDetailedTiming` 的纯校验/干跑策略，观察 OS 发来的
   scaled timing 字段；验收要求：仍无写操作，拒绝码可读且不会安装档位。
4. **B3**：实现 HUBP viewport/pitch 与 DPP DSCL 的真实编程、原子切换、
   readback/rollback；先在 1440×900 上隐藏 token 测试，再考虑 1600×1000、
   1920×1200；**在 B3 闭环前不宣称支持任何额外 HiDPI 档位**。

## 8. 本报告的边界

- 本文是基于当前 2.0.1 源码与旧分支文档/代码的可行性分析，不包含新的实机
  测量；`5310×3200` 等 scaler 上限是旧 Stage A 的声明值，仍需以运行结果为准。
- 未修改任何源码、未安装/加载 kext、未改 boot-args、未重启。
