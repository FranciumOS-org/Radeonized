# VCN Phase 2d 检查报告：`-rbgpuvahw` 实机 boot 读数分析（vcn-p2d）

> 分支 `wujie14-680m`，HEAD `a1d3ed2`（`git rev-parse --short HEAD` 确认）；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入。
> 本任务为**只读分析**：未改源码/测试/Makefile，未 sudo、未安装/卸载 kext、未改 boot-args、未重启、未 push、未改 main；未读 NootedRed/NootRX。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2d` 条目；本报告不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2d（vcn-p2c `-rbgpuvahw` 实机 boot 读数的只读检查）
- 基线提交：`a1d3ed2`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p2b-va-driver-report.md`、`docs/local/vcn-p2c-report.md`、`docs/local/vcn-p2c-acceptance.md`、`docs/local/vcn-p1-final-acceptance.md`；`docs/JOURNAL.md` 的 `vcn-p2a/p2b/p2c` 与 `-rbgpuhevc` 条目。
- 回答的问题：`-rbgpuvahw` boot 后 `vahw_*`、`vtcaps`、`ioreg`、日志读数如何判读；VA 驱动是否加载；下一步做什么。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2d-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p2d` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile；未改 boot-args；未安装/卸载 kext；未 sudo；未重启；未 push；未做任何 GPU/PSP/VCN 寄存器或 mailbox 写。

## 3. 调查结论（基于证据）

### 3.1 `vahw_*` 读数：全部是状态码/位图，不是计数；属性确已发布

定义来源：`docs/local/vcn-p2c-report.md` §3.4 与 `src/plugin/RembrandtGPUPeer.cpp:4569-4795`（`rbgpu_vahw_str_state`、`rbgpu_vahw_caps_state`、`publishVideoPropsVAHW`）。

| 键 | 读数 | 定义 | 判读 |
|---|---|---|---|
| `vahw_on` | 1 | token + vcnfw 且非 stock 已武装 | 武装成功 |
| `vahw_refusal` | 0 | 0=OK；1=token 缺失；2=vcnfw 缺失/stock；3=等 accelerator；4=stock；5=alloc；6=set；7=readback | 成功，无拒绝 |
| `vahw_tries` | 1 | 发布尝试次数（**计数**） | 第一次即成功，无重试 |
| `vahw_was_bundle` / `_codec` / `_dec` / `_enc` | 0 | 写入前：0=不存在，1=类型/值不对，3=已一致 | 发布前四项都不存在（插件 personality 确实无视频键） |
| `vahw_set` | **63** | **位图**：bit0 bundle、bit1 codec、bit2 dec、bit3 enc、bit4 dec caps、bit5 enc caps | `63 = 0x3f`，六个 `setProperty` 全部成功（**不是次数**） |
| `vahw_readback_bundle` / `_codec` | 3 | 回读状态 0/1/3 | 存在且与目标一致 |
| `vahw_dec` / `vahw_enc` | 3 | 回读 `IOGVAHEVCDecode` / `IOGVAHEVCEncode` 状态 0/1/3 | 均 `"1"`，与目标一致 |
| `vahw_caps_dec` / `vahw_caps_enc` | 2 | 0=不存在，1=结构不匹配，2=与官方值一致 | 两个能力字典结构与 Navi21 官方值一致 |

- `was_*=0` 说明这些属性在本次发布前**不存在**，与 `vcn-p2b` 的结论（插件 personality 丢失官方视频键）一致。
- 本会话同一 boot 只读复核 `ioreg -rc RembrandtGPUPeer` 得到完全相同的 `vahw` 值；`ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l` 实测六个属性都在：
  - `IODVDBundleName = "AMDRadeonVADriver2"`
  - `IOGVACodec = "AMDVCN2"`
  - `IOGVAHEVCDecode = "1"`、`IOGVAHEVCEncode = "1"`
  - `IOGVAHEVCDecodeCapabilities = {VTPerProfileDetails={1/2/3 各 VTMaxDecodeLevel=153}, VTSupportedProfileArray=(1,2,3)}`
  - `IOGVAHEVCEncodeCapabilities = {VTPerProfileDetails={1: VTMaxEncodeLevel=153}, VTQualityRating=50, VTRating=350, VTSupportedProfileArray=(1)}`
- 注：`docs/local/vcn-p2c-acceptance.md` §4 判读表把 `vahw_set` 写成 `1`，与 p2c 报告 §3.4 的位图定义（全 1 = `0x3f` = 63）不一致；实测 63 才是全部 set 成功的值，p2c 验收那处是笔误，应更正。

### 3.2 `vtcaps` 变化与 `-12903` 的含义

用户读数（本会话实测 `./build/out/vtcaps` 完全复现）：

- DECODE：H.264 **YES**、HEVC **YES**、VP9 no、AV1 no。
- ENCODE（hardware-required `VTCompressionSessionCreate`）：H.264 `-12903`、HEVC `-12903`、VP9 `-12908`、AV1 `-12908`。
- LIST：`18 encoders, 3 hardware`：`Apple H.264 (HW)`、`Apple HEVC (HW)`、`Apple Muxed Alpha-Apple HEVC (HW)`。

**变化与含义：**

- 对照 p2b 基线（boot 633）：decode 全 no、encode 全 `-12908`、15 encoders 0 hardware。本次 H.264 从 no 变 YES 是 p2c 的关键新结果——与 p2b 的预测一致：H.264 依赖 GVA 的 `IOGVACodec`/`IODVDBundleName` + VA 通道，而不是 AVD 路径。
- 对照 `-rbgpuhevc` 时代（`docs/JOURNAL.md:74824`）：当时 HEVC decode YES、只有 2 个 HEVC 硬件 encoder 被列出，硬件要求 HEVC session 同样失败 `-12903`。所以**“硬件 encoder 被列出但 session 失败 -12903”与 `-rbgpuhevc` 时代完全一致，不是新回归**；新的是 H.264 decode YES 且 H.264 (HW) 也出现在列表里。
- 错误码语义（`/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk/.../VideoToolbox.framework/.../VTErrors.h`）：
  - `kVTInvalidSessionErr = -12903`（**不是** `kVTVideoEncoderNotAvailableNowErr`）
  - `kVTCouldNotFindVideoEncoderErr = -12908`
  - `kVTVideoEncoderNotAvailableNowErr = -12915`（-12913 是 `kVTVideoDecoderNotAvailableNowErr`）
  因此 `-12903` 不能读成“现在没有这个 encoder”；它表示 encoder 已被找到/选中，但 session 创建阶段失败（invalid session）。
- VT XPC 日志给出了更里层的失败点（`VTEncoderXPCService`，本会话 `/usr/bin/log show`）：
  - `(AppleGVA) GVA error: AVDCreateGPUAccelerators: Error loading GPU renderer`
  - `(AppleGVA) GVA encoder error: AVFQTXENC_CreateInstance fails with error -12915, unsupported usage 0`
  - `(AppleGVAHEVCEncoder) Error: Encoder failed for all vendors` / `Error. HW Encoder is not available.`
  即内层确实是 `-12915`（`kVTVideoEncoderNotAvailableNowErr`），但它发生在 GVA 的 encoder instance 创建内部，VT 对外返回 `-12903`。LIST 与 ENCODE 的“分歧”是同一现象：硬件 encoder 被注册/列出，但 GVA+VA/VCN 的实际会话建立失败。

**2cc stub 是否仍是瓶颈：** 仍安装且无条件返回 true（`src/plugin/kern_start.cpp:5772-5780`，符号路由 `:26602-26611`）；decode 路径的 `AMDVCN2DecChannel::allocateMemoryResources` 未被 stub（p2a §3.2/E），所以 2cc **不可能解释 decode 侧问题**。对 encode：stub 本身不会因“返回 false”导致 `-12903`；但“返回 true 而未真正分配”仍可能让后续路径失败。当前 GVA 日志的失败点在 `AVFQTXENC_CreateInstance` / GPU renderer 加载，尚不能证明 `allocateMemoryResources` 已被调用（插件 `rbgpu_log` 的 `2cc:` 行未在 unified log 中检索到；这不等于没调用，见 §3.3 的日志说明）。因此 2cc 是编码的**未验证嫌疑**，不是已证瓶颈；在 decode 未测之前不应先动它。

### 3.3 `log show ... AMDRadeonVADriver` 0 行 ≠ 未加载；本 boot VA2 实际已加载

- `AMDRadeonVADriver2` 是 userspace `BNDL`（`Contents/Info.plist` 只有 `CFBundle*`，无 IOKitPersonalities），在 dyld shared cache 中，由 GVA 需要时加载，不是 kext、没有 kextd 加载事件；`log show` 默认级别也不记录 dyld/dylib 加载。本会话 `/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS[c] "AMDRadeonVADriver"'` 只命中查询进程自身（2 行），与“0 行”一致，不能据此判断未加载（p2b 报告已有同样结论）。
- **同 boot 只读证据（本会话）**：
  - `ps`：`VTEncoderXPCService`（pid 1446，启动 20:05:16；boot 20:03:36）、`avconferenced`（pid 606，启动 20:04:11）。
  - `vmmap 1446` 与 `vmmap 606` 均显示映射：
    `/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2`
  - `vmmap 1446` 还显示 `AppleGVA` 与 `AppleGVAHEVCEncoder` 已映射，说明 VT/GVA 用户态编码路径确实用到了 VA2。
