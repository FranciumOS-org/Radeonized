# 2.0.1 EDID 物理面板尺寸修复方案（14 寸面板误报 42 寸）

日期：2026-12-25。基线：`wujie14-680m` @ `97615d6`（v2.0.1）。旧实现参考：
`/Users/monoku/Desktop/Radeonized copy`（`wujie14-680m`，`cb28d56`/`abd7646` 叠加未提交改动）。
本轮只写方案，不改源码、不提交、不加载 kext。

## 1. 问题陈述（已在当前 2.0.1 源码核实）

- 内部面板 BOE NE140QDM-NX2 的 EDID base block：
  - header `00 ff ff ff ff ff ff 00`；
  - bytes 8-11 = `09 e5 f2 0a`（厂商 0x09E5 / 产品 0x0AF2）；
  - byte 21 = `0x1e` = 30 cm，byte 22 = `0x13` = 19 cm，即 300x190 mm ≈ 14.0"。
  - 该数据只出现在旧分支硬编码 `kBOE_EDID`（旧 `RBAMDFramebuffer.cpp:67`）及
    `tools/hosttest/panel_test.c`，当前 2.0.1 不携带该常量。
- 当前 2.0.1 的 `RBAMDFramebuffer::getInformationForDisplayMode()`
  （`src/fbkext/RBAMDFramebuffer.cpp:1728`）在 `bzero(info, sizeof(*info))` 后只填
  `nominalWidth/nominalHeight/refreshRate/maxDepthIndex/flags`，**没有任何**
  `imageWidth`/`imageHeight` 赋值。`getPixelInformation()`
  （`src/fbkext/RBAMDFramebuffer.cpp:1773`）只填 `activeWidth/activeHeight/...`，
  `IOPixelInformation` 本身没有物理尺寸字段，不是需修改点。
- 全仓库 grep `imageWidth|imageHeight` 在当前 2.0.1 的 `RBAMDFramebuffer.cpp` 中零命中，
  因此 `IODisplayModeInformation.imageWidth/imageHeight` 保持 0；
  `CGDisplayScreenSize()` 在 0/0 时回退到 903x564 mm（约 42"），与报告一致。
- 旧分支分析（行号来自旧副本）：
  - 新辅助头 `src/common/rb_panel.h`：`rb_panel_size_from_edid()` 与错误码
    `RB_PANEL_OK/E_ARGS/E_HEADER/E_CHECKSUM/E_ZERO/E_RANGE`（`rb_panel.h:29-36,61-100`），
    cm→mm 乘 10、范围 10..3000 mm、拒绝 0 与 0xff、失败不写 `*out`；
    `rb_panel_err_code()`（`rb_panel.h:104-110`）。
  - 旧 `src/common/rb_defaults.h:88-97` 将 `-rbgpufbpanelsize` 放入
    `rb_default_on_tokens`（默认开启，注释与代码中的“opt-in until V-P0”描述略有出入，
    实际是默认表内）。
  - 旧 `RBAMDFramebuffer.hpp:948-954`：`panelWmm/panelHmm/panelSizeWhy`。
  - 旧 `RBAMDFramebuffer.cpp:1048-1067`：在 `start()` 中解析并发布
    `RBFBPanelSizeW/H/Why`。
  - 旧 `imageWidth/imageHeight` 赋值点：
    - `getInformationForDisplayMode()` 的 detailed 分支（旧 `.cpp:1881-1884`）和
      base 分支（旧 `.cpp:1904-1907`）；
    - detailed timing 校验/构造 `modeInfo` 处（旧 `.cpp:2157-2159`）。
  - 旧分支用 `kBOE_EDID`（旧 `.cpp:67-100`）作为唯一数据源，**该硬编码必须丢弃**。

## 2. 当前 2.0.1 已有的 EDID 来源（应复用，而非新增读取路径）

- `src/common/rb_ddc.h`（Issue #13 / 3iss-d）已经做：
  - `rb_ddc_validate_blob()`（`rb_ddc.h:69-106`）：128 B 倍数、header、base/扩展
    checksum 校验；`rb_ddc_phys_cm()`（`rb_ddc.h:140-154`）解析 bytes 21/22。
- `RBAMDFramebuffer::ddcSetup()`（`src/fbkext/RBAMDFramebuffer.cpp:2624`）：
  1. 优先从 provider 属性 `RBFBEDID`，其次 `IODisplayEDID` 注入（`.cpp:2642-2660`）；
  2. 否则在 HPD 0 的内部 eDP 上经 AUX0 运行时读取 EDID（`.cpp:2683-2719`）。
  校验后的字节存入成员 `ddcEdid[RB_DDC_MAX_BYTES]`，块数为 `ddcBlockCount`，
    状态为 `ddcReady`/`ddcSrc`/`ddcWhy`（`RBAMDFramebuffer.hpp:987-1004`）。
    属性 `RBFBDDCPhysWcm/Hcm` 也已由 `ddcPhysWcm/ddcPhysHcm` 发布。
