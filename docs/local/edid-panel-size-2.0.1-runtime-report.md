# 2.0.1 EDID 物理面板尺寸修复 — 运行时验证报告

日期：2026-12-25  
分支：`wujie14-680m`，实现提交 `d75cf18`（`3bnd-ho: publish EDID panel size from DDC cache (2.0.1)`）  
关联文档：`edid-panel-size-2.0.1-plan.md`、`edid-panel-size-2.0.1-acceptance.md`

> 证据来源说明：本报告严格区分 **用户实测观测**（安装 kext、重启后在实机读取的
> ioreg / 系统设置 / CGDisplayScreenSize 读数）与 **助手构建/静态检查**（在当前
> 提交上运行 hosttest、break-it、fbkext 及源码核对）。本任务中助手未安装或加载
> kext，未修改 boot-args，未改动任何源码。

## 1. 环境

- 机型：MECHREVO WUJIE 14 2023，AMD Ryzen 7 7735H，Radeon 680M（1002:1681
  rev 0x06），16 GB 内存，2 GB VRAM。
- 系统：macOS Tahoe 26.7.3。
- 内部面板：BOE NE140QDM-NX2，2560x1600 120 Hz eDP；EDID base block 的
  bytes 21/22 为 `0x1e`/`0x13`，即 30x19 cm = 300x190 mm（对角线约 13.98"）。
- 代码基线：2.0.1，分支 `wujie14-680m` @ `d75cf18`（当前实现提交）。
- 已安装的 AuxKC framebuffer：`/Library/Extensions/RBAMDFramebuffer.kext`，
  UUID `349DA261-D895-368C-9E2A-4FE23773C654`（用户提供）。
- 本轮验证未改动源码、未安装/加载 kext、未触碰 boot-args、未 sudo、未提交/推送。

## 2. 原始缺陷（14 寸面板被报告为 42 寸）

- 修复前 `RBAMDFramebuffer::getInformationForDisplayMode()` 在 `bzero(info, ...)`
  之后只填 `nominalWidth/nominalHeight/refreshRate/maxDepthIndex/flags`，从未设置
  `IODisplayModeInformation.imageWidth/imageHeight`，二者保持 0。
- CoreDisplay 在物理尺寸为 0/0 时回退到 903x564 mm，约 42 英寸，因此：
  - `CGDisplayScreenSize()` 返回约 903x564 mm；
  - System Settings 把 14 寸内置屏显示为 42 寸；
  - 依赖物理尺寸推导的缩放/显示信息被错误放大。
- 该缺陷只涉及面板物理尺寸元数据，与显示模式、刷新率、硬件光标、ATY/HUBP/VBL
  或寄存器编程无关。

## 3. 实现摘要（基于 `d75cf18` 核对）

1. **`src/common/rb_panel.h`**（新增，freestanding 纯函数）：
   - `rb_panel_size_from_edid(edid, len, out)` 只读 EDID 128 B base block：
     校验 header（`00 ff ff ff ff ff ff 00`）、base checksum、bytes 21/22，
     cm→mm 乘 10，允许范围 10..3000 mm；拒绝 0、0xff、越界、短长度、坏
     header/checksum；任何失败不写 `*out`。
   - 错误码 `RB_PANEL_OK=0`、`E_ARGS=1`、`E_HEADER=2`、`E_CHECKSUM=3`、
     `E_ZERO=4`、`E_RANGE=5`、`E_NO_EDID=6`；`rb_panel_err_code()` 归一化。
   - 不包含任何面板身份判断或 EDID 常量。
2. **`RBAMDFramebuffer` 字段与启动**：
   - `RBAMDFramebuffer.hpp` 增加 `panelWmm`、`panelHmm`、`panelSizeWhy`、
     `panelSizeArmed` 及 `panelSizeSetup()`。
   - `RBAMDFramebuffer.cpp:639` 用 `argOn("-rbgpufbpanelsize")` 读取开关；
     `:1157` 在 `ddcSetup(provider)` 之后、`IOFramebuffer::start()` 之前调用
     `panelSizeSetup()`；`:2742` 定义实现：仅消费已验证的 `ddcEdid` /
     `ddcBlockCount` 缓存，无额外 I2C/AUX 读取；`:2760-2762` 发布
     `RBFBPanelSizeW`、`RBFBPanelSizeH`、`RBFBPanelSizeWhy`。
   - 无有效 EDID 或解析被拒绝时 `panelWmm/Hmm` 保持 0，`RBFBPanelSizeWhy`
     发布明确拒绝码（不会以 0 伪装成功）。
3. **`getInformationForDisplayMode()`**：
   - `RBAMDFramebuffer.cpp:1753-1756` 仅在 `panelWmm && panelHmm` 非零时写入
     `info->imageWidth = panelWmm; info->imageHeight = panelHmm;`。
   - 只改 `IODisplayModeInformation` 的两个 UInt16 元数据字段；未改
     `getPixelInformation()`、active 光栅、模式列表、刷新率或任何寄存器写入。
