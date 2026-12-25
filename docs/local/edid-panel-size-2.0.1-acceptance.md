# 2.0.1 EDID 物理面板尺寸修复方案 — 总指挥验收报告

日期：2026-12-25
验收对象：`docs/local/edid-panel-size-2.0.1-plan.md`
基线：`wujie14-680m` @ `97615d6`（v2.0.1）

## 1. 验收范围

本轮验收对象是**修复方案**，不是代码实现。方案中明确不改源码、不加载 kext、
不提交；本报告只对该方案的事实依据、适配完整性、风险边界和后续验收计划做严格
验收，并对方案进入实现阶段签字。

## 2. 事实核对

总指挥对当前 2.0.1 源码复核后确认：

| 核对项 | 复核结果 | 结论 |
|---|---|---|
| `getInformationForDisplayMode()` 是否填物理尺寸 | `src/fbkext/RBAMDFramebuffer.cpp:1728-1764` 仅填 nominal、refreshRate、maxDepthIndex、flags、HiDPI flag；没有 `imageWidth/imageHeight` | 方案问题成立 |
| `getPixelInformation()` 是否需改 | `src/fbkext/RBAMDFramebuffer.cpp:1773-1791` 只填 active 光栅，`IOPixelInformation` 无物理尺寸字段 | 方案判断正确 |
| 当前 2.0.1 是否已有 EDID 运行时来源 | `ddcSetup()` 已在 `:2624` 定义，支持 `RBFBEDID`/`IODisplayEDID` 属性与 AUX0 读取，缓存于 `ddcEdid`/`ddcBlockCount` | 方案正确复用，无需新增 EDID 读取链 |
| 调用时序 | `ddcSetup(provider)` 在 `:1146`，早于 `IOFramebuffer::start()`（`:1269`） | 方案放置点正确，尺寸可供早期查询使用 |
| 当前默认 token | 当前 `rb_defaults.h` 仅有 `-rbgpufbedid`（`:386`），无 `-rbgpufbpanelsize` | 方案新增默认 token 的判断正确 |
| 旧实现来源 | 旧副本含硬编码 `kBOE_EDID`、`rb_panel.h`、`-rbgpufbpanelsize` 与旧 detailed/scaler 改动 | 方案明确丢弃硬编码与旧 HiDPI 范围，符合 Issue #13 分离机制与数据的原则 |
| 旧 `rb_panel.h` 语义 | 旧文件确为 header/checksum/0/0xff/范围校验，cm→mm×10，失败不写 `*out` | 方案移植范围正确 |

## 3. 方案完整性核对

| 维度 | 方案内容 | 验收 |
|---|---|---|
| 问题定义 | 14 寸 BOE 面板（30×19 cm）因 `imageWidth/Height=0` 回退为 42"；定位到 getter 字段缺失 | 通过 |
| 解决机制 | 增加 `rb_panel.h` 纯函数，消费当前 `ddcEdid` 缓存的已验证 EDID，不新增 I/O | 通过 |
| 数据来源合规 | 不移植 `kBOE_EDID`；仅从属性注入或 AUX0 运行时读取 | 通过 |
| 实现落点 | `RBAMDFramebuffer.hpp` 字段与 `panelSizeSetup()`；`start()` 在 `ddcSetup` 后、`IOFramebuffer::start` 前调用；getter 填 `imageWidth/imageHeight` | 通过 |
| 诊断 | 发布 `RBFBPanelSizeW/H/Why`，失败保持 0 并保留错误码 | 通过 |
| 默认策略 | 新增 `-rbgpufbpanelsize` 默认开启，失败模式等于旧行为，自动派生负 token | 通过 |
| 不做范围 | 不改 mode 列表、不改 HiDPI/scaler/detailed timing、不改 ATY/HUBP/VBL/DCN；不移植 BOE 身份判断 | 通过 |
| 验证 | hosttest + break-it + 构建 UUID + boot 观测 + `-rbgpufbedid` 关闭回退路径 | 通过 |

## 4. 实施阶段必须遵守的约束

以下不是对方案的否定，而是进入代码阶段时的硬性要求：

1. 新 `rb_panel.h` 只保留尺寸解析与错误码；不得引入旧分支的 BOE 身份判断或旧 detailed/scaler 代码。
2. `panelSizeSetup()` 必须使用 `ddcReady`/`ddcBlockCount` 的已验证缓存；EDID 不可用或拒绝时，`panelWmm/Hmm` 保持 0，不猜测、不回落任何硬编码尺寸。
3. `RBFBPanelSizeWhy` 必须定义明确的拒绝码；若新增 `RB_PANEL_E_NO_EDID`，不得破坏旧错误码 0..5 的含义。
4. `imageWidth/imageHeight` 只写 `IODisplayModeInformation` 的元数据；不改变 `getPixelInformation()` 的 active 尺寸，不改任何硬件寄存器。
5. hosttest 必须覆盖合法 EDID、短长度、坏 header、坏 checksum、0x00、0xff、越界、错误码保持，并完成至少一次 break-it 失败后恢复通过。
6. 验收证据必须给出构建 UUID 与实机 `RBFBPanelSizeW/H/Why`、`RBFBDDCPhysWcm/Hcm`、`system_profiler`/`CGDisplayScreenSize()` 读数；当前报告不预先宣称已修复。

## 5. 验收结论

**方案验收通过，批准进入实现阶段。** 方案对当前 2.0.1 的源码事实、EDID 来源、调用时序
与旧实现的差异均已核对；没有发现与项目规则冲突之处，且明确排除了硬编码面板数据和
无关的 HiDPI/scaler 改动。实现完成后仍需按方案第 6 节重新提交验收。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