- 因此 2.0.1 的尺寸修复应直接消费 `ddcReady/ddcEdid/ddcBlockCount`：
  传入 `ddcEdid, ddcBlockCount * RB_DDC_BLOCK_LEN` 给新的 `rb_panel_size_from_edid()`，
  不新增 I2C/AUX 读取、不硬编码任何面板 EDID。`ddcSetup()` 已经完成基础校验，
  `rb_panel.h` 再校验 header/checksum 是廉价的独立防线，也保留“拒绝=保持 0”的语义。

## 3. 当前 2.0.1 顺序约束与字段现状

- 启动顺序（`src/fbkext/RBAMDFramebuffer.cpp`）：
  - `hubpSetup()` `.cpp:1026`；`blSetup()` `.cpp:1032`；`modeSetup()` `.cpp:1057`；
  - `ddcSetup(provider)` `.cpp:1146`（注释明确：在 `hubpSetup` 之后、`IOFramebuffer::start()`
    之前，`.cpp:1143-1145`）；
  - `IOFramebuffer::start(provider)` `.cpp:1269`，它才创建 `IODisplayConnect`，
    IODisplay 随后匹配并调用 `getInformationForDisplayMode()` 等 getter。
- 结论：`ddcSetup()` 在任何显示模式查询之前完成。新增的尺寸计算应放在
  `ddcSetup()` 之后、`IOFramebuffer::start()` 之前（见 §4）。
  即使 `IOFramebuffer::start()` 内部提前触发 `getDisplayModeCount()`，当前顺序
  （`modeSetup()` 也在 start 之前）已经证明这是项目采用的“先准备、后 start”模式。
- 当前 `.hpp` 中不存在 `panelWmm/panelHmm/panelSizeWhy` 字段；只有 DDC 字段
  （`RBAMDFramebuffer.hpp:987-1004`，含 `ddcPhysWcm/Hcm`）。
- 当前 `rb_defaults.h` 不含 `-rbgpufbpanelsize`；`-rbgpufbedid` 已在
  `rb_board_on_tokens`（`rb_defaults.h:386`，默认开启，按板卡 master off 控制）。
- 当前 `getInformationForDisplayMode()`（`.cpp:1728-1764`）和
  `getPixelInformation()`（`.cpp:1773-1791`）如 §1 所述没有 `imageWidth/imageHeight`。

## 4. 实施方案（仅 2.0.1 适配）

### 4.1 新增 `src/common/rb_panel.h`（freestanding，仅依赖 `stdint/stddef`）

从旧副本移植 `rb_panel_size_from_edid()`、`rb_panel_checksum_ok()`、
`rb_panel_err_code()` 及错误码常量/`RB_PANEL_*` 限制。**不要**移植旧文件中的
`RB_BOE_VENDOR_ID/PRODUCT_ID` 及 `rb_panel_is_boe_09e5_0af2()`（那是旧 HiDPI
scaled-timing 分支的面板身份判断，不属于本修复）。保留语义：

- 输入必须 `>= 128 B`；检查 header、base checksum；
- bytes 21/22 为 0 -> `E_ZERO`；为 `0xff` -> `E_RANGE`；
- 结果 mm = cm * 10，范围 10..3000 mm；失败不修改 `*out`。

### 4.2 宿主测试 `tools/hosttest/panel_test.c`（新增并注册）

在 `Makefile` 的 `HOSTTEST_SRCS` 增加 `tools/hosttest/panel_test.c`，在
`tools/hosttest/hosttest.c` 增加 `int panel_tests(void);` 声明并在 main 中调用。
测试用例（全部使用合成/测试字节，不把面板当常量硬编码进 kext）：

1. 合法 EDID（30x19 cm，如旧 `panel_test.c` 的 BOE 字节，可保留在 hosttest 作为
   “本机面板样本”）：`RB_PANEL_OK`，`300x190 mm`；
2. 最小合成 base block（header+尺寸+正确 checksum）：2560x1600 面板的 30x19 场景；
3. 短长度（127 B / 0 B / NULL）-> `E_ARGS` 且 `*out` 不变；
4. 坏 header -> `E_HEADER` 且 `*out` 不变；
5. 坏 checksum（翻转 byte 127）-> `E_CHECKSUM` 且 `*out` 不变；
6. `0x00/0x00` -> `E_ZERO`；`0xff/0xff` -> `E_RANGE`；越界值（如 0x01/0x01 对应 10mm
   边界按实现验证、或 >3000mm）-> 对应码；
