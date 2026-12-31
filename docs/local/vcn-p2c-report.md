# VCN Phase 2c 报告：opt-in `-rbgpuvahw` 官方 Navi21 视频属性发布（vcn-p2c）

> 分支 `wujie14-680m`，基线 HEAD `0d4cb2f778d42e5143fa7762880d9de6825eccb9`（`git rev-parse HEAD` 确认；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入提交）。
> 本任务为源码/测试实现 + 构建验证，**未做任何硬件寄存器/mailbox 写**；未 sudo、未安装/卸 kext、未改 boot-args、未重启、未 push、未改 main；未读 NootedRed/NootRX。无新的用户实机读数（用户实机步骤见 §5）。
> 提交范围：仅源码/测试/Makefile 与 `docs/JOURNAL.md`；本报告与 `docs/local` 不提交，`third_party/`、`build*/`、用户文件不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2c（在加速器节点补齐 Apple 官方 Navi21 视频属性，默认关闭）
- 基线提交：`0d4cb2f778d42e5143fa7762880d9de6825eccb9`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p2b-va-driver-report.md`、`docs/local/vcn-p2b-acceptance.md`、`docs/local/vcn-p1-final-acceptance.md`；`docs/JOURNAL.md` 的 `3gva` / `-rbgpuhevc` / `configureDevice` 条目。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_vahw.h` | 新增：视频属性常量与纯逻辑门（token/vcnfw/stock/accelerator 拒绝码） | 否 |
| `src/plugin/RembrandtGPUPeer.hpp` | 新增 `publishVideoPropsVAHW()` 与 `vahwDone/vahwTries` 成员 | 否 |
| `src/plugin/RembrandtGPUPeer.cpp` | 新增属性构造/发布/回读诊断；在 `handlePostRegister` 的 0x06 返回后调用，`performRefreshDiag` 重试 | 否（仅 IORegistry `setProperty`） |
| `tools/hosttest/vahw_test.c` | 新增 gate/常量 hosttest | 否 |
| `tools/hosttest/hosttest.c` | 注册 `vahw_tests()` | 否 |
| `Makefile` | `HOSTTEST_SRCS` 加入 `vahw_test.c` | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p2c` 条目（仅提交该文件） | 否 |

明确未做：未改 `-rbgpuhevc` 语义、未改 2cc、未改显示路径、未改 `src/plugin/Info.plist` 的默认 personality、未修改任何硬件寄存器/mailbox、未做 VCN 上电或命令提交。

## 3. 实现说明

### 3.1 官方属性来源（只读核对）

来源：`/System/Library/Extensions/AMDRadeonX6000.kext/Contents/Info.plist` 的 `AMDNavi21GraphicsAccelerator` personality（`:346-426`）：

- `IODVDBundleName = AMDRadeonVADriver2`（`:360-361`）
- `IOGVACodec = AMDVCN2`（`:362-363`）
- `IOGVAHEVCDecode = "1"`（`:371-372`，plist 类型为 string）
- `IOGVAHEVCDecodeCapabilities`（`:373-399`）：
  - `VTPerProfileDetails`：profile `1`/`2`/`3` 各 `VTMaxDecodeLevel = 153`
  - `VTSupportedProfileArray = [1, 2, 3]`
- `IOGVAHEVCEncode = "1"`（`:400-401`，string）
- `IOGVAHEVCEncodeCapabilities`（`:402-420`）：
  - `VTPerProfileDetails`：profile `1` 的 `VTMaxEncodeLevel = 153`
  - `VTQualityRating = 50`、`VTRating = 350`
  - `VTSupportedProfileArray = [1]`
- 官方同块还有 `IOGVAH264EncodeCapabilities`（`:364-370`，`VTQualityRating=50`、`VTRating=350`）；本任务**未复制**该键：任务只要求 HEVC 与 bundle/codec，且 3gva-b 已证 Navi21 的 H.264 编码分支不可达，避免额外广告 H.264 编码。

实现按上述内容新建 `OSDictionary`/`OSArray`/`OSNumber`/`OSString` 对象后 `setProperty`，未修改任何注册表借用对象，遵守 RULES 42；能力字典由 `OSDictionary::withCapacity` 新建并逐项 `setObject`，读取回读只读不写。

### 3.2 Token 与门控

- 新 token：`-rbgpuvahw`，**opt-in，默认关闭**。
- 生效条件：必须同时具有 `-rbgpuvcnfw`，且非 stock（`rbgpu_stock()` 为假）。理由：无 VCN 固件时不应广告硬件能力（与 p2b 方案 A 一致）。
- Token 冲突检查：源码中 `-rbgpuv*` 仅有 `-rbgpuvahw`、`-rbgpuvbl`、`-rbgpuvblpump`、`-rbgpuvcnfw`、`-rbgpuvcnstat`、`-rbgpuvmpteng1`、`-rbgpuvramadj`；`-rbgpuvahw` 不是任何现有 token 的前缀，现有 token 也不是它的前缀（rule 30）。
- 未改 `src/plugin/Info.plist`：发布为运行时 `setProperty`，默认 personality 与默认行为不变。

### 3.3 发布时机与位置

- 纯逻辑门：`src/common/rb_vahw.h` 的 `rb_vahw_path()` / `rb_vahw_armed()`。
- 插件实现：`src/plugin/RembrandtGPUPeer.cpp` 的 `RembrandtGPUPeer::publishVideoPropsVAHW()`（位于 `publishAtyName2CB()` 之后、`handlePostRegister()` 之前）。
- 调用点：
  1. `handlePostRegister()` 中 request 0x06 返回后（`g_rb_peer_stage |= 4` 后）；此时 accelerator 的 `configureDevice` 链路已走过。
  2. `performRefreshDiag()` 中 `publishAtyName2CB()` 之后重试；以 `(g_rb_peer_stage & 4)` 为就绪条件，未就绪时给 `vahw_refusal=3` 并等待，不提前发布。
- 发布目标：`accelerator`（`AMDRadeonX6000_AMDNavi21GraphicsAccelerator` 实例）本节点。
- 成功发布后 `vahwDone=1`，不再重试；失败记录拒绝码。

### 3.4 诊断键与判读

所有键由 `rbgpu_diag_set_num` 发布到 `RBGPUDiag`（可用 `ioreg -rc RembrandtGPUPeer | grep -E 'vahw_'` 读取）：

| 键 | 含义 |
|---|---|
| `vahw_on` | 1 = `-rbgpuvahw` 且 `-rbgpuvcnfw` 且非 stock（已武装）；否则 0 |
| `vahw_refusal` | 0=OK；1=token 缺失；2=`-rbgpuvcnfw` 缺失/stock；3=等待 accelerator/0x06 返回；4=stock；5=字典分配失败；6=setProperty 失败；7=回读不匹配 |
| `vahw_tries` | 发布尝试次数 |
| `vahw_was_bundle` / `vahw_was_codec` / `vahw_was_dec` / `vahw_was_enc` | 写入前状态：0=不存在，1=存在但类型/值不同，3=存在且与目标一致 |
| `vahw_set` | `setProperty` 成功位图：bit0 bundle、bit1 codec、bit2 dec、bit3 enc、bit4 dec caps、bit5 enc caps（全 1 = 0x3f） |
| `vahw_readback_bundle` / `vahw_readback_codec` | 回读状态同 0/1/3 |
| `vahw_dec` / `vahw_enc` | 回读 `IOGVAHEVCDecode/Encode` 状态 0/1/3 |
| `vahw_caps_dec` / `vahw_caps_enc` | 能力字典回读：0=不存在，1=存在但结构不匹配，2=结构与官方值一致 |

已发布键：`IODVDBundleName`、`IOGVACodec`、`IOGVAHEVCDecode`、`IOGVAHEVCEncode`、`IOGVAHEVCDecodeCapabilities`、`IOGVAHEVCEncodeCapabilities`。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过：`hosttest: all passed`；`vahw` 13 条全 ok；无 FAIL |
| break-it 1 | 破坏 `rb_vahw_path` 的 vcnfw 门（`RB_VAHW_E_VCNFW` → `RB_VAHW_OK`） | `FAIL vahw: token without -rbgpuvcnfw refuses with E_VCNFW`；恢复后过；无 `error:` |
| break-it 2 | 破坏 stock 门 | `FAIL vahw: stock refuses with E_STOCK`；恢复后过；无 `error:` |
| break-it 3 | 破坏 token 门 | `FAIL vahw: default: token absent refuses with E_TOKEN`；恢复后过；无 `error:` |
| break-it 4 | 破坏 accelerator 门 | `FAIL vahw: missing accelerator refuses with E_NO_ACCEL`；恢复后过；无 `error:` |
| break-it 5 | 破坏 `RB_VAHW_BUNDLE_NAME` 常量 | `FAIL vahw: bundle name matches official Navi21`；恢复后过；无 `error:` |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功 |
| 构建 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `5194557F-0692-3D13-823F-5A37D0421063` (x86_64) |
| 系统 KC 检查 | `kmutil libraries -p build/out/RembrandtGPU.kext \| grep -c SystemKernelExtensions.kc` | 0 |
| Info.plist 检查 | `grep -c IOGraphicsFamily src/plugin/Info.plist` | 0 |
| 硬件访问 | 无寄存器/mailbox 读写 | 仅 IORegistry `getProperty/setProperty` |

## 5. 实机/用户验证

本任务**无新的用户实机读数**。用户实机步骤（需要用户执行，助手不执行）：

1. 安装构建产物：`sudo tools/efi.sh install`
2. 加入 boot-args：`sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpuvahw`（若需同时看 PSP 可加 `-rbgpupspstat`）
3. 重启
4. 读取能力与属性：
   - `~/Radeonized/build/out/vtcaps`（或 `env -u DYLD_INSERT_LIBRARIES make vtcaps && ./build/out/vtcaps`）
   - `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l | grep -E 'IODVDBundleName|IOGVACodec|IOGVAHEVC'`
   - `ioreg -rc RembrandtGPUPeer | grep -E 'vahw_'`
   - 日志确认 VA 驱动加载（示例：`/usr/bin/log show --last 5m --predicate 'eventMessage CONTAINS[c] "AMDRadeonVADriver"'`）
5. 判读表：

| 观测 | 期望/判读 |
|---|---|
| `vahw_on` / `vahw_refusal` | `vahw_on=1`，`vahw_refusal=0`；否则按拒绝码定位（2=缺 vcnfw，3=未到发布时机，7=回读失败） |
| `vahw_set` / `vahw_readback_*` | `vahw_set=3f`，bundle/codec/dec/enc 回读=3，caps=2 |
| accelerator 节点属性 | 出现 `IODVDBundleName=AMDRadeonVADriver2`、`IOGVACodec=AMDVCN2`、`IOGVAHEVCDecode/Encode=1` 及两个 capability 字典 |
| `vtcaps` | 观测 H.264/HEVC 硬件解码是否首次变 `YES`（HEVC 历史上 `-rbgpuhevc` 已能变 YES；H.264 是本次关键观察） |
| 日志 | `AMDRadeonVADriver2` 是否被 GVA/VideoToolbox 加载；若无加载记录，记录完整谓词/时间窗（rule 36） |
| 会话 | 属性存在不等于可解码；若 session 失败记录错误码，不把“属性出现”当作硬件成功 |

6. 回滚：`sudo tools/efi.sh bootarg remove -rbgpuvahw` 后重启；`-rbgpuvcnfw` 可按需保留/移除。默认（无 `-rbgpuvahw`）行为不变。

未验证项：上述实机属性加载、`AMDRadeonVADriver2` 加载、`vtcaps` H.264 变化、真实解码 session、VCN 引擎上电。

## 6. 风险与遗留

- 未闭合 1：`IODVDBundleName`/`IOGVACodec`/HEVC 属性发布后，GVA/VideoToolbox 是否实际选择 VA2 并加载 `AMDRadeonVADriver2` 仍需用户实机观测。
- 未闭合 2：属性广告可能使应用从软件回退转到尝试硬件解码；当前 VCN 引擎尚未上电/初始化（vcn-p2a/p1 结论），失败路径需用户记录，故默认必须关闭。
- 未闭合 3：H.264 是否因缺少 `IOGVAH264EncodeCapabilities` 或其它 GVA 键仍为 NO 未知；本任务未复制 H.264 编码 capability（理由见 §3.1）。
- 未闭合 4：本次只发布属性，不写 VCN 寄存器/mailbox；真实解码/编码仍需后续阶段与 2cc/HEVC session 验证。
- 回滚路径：移除 `-rbgpuvahw` 并重启；若需完全回到无注入，同时移除 `-rbgpuvcnfw`。
- 需要总指挥决定：是否按上述用户步骤安排一次 opt-in 实机 boot，以及是否在观测到 H.264 YES 后进入 VCN 上电/会话只读采样。

## 7. 子代理结论

- 已实现默认关闭的 `-rbgpuvahw`（需 `-rbgpuvcnfw` 且非 stock），在 accelerator 节点运行时发布官方 Navi21 的 VA bundle/codec 与 HEVC decode/encode 属性，遵守 RULES 42（新建对象）、不写任何硬件寄存器/mailbox、不改默认 personality/显示/2cc/`-rbgpuhevc`。
- hosttest（含新增 13 条）、5 项 break-it、plugin 构建、UUID、系统 KC 与 Info.plist 检查全部通过。
- 是否达成阶段目标：是（代码/构建/静态验证完成）；实机验证待用户按 §5 执行。
- 是否可进入下一阶段：等待用户 opt-in boot 观测后决定。
- 子代理签名/日期：vcn-p2c，2026-12-31