- 结论：**本 boot `AMDRadeonVADriver2` 已被加载到 VT/GVA 用户态进程**；“日志 0 行”是度量方式问题，不是未加载证据。
- 同一 boot 内可只读验证 VA2 加载的替代办法（按可靠度）：
  1. `ps -axo pid,comm | grep -E 'VTDecoderXPCService|VTEncoderXPCService|avconferenced'`，然后 `vmmap <pid> | grep AMDRadeonVADriver2`（本会话已用，直接有效）。
  2. `/usr/bin/log show --last boot --style compact --predicate 'process == "VTEncoderXPCService"'`（能看到 GVA/AppleGVAHEVCEncoder 日志，但不会出现 VADriver 名字）。
  3. 不要用：`kmutil showloaded`（只列 kext）、`ioreg`（无 BNDL 节点）、`pluginkit`（仅 app extension）、`lsof`（shared cache 镜像不算打开文件）。
  4. 注意：用 zsh 的 `log` 内建/函数会报错或被吞掉，必须用 `/usr/bin/log`（本会话已踩到，以免误判为 0 行）。

### 3.4 下一步建议（按风险从低到高）

**A. 只读验证解码是否真的工作（最先做）**

- 内容：写一个独立 userspace 探针（例如 `tools/vtdecode.m`，不改 kernel），用真实 H.264/H.265 码流创建 `VTDecompressionSession`（hardware-required）并投递 sample，观察：
  1. session 创建是否返回 0；
  2. 解码回调是否产出帧、帧尺寸/像素格式正确，最好与软件解码或参考校验和对比；
  3. 同时保留 `-rbgpuvcnstat`：看 VCN 寄存器是否离开全 1（`ctl_gbaddr=0x242` 作阳性对照），并看 `vcnst_verdict`。