7. `rb_panel_err_code()` 枚举值保持；
8. 可补充“EDID 仅 128 B（无扩展块）也能通过”，验证只读 base block。

### 4.3 `RBAMDFramebuffer` 字段、启动与诊断

- `RBAMDFramebuffer.hpp` 增加（命名沿用项目 `RBFB` 风格）：
  ```cpp
  uint16_t panelWmm{0};
  uint16_t panelHmm{0};
  uint32_t panelSizeWhy{0};   // rb_panel_err 码；0=OK
  ```
  并新增 `void panelSizeSetup();`（或直接在 `ddcSetup()` 之后调用）。
- `RBAMDFramebuffer.cpp`：
  - `#include "rb_panel.h"`；
  - 在 `start()` 中 `ddcSetup(provider)`（`.cpp:1146`）之后、
    `IOFramebuffer::start(provider)`（`.cpp:1269`）之前调用 `panelSizeSetup()`；
  - `panelSizeSetup()` 逻辑：
    - 若 `!panelSizeArmed`（见 4.4）则返回（字段保持 0，属性可不发或发 0，遵循旧实现仅在 armed 时发布）；
    - 若 `ddcReady && ddcBlockCount > 0`：
      `panelSizeWhy = rb_panel_err_code(rb_panel_size_from_edid(ddcEdid, ddcBlockCount * RB_DDC_BLOCK_LEN, &ps))`；
      成功则写入 `panelWmm/Hmm`，失败保持 0；
    - 若无有效 EDID，`panelSizeWhy` 发布明确码（如新定义 `RB_PANEL_E_NO_EDID` 或复用
      `E_ARGS` 并在属性中同时发布 `RBFBDDCWhy`；建议新增 `RB_PANEL_E_NO_EDID = 6`
      并在 helper 中保持 0..5 原有含义不变，或发布 `panelSizeWhy = 0` 且
      `panelWmm/Hmm=0`；方案采用一个清晰的拒绝码，避免“0=成功”误导）；
    - 发布 `RBFBPanelSizeW`、`RBFBPanelSizeH`、`RBFBPanelSizeWhy`（`setProperty(..., 32)`），
      诊断码始终发布（rule 14）。
  - 在 `getInformationForDisplayMode()`（`.cpp:1728`）的 `bzero` 之后、返回前：
    ```cpp
    if (panelWmm && panelHmm) {
        info->imageWidth = panelWmm;
        info->imageHeight = panelHmm;
    }
    ```
    当前 2.0.1 只有一个 mode 路径，没有旧分支的 detailed path；若未来
    2.0.1 后续合入其他 mode 路径，同一 helper 可用于所有 `IODisplayModeInformation`
    构造点。**不要**改 `getPixelInformation()` 的返回尺寸字段（结构体无该字段，
    也不应改变 active raster）。
  - 不新增 `RBFBPanelSize` 之外的行为：不改 mode 列表、不改 geoW/geoH、不改
    refresh、不写 DCN/ATY/HUBP/VBL 任何寄存器，不触碰 `getDisplayModeCount()`。

### 4.4 启动令牌 `-rbgpufbpanelsize` 与默认值

- 在 `src/common/rb_defaults.h` 的 `rb_default_on_tokens` 增加
  `"-rbgpufbpanelsize"`，并写清：
  - 仅元数据（`IODisplayModeInformation.imageWidth/Height`），无寄存器写入；
  - 失败路径 = 修复前行为（字段为 0，仍回退 42"），与项目“默认打开的失败模式必须是
    旧行为”的约定一致（参考同文件 `-rbgpufbglcave`、`-rbgpufbgpuname` 注释）；
  - disarm：由 `rb_off_token()` 自动派生 `-rbgpunofbpanelsize`；`-rbgpustock` 也关闭；
  - 与现有 `-rbgpufbedid` 的关系：尺寸读取依赖 DDC 缓存；若 `-rbgpufbedid` 被关闭或
    EDID 拒绝，则 `panelSizeWhy` 发布拒绝码、`panelWmm/Hmm` 保持 0，行为回到 42" 回退。
- 若更严格遵循“新功能先 opt-in 等一次实测”，可先不加默认表只接受正 token；
  但本方案推荐默认开启：失败模式严格等于旧行为，且 hosttest/break-it 会覆盖拒绝路径，
  这与 2.0.1 中“默认开、可 neg 关闭”的惯例一致。