4. **默认开启 `-rbgpufbpanelsize`**：
   - `src/common/rb_defaults.h:94` 将其加入默认开启表（与 `-rbgpufbedid` 同一
     默认策略）；自动派生负 token `-rbgpunofbpanelsize`，`-rbgpustock` 亦关闭。
   - 失败模式严格等于修复前行为：无有效 EDID 时字段为 0，仍回退约 42 寸。
5. **无硬编码 EDID**：
   - 当前分支 `src/` 中不存在 `kBOE_EDID` 或面板专属 EDID 常量（仅旧文档提及）；
     EDID 唯一来源是 `ddcSetup()` 缓存的 `ddcEdid`（属性 `RBFBEDID` /
     `IODisplayEDID` 注入，或 HPD 0 内部 eDP 经 AUX0 运行时读取）。
6. **宿主测试**：
   - 新增 `tools/hosttest/panel_test.c` 并注册到 `Makefile` 与 `hosttest.c`；
     `tools/hosttest/defaults_test.c` 增加 `-rbgpufbpanelsize` 默认开启与负 token
     断言。

## 4. 构建 / 静态验证（助手在本机执行，未安装）

均在当前提交 `d75cf18` 上完成：

| 检查 | 结果 | 来源 |
|---|---|---|
| `make hosttest`（ASan/UBSan，`-Werror`） | 全部通过，含 `panel: ok` | 助手构建检查 |
| break-it：移除 base checksum 校验 | hosttest 退出码 1，2 项 FAIL：`a wrong base checksum is E_CHECKSUM`、`E_CHECKSUM leaves the output untouched`；恢复后重新全部通过 | 助手构建检查 |
| `make fbkext` | 构建成功；`build/out/RBAMDFramebuffer.kext` UUID `349DA261-D895-368C-9E2A-4FE23773C654`（x86_64） | 助手构建检查 |
| 源码核对 | `rb_panel.h`、`panelSizeSetup()`、getter 的 `imageWidth/Height`、默认 token、无 `kBOE_EDID` 均与上述描述一致 | 助手静态检查 |

说明：构建产物 UUID `349DA261-D895-368C-9E2A-4FE23773C654` 与用户安装到
`/Library/Extensions/RBAMDFramebuffer.kext` 并加载的 AuxKC UUID 完全一致，确认
实机运行的不是旧二进制。

## 5. 运行时验证（用户实测观测）

用户在安装该构建并重启后提供以下读数（非助手读取）：

| 观测项 | 用户提供值 | 解读 |
|---|---|---|
| AuxKC 已加载 framebuffer | `349DA261-D895-368C-9E2A-4FE23773C654`，`/Library/Extensions/RBAMDFramebuffer.kext` | 与 `d75cf18` 构建 UUID 一致 |
| `RBFBPanelSizeW` | `300` | EDID 30 cm → 300 mm |
| `RBFBPanelSizeH` | `190` | EDID 19 cm → 190 mm |
| `RBFBPanelSizeWhy` | `0` | `RB_PANEL_OK`，尺寸被接受 |
| `RBFBDDCPhysWcm` | `30` | DDC 缓存解析出的宽度 cm |
| `RBFBDDCPhysHcm` | `19` | DDC 缓存解析出的高度 cm |
| `RBFBDDCWhy` | `0` | DDC EDID 有效 |
| `CGDisplayScreenSize()` | `(299.64976508496545, 189.90653920396466) mm` | 与 300x190 mm 一致（约 14.0"），不再是 903x564 mm / 42" |
| 系统设置显示 | 14-inch | 系统 UI 已按正确物理尺寸显示 |
| HiDPI 1280x800 | 变为可用并自动启用 | 用户观测；见第 8 节边界说明 |

结论：EDID 物理尺寸链路（DDC 缓存 → `rb_panel_size_from_edid()` →
`RBFBPanelSizeW/H/Why` → `IODisplayModeInformation.imageWidth/imageHeight` →
`CGDisplayScreenSize()`）在实机端到端成立。

## 6. 回归检查（用户实测观测）

用户在同一启动中提供以下计数（非助手读取）：

| 观测项 | 用户提供值 | 检查 |
|---|---|---|
| `RBFBCurState` | `"on=1 reserved=1 live=1 why=0 images=258 written=258 refused=0 states=7640 cls=64 sig=b34daeaa sig_changes=0"` | 光标开启、预留、活跃；`written` 与 `images` 相等；`refused=0`；`sig_changes=0` 表示无非法签名变化 |
| `RBFBAmtrSets` | `7490` | 非零且持续配置显示管线 |
| `RBFBHubpWrites` | `7493` | 非零且与 `AmtrSets` 同步推进 |
| `RBFBAtyShifted` | `Yes` | 3bnd-hn 的 ATY 窗口避让仍然生效 |