- 是否需要新代码/重启：
  - 新探针工具需要写代码（仅 `tools/`，不改 kext/源码路径）；可在当前 boot 直接跑，**不需要重启**。
  - `-rbgpuvcnstat` 目前未武装（本 boot `vcnst_on=0`）；要观测 VCN 上电需要用户加该 boot-arg 并重启一次。
- 判据：`VTDecompressionSessionCreate` 成功 + 有帧输出 = 解码真实工作；若 session 成功但无帧，记录错误码和 VCN 采样；若 session 失败，记录 `-12903` 以外的错误含义。先把“能力 YES”与“解码成功”分开，不要用 YES 当解码通过的证据。

**B. 2cc stub opt-in 关闭（`-rbgpuvcn2ccreal`，p2a §7.2 设计，尚未实现）**

- 内容：新默认关闭 token，仅在 `-rbgpuvcnfw` 且非 stock 时让 `hooked_vcn2enc_alloc_2cc` 调 `orig_vcn2enc_alloc_2cc(ch)` 并发布 `vcn2cc_*` 诊断；默认保持 stub=true。
- 是否需要新代码/重启：**需要**（插件/kern_start 改动 + 构建 + 用户安装 + boot-arg + 重启）；本任务未实现。
- 判据：硬件要求 encode session 的错误从 `-12903` 变为 0（或至少错误路径变化）；`vcn2cc_*` 显示真实返回；显示/解码不回退、无 panic；失败可移除 token 重启恢复。
- 风险：中高。不要在 decode 尚未验证时混入；默认必须关闭；不要和 `-rbgpuvahw` 的 decode 结论混在一个 boot 里。

**C. 其他低成本只读项**

1. 同 boot 继续用 `/usr/bin/log show --info --debug` 抓 `VTEncoderXPCService` 的 `AVFQTXENC_CreateInstance` 前后日志，确认 VA/VCN context 在哪一步失败（无需重启/新代码）。
2. 若 A 的 decode session 也失败且 VCN 仍全 1，则按 `vcn-p2a` §7.1 进入 VCN 上电/context 的只读观测（`CreateVcnContext`/`initHardware`），在拿到证据前不写 VCN 控制寄存器。
3. 属性广告的副作用监控：`vahw` 武装时应用会从软件回退转向尝试硬件解码/编码；目前硬件会话失败，默认必须保持关闭，实验后按需回滚 `-rbgpuvahw`。