- 同步更新 `tools/hosttest/defaults_test.c`：若存在 token 前缀/冲突检查，确认
  `-rbgpufbpanelsize` 与 `-rbgpufbpanelsize` 派生负 token 不冲突（rule 30）。

## 5. 兼容性、风险与不做事项

- 参考板 1920x1080：若 EDID 字节 21/22 有效，得到其真实尺寸；若无效/缺失/拒绝，
  `panelWmm/Hmm=0`，保持原来 42" 回退，零行为变化。
- 无硬编码 EDID：不移植 `kBOE_EDID`；EDID 只来自 2.0.1 已验证的
  `RBFBEDID`/`IODisplayEDID` 属性或 AUX0 读取结果（`src/common/rb_ddc.h`）。
- 不猜测：0、0xff、越界、坏 header/checksum 均拒绝并发布 `RBFBPanelSizeWhy`。
- 不改 mode 列表 / 不改 `setDisplayMode` / 不改 HiDPI flags / 不改 detailed timing /
  不改 ATY/HUBP/VBL/DCN。
- **明确不做**：旧分支的 2880x1800 HiDPI detailed timing、scaler Stage A/B、BOE
  身份判断（`rb_panel_is_boe_09e5_0af2`）以及相关 mode/backing store 修改均属于独立
  工作，不在本次 panel-size 修复范围内。
- 由于只改 `IODisplayModeInformation` 的两个 UInt16 元数据字段，显示器模式枚举、
  `CGDisplayScreenSize()` 以外的显示行为、窗口/刷新/背光均不变；风险限于“EDID 决定
  的物理尺寸是否与报告一致”。

## 6. 验收计划

1. **hosttest**：`make hosttest`（ASan/UBSan，`-Werror`）全部通过，含新增
   `panel: ok` 用例；运行 `make hosttest` 失败即阻断。
2. **break-it**：分别破坏 header、checksum、bytes 21/22 为 0、0xff、截短长度，
   确认 hosttest 真实 FAIL（非仅 compile），且失败时不发布 `*out`、`panelWmm/Hmm`
   保持 0。
3. **构建/UUID**：`make fbkext`（及需要的 `make kext`）必须通过；记录并对比
   `RBAMDFramebuffer.kext` 的 UUID 已变化，确认不是旧二进制。
4. **启动观测（不要求 sudo/加载在本任务内执行）**：
   - `ioreg -l` / `system_profiler SPDisplaysDataType` 查看
     `RBFBPanelSizeW=300`、`RBFBPanelSizeH=190`、`RBFBPanelSizeWhy=0`、
     `RBFBDDCPhysWcm=30`、`RBFBDDCPhysHcm=19`；
   - `CGDisplayScreenSize()` 返回约 300x190 mm（14"），不再 903x564 mm（42"）；
   - 模式列表、当前分辨率 2560x1600、刷新率、ATY/VBL 计数与修复前一致；
   - 关闭 `-rbgpufbedid`（或负 token）时，确认 `RBFBPanelSizeWhy` 为拒绝码、
     面板尺寸回到旧回退，且系统仍正常启动。

## 7. 关键源码行号索引

- 当前 `src/fbkext/RBAMDFramebuffer.cpp:1728` `getInformationForDisplayMode()`
  （无 `imageWidth/imageHeight` 赋值）；`:1773` `getPixelInformation()`；
  `:1146` `ddcSetup()` 调用；`:1269` `IOFramebuffer::start()`；
  `:2624` `ddcSetup()` 定义；`:2642-2719` 属性/ AUX EDID 来源。
- 当前 `src/fbkext/RBAMDFramebuffer.hpp:987-1004` DDC 缓存与字段。
- 当前 `src/common/rb_ddc.h:69-106` 校验、`:140-154` 物理 cm 解析。
- 当前 `src/common/rb_defaults.h:386` `-rbgpufbedid` 默认项。
- 旧 `src/common/rb_panel.h:29-36,61-100,104-110`。
- 旧 `src/fbkext/RBAMDFramebuffer.cpp:67-100`（`kBOE_EDID`，仅作对照不复用）、
  `:1048-1067`（P0 启动块）、`:1851/1881-1884/1904-1907/2157-2159`（旧 getter 尺寸赋值）、
  `:2359`（旧 `getPixelInformation`）、旧 `RBAMDFramebuffer.hpp:948-954`、
  旧 `src/common/rb_defaults.h:88-97`。
- 旧 `tools/hosttest/panel_test.c` 作为测试结构参考；旧 `docs/local/p0-panel-size-report.md`
  为旧验收记录（仅参考，不照搬）。