对照 `3bnd-hn-wujie14-680m-acceptance.md` 的验收读数（`AmtrSets=6455`、
`HubpWrites=6457`、光标 `reserved=1 live=1`、`RBFBAtyShifted=Yes`），本次读数
方向一致且计数随运行时间增长，未出现退化迹象。本提交没有修改任何显示管线、
光标、ATY、HUBP 或 VBL 代码路径，也没有寄存器写入。

## 7. 结论

**问题已解决。** 修复前 14 寸内置屏因 `imageWidth/imageHeight=0` 被
`CGDisplayScreenSize()` 及系统 UI 回退报告为约 42 寸；修复后：

- 实机 `RBFBPanelSizeW=300`、`RBFBPanelSizeH=190`、`RBFBPanelSizeWhy=0`；
- 实机 `CGDisplayScreenSize()` 为 `299.65 x 189.91 mm`；
- 系统设置显示 14-inch；
- 光标、显示管线（AmtrSets/HubpWrites）与 ATY 避让无回归；
- 加载的 AuxKC UUID 与本分支 `d75cf18` 构建 UUID 一致。

## 8. 边界与注意事项

1. **EDID 来源是 DDC 缓存**：尺寸来自 `ddcSetup()` 已验证并缓存的
   `ddcEdid`/`ddcBlockCount`（`RBFBEDID`/`IODisplayEDID` 属性注入或 AUX0 运行时
   读取）。本修复不硬编码任何面板 EDID，也不新增 I2C/AUX 读取。
2. **关闭开关会回到旧回退**：设置 `-rbgpufbedid` 关闭 DDC EDID，或设置
   `-rbgpunofbpanelsize`（`-rbgpustock` 同样关闭），会得到
   `RBFBPanelSizeW/H=0` 与拒绝码（如 `RBFBPanelSizeWhy=6`），
   `CGDisplayScreenSize()` 回到约 42 寸回退。该回退路径仅由 hosttest 与源码
   静态验证覆盖，未在本次运行时实测。
3. **无硬件寄存器改动**：本次只写 `IODisplayModeInformation.imageWidth/
   imageHeight` 两个元数据字段；不改 active 光栅、模式枚举、刷新率、背光、
   ATY/HUBP/VBL/DCN 寄存器。
4. **HiDPI 是独立工作**：用户观测到 1280x800 HiDPI 变为可用/自动启用，该现象
   与正确物理尺寸/IP 显示信息一致，但本提交未修改 HiDPI flags、scaler 或
   detailed timing 路径；HiDPI detailed-timing 相关工作按计划属于单独任务，
   不在本报告声称范围内。
5. **验证边界**：当前只有 WUJIE 14 单机实测；其他面板（EDID 缺失、0x00、
   0xff 或越界）行为仅由 hosttest 覆盖，未在第二台机器上做运行时验证。

## 9. 总指挥验收签名（2026-12-25）

| 验收项 | 独立核对结果 | 结论 |
|---|---|---|
| 实现范围 | `d75cf18` 仅新增 `rb_panel.h`/`panel_test.c` 并改 framebuffer、defaults、hosttest 注册与 JOURNAL；无硬编码 EDID、无 HiDPI/scaler/detailed-timing 混入 | 通过 |
| 构建/静态 | `make hosttest` 全通过；checksum break-it 出现 2 FAIL 且恢复后通过；`make fbkext` UUID `349DA261-D895-368C-9E2A-4FE23773C654` | 通过 |
| 安装一致性 | 用户 AuxKC 内 `/Library/Extensions/RBAMDFramebuffer.kext` UUID 与构建 UUID 完全一致，确认运行的是本提交产物 | 通过 |
| 缺陷闭环 | `RBFBPanelSizeW=300`、`H=190`、`Why=0`、`RBFBDDCPhysWcm=30`、`Hcm=19`、`RBFBDDCWhy=0`；`CGDisplayScreenSize()` 为 299.65×189.91 mm；系统设置显示 14-inch | 通过 |
| 回归 | 光标 `reserved=1 live=1 refused=0`、`AmtrSets=7490`、`HubpWrites=7493`、`RBFBAtyShifted=Yes`；显示管线与 ATY 避让未退化 | 通过 |
| 边界/遗留 | HiDPI 1280×800 可用/自动启用为用户观测，报告未冒充本提交实现；DMCUB 启动亮线仍为已知 cosmetic 项；其他面板行为仅由 hosttest 覆盖 | 接受 |

**验收结论：通过。** 14 寸内置屏被正确报告为 300×190 mm，原 42 寸回退已消除，
且无显示管线、光标或 ATY 修复回归。代码与文档只保留在本地分支 `wujie14-680m`，
不推送、不合并入 `main`。

**总指挥签名：Particle-1（总指挥） 2026-12-25**