## 4. 构建与静态验证（本会话只读复核）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --short HEAD` / `git branch --show-current` | `a1d3ed2` / `wujie14-680m`；工作区只有既有用户文件，无源码改动 |
| `vahw` 实时值 | `ioreg -rc RembrandtGPUPeer` | 与用户读数一致：`vahw_on=1`、`refusal=0`、`tries=1`、`was_*=0`、`set=63`、readback `3/3/3/3`、caps `2/2` |
| accelerator 属性 | `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l` | 六个视频属性都在，`IOPersonalityPublisher=com.rembrandtgpu.plugin` |
| `vtcaps` | `./build/out/vtcaps` | 与用户读数逐项一致（decode H.264/HEVC YES；encode `-12903/-12903/-12908/-12908`；LIST 3 hardware / 18 encoders） |
| 错误码定义 | `VTErrors.h`（SDK 26.5） | `-12903=kVTInvalidSessionErr`、`-12908=kVTCouldNotFindVideoEncoderErr`、`-12915=kVTVideoEncoderNotAvailableNowErr` |
| VT XPC 日志 | `/usr/bin/log show --last 5m --predicate 'process == "VTEncoderXPCService" ...'` | `AVFQTXENC_CreateInstance fails with error -12915, unsupported usage 0`；`AVDCreateGPUAccelerators: Error loading GPU renderer`；`Encoder failed for all vendors` |
| VA2 加载 | `vmmap 1446`、`vmmap 606` | 两个进程均映射 `AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2` |
| VADriver 日志 | `/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS[c] "AMDRadeonVADriver"'` | 仅 2 行，均为查询进程自身；不能作为未加载证据 |
| 显示回归 | `ioreg -l -w0 -c RBAMDFramebuffer` | `RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`（与用户读数一致） |
| 硬件访问 | 无寄存器/mailbox 读写 | 仅只读命令与 `vtcaps` 的 session 创建/失效（不编码） |

## 5. 实机/用户验证

- 用户已安装新插件（UUID `5194557F-0692-3D13-823F-5A37D0421063`，`kmutil showloaded` 与 p2c 构建 UUID 一致），boot-args：`... -rbgpuvcnfw -rbgpuvahw`。本会话在同一 boot 只读复核了上述读数。
- **已证**：属性发布成功（六个键、`vahw_set=0x3f`、回读全匹配）；`VTIsHardwareDecodeSupported` H.264/HEVC YES；硬件 encoder 3 个被列出；`AMDRadeonVADriver2` 在 `VTEncoderXPCService`/`avconferenced` 中映射；显示路径无回归。
- **未验证（不得声称）**：
  1. 真实 H.264/HEVC 解码 session 能否创建并输出正确帧（`VTDecompressionSession` 尚未测）。
  2. 真实编码 session（当前 `-12903`，GVA 内层 `-12915`）。
  3. VCN 引擎上电/context/ring：本 boot 没有 `-rbgpuvcnstat`，`vcnst_on=0`；历史读数仍全 1（p1/p2a）。
  4. LIST 的 3 个硬件 encoder 中哪些来自哪个 provider、是否真正可用（当前只确认列表与 session 失败并存）。

## 6. 风险与遗留

- 未闭合 1：属性广告已生效，但解码尚未实测；应用可能从软件回退转向失败路径，`-rbgpuvahw` 只应在实验 boot 开启，默认保持关闭。
- 未闭合 2：encode 的 `-12903` 与 `-rbgpuhevc` 时代一致（当时 HEVC 也这样）；2cc stub 仍是未验证嫌疑，不是已证瓶颈。
- 未闭合 3：VCN 上电/寄存器离开全 1 未观测；需要在下一 boot 武装 `-rbgpuvcnstat` 并触发真实解码。
- 回滚路径：`sudo tools/efi.sh bootarg remove -rbgpuvahw`（需要的话同时移除 `-rbgpuvcnfw`）后重启；默认（未设 token）行为不变。
- 需要总指挥决定：是否批准 A（只读解码探针 + 下一次 boot 的 `-rbgpuvcnstat` 采样）；B 仅在 A 得到解码结论后再考虑实现。

## 7. 子代理结论

- `vahw_*` 数值表明 `-rbgpuvahw` 发布的六个官方 Navi21 视频属性全部成功（`vahw_set=63=0x3f`，回读 3/2，`was_*=0`），与 live `ioreg` 一致；`set` 是位图而非计数。
- `vtcaps` 已变为 H.264/HEVC decode YES 并列出 3 个硬件 encoder（对照 p2b 的 0 个）；但硬件要求 encode session 仍 `-12903`（`kVTInvalidSessionErr`，非“encoder 不存在”；内层 GVA 日志为 `-12915`），与 `-rbgpuhevc` 时代的 HEVC 表现一致，不能当作编码可用证据。
- 日志 0 行不能证明 VA 未加载；同 boot `vmmap` 已在 `VTEncoderXPCService`/`avconferenced` 中看到 `AMDRadeonVADriver2` 映射，VA2 实际已加载。
- 本 boot **构成“Apple 栈视频属性/能力已接通”的验收证据**（属性发布、H.264/HEVC 能力位、VA2 加载均成立）；**不构成**实际解码、实际编码或 VCN 上电的证据。下一步按风险先做 A（只读真实解码 + `-rbgpuvcnstat`），B（2cc opt-in 真实分配）待解码结论后再做。
- 子代理签名/日期：vcn-p2d，2026-12-31
