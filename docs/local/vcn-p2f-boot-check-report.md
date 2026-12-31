# VCN Phase 2f 检查报告：属性已发布、能力 YES，硬件解码 session 仍失败（vcn-p2f）

> 分支 `wujie14-680m`，HEAD `60d5215886a4d2b4687bbb848f98cf7ffab160b4`（`git rev-parse HEAD` 确认）；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入。
> 本任务为**只读分析**：未改源码/测试/Makefile，未 sudo、未安装/卸载 kext、未改 boot-args、未重启、未 push、未改 main；未读 NootedRed/NootRX。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2f` 条目；本报告与 `docs/local` 不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2f（`-rbgpuvcnfw -rbgpuvahw -rbgpuvcnstat` boot 上，属性已发布、`vtcaps` H.264/HEVC decode YES，但硬件要求 `VTDecompressionSession` 失败的只读检查）
- 基线提交：`60d5215`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p2c-report.md`、`docs/local/vcn-p2d-acceptance.md`、`docs/local/vcn-p2d-boot-check-report.md`、`docs/local/vcn-p2e-report.md`、`docs/local/vcn-p2e-acceptance.md`；`docs/JOURNAL.md` 的 `vcn-p2c/p2d/p2e` 条目。
- 回答的问题：`-12913`/HEVC `1` 的语义与失败层；VA/AppleGVA 的 VCN 调用链在哪一层被打断；VA 驱动是否有 `IOGVACodec=AMDVCN2` 分支；还缺哪些官方 Navi21 属性；下一步按风险的排序。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2f-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p2f` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile；未改 boot-args；未安装/卸载 kext；未 sudo；未重启；未 push；未做任何 GPU/PSP/VCN 寄存器或 mailbox 写；未运行 `vtdec`（沿用用户在本 boot 已有的运行记录与系统日志）。

## 3. 调查结论（基于证据）

### 3.1 错误码语义与真正的失败层：AppleGVA 的 `AVDCreateGPUAccelerators` 失败，早于 VA/VCN

**错误码：**

| 观测 | 定义 | 说明 |
|---|---|---|
| H.264 `-12913` | `kVTVideoDecoderNotAvailableNowErr`（`VTErrors.h:42`） | `VTDecompressionSessionCreate` 返回的对外错误；内部 GVA 回调已先报 `-12900` |
| H.264 内层 `-12900` | `kVTPropertyNotSupportedErr`（`VTErrors.h:29`） | `20:42:57.687 E VTDecoderXPCService[1383] ... GVAVideoDecoder >>>> signalled err=-12900 at <>:1128` |
| HEVC `1` | **不是** `VTErrors.h` 里的文档化 decoder 错误码；`vtdec` 打印的是 `VTDecompressionSessionCreate` 的原始 `OSStatus`（`tools/vtdec.m:290-293`） | 同一次调用在 GVA 内部先失败于 `[HEVC] GVA ERROR: Error creating the virtual accelerator`；与 H.264 同一上游原因，不应把 `1` 当作“HEVC decoder 不存在”的独立结论 |

**本 boot 日志（`/usr/bin/log show --last boot --info --debug`，2026-12-31 20:42，`vtdec` 运行时的原始行）：**

```text
20:42:57.685 Df VTDecoderXPCService[1383:2ace] (AppleGVA) GVA info: Playback Usage, resolution constrains: 64x64
20:42:57.687 Df VTDecoderXPCService[1383:2ace] (AppleGVA) GVA error: AVDCreateGPUAccelerators: Error loading GPU renderer
20:42:57.687 E  VTDecoderXPCService[1383:2ace] [com.apple.coremedia:] <<<< GVAVideoDecoder >>>> signalled err=-12900 at <>:1128
20:42:57.808 Df vtdec[1381:2ab0] (AppleGVA) GVA error: AVDCreateGPUAccelerator: Error loading GPU renderer
20:42:58.095 Df VTDecoderXPCService[1383:2ace] (AppleGVA) GVA error: AVDCreateGPUAccelerators: Error loading GPU renderer
20:42:58.097 Df VTDecoderXPCService[1383:2ace] (AppleGVA) [HEVC] GVA ERROR: Error creating the virtual accelerator
```

- 该错误不限于解码进程：`avconferenced[585]`（20:42:12）与 `mediaanalysisd[670]`（20:43:08/12/13）也报同样的 `AVDCreateGPUAccelerator(s): Error loading GPU renderer`，是系统级 GVA 加速器加载失败。
- 全 boot 日志中**没有** `LoadAllGPUAccelerators` / `AVDLoadAllAccelerators` / `IOService IOGVACodec` 的成功或失败行；日志捕获的谓词覆盖了 `GVA`/`AVD`，因此不是被关键字过滤掉。

**静态定位（本机 macOS 26.7.2 的 dyld shared cache，`tools/re/dscbase.sh /System/Library/PrivateFrameworks/AppleGVA.framework/Versions/A/AppleGVA` 得 unslid `__TEXT` = `0x7ffa0c5c9000`）：**

- 字符串 `"GVA error: AVDCreateGPUAccelerators: Error loading GPU renderer"` 在 AppleGVA 内 `0x7ffa0c699407`；其 `lea` 引用在 `0x7ffa0c5ed332`。
- 所在函数 `0x7ffa0c5ed01c` 先调用 `0x7ffa0c5ecbac` 取得 AVD 设备/插件列表（`0x7ffa0c5ed065`）；`0x7ffa0c5ed07b` 比较列表 begin/end，为空即跳到 `0x7ffa0c5ed32d` 打印该错误并把返回码置 `0xa`（`0x7ffa0c5ed345` 跳转、`0x7ffa0c5ed374` 返回）。
- 单数入口 `0x7ffa0c5ec7a6` 走 `0x7ffa0c5ec956` → `0x7ffa0c5ecbac`，在 `0x7ffa0c5ec7e3-0x7ffa0c5ec7e6` 判空，空则 `0x7ffa0c5ec87a` 打印 `"GVA error: AVDCreateGPUAccelerator: Error loading GPU renderer"` 并返回 `0xa`。
- 即：**失败发生在 AppleGVA 的 AVD GPU accelerator 发现/列表查询阶段**；还没有走到 VA 驱动的 `AVDCreateGPUAccelerator`/VA 设备创建，更早于 VCN 上下文。

**与 VCN 寄存器一致：** 本 boot `vcnst_*` 仍全 `4294967295`（`status/power/vcpucntl/mastint/softrst/addrconfig/b0_*`），`vcnst_verdict=1`、`vcnst_samples=92`（较用户初始 43 已增长，说明采样器在跑，VCN 未被触发）；`ctl_gbaddr=0x242`、`base=32256`、`on=1`、`refusal=0`。这与此前结论一致：VCN 上电/上下文路径没有执行。

### 3.2 VA 驱动 / AppleGVA 的 VCN 调用链在哪里被打断

- 预期链：GVA `AVDCreateGPUAccelerators` 成功（从 `IODVDBundleName` 找到并加载 VA bundle、建立 AVD GPU accelerator）→ VA 驱动创建 VA 设备 → `CreateVcnContext`（`AMDAccelShared` 0xbde2090）→ `startQueue` → `initHardware`/`engine_initialize`。**本 boot 在第 1 步就失败**，后面的 `CreateVcnContext`/`startQueue`/`initHardware` 不应被触发；VCN 全 1 是这一上游失败的结果，不是独立故障。
- `vmmap 585`（当前 `avconferenced`，本 boot 仍在运行）实测映射了：
  - `/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2`
  - `AppleGVA`、`AppleGVAHEVCDecoder`、`VideoToolbox`
  所以 **VA2 二进制存在且可被加载**，不是“VA2 缺失/加载不了”。`VTDecoderXPCService` 在失败后立即退出（本会话检查时已不存在），无法在其存活时做 `vmmap`。
- `AMDRadeonVADriver2` 镜像内确有 VCN 相关类/字符串：`Vcn2DecCommand`、`Vcn2Encoder`、`Vcn2EncCommand`、`Vcn2EncAvcCommand`、`Vcn2EncHevcCommand`、`AVDVcn2AvcEncDataProcessor`、`AvdVcn2AvcHeaderEncode`、`9VcnEngine`、`VCNPowerManagement`、`vcn0 engI`、`vcn1 engH`、`ATIAVDVADriver` 等；VA2 侧有 VCN 实现，但本 boot 还没到调用它们。
- `ioreg -r -c IOAccelerator` 能匹配到 `AMDRadeonX6000_AMDNavi21GraphicsAccelerator` 节点（2 行匹配），节点对 IOKit 可见；所以不是“加速器节点不在注册表”。

### 3.3 官方 Navi21 personality 对照：还缺哪些 `IOGVA*` 键

官方 `/System/Library/Extensions/AMDRadeonX6000.kext/Contents/Info.plist` 的 `AMDNavi21GraphicsAccelerator` personality（p2c 报告 §3.1 已引 `:346-426`）里，GVA 相关键只有：

| 官方键 | 本 boot live 节点 | 说明 |
|---|---|---|
| `IODVDBundleName = AMDRadeonVADriver2` | 有（回读 3） | 必需；GVA 用它加载 VA2 |
| `IOGVACodec = AMDVCN2` | 有（回读 3） | 官方值一致 |
| `IOGVAHEVCDecode = "1"` | 有 | `AppleGVAHEVCDecoder.bundle` 的 `IORegistryRequiredKey` |
| `IOGVAHEVCDecodeCapabilities` | 有（caps=2） | 官方值一致 |
| `IOGVAHEVCEncode = "1"` | 有 | 编码侧 |
| `IOGVAHEVCEncodeCapabilities` | 有（caps=2） | 编码侧 |
| `IOGVAH264EncodeCapabilities` | **缺**（p2c 按设计未复制） | 仅编码 capability；H.264 解码不依赖它 |

- `IOGVADeviceNodeName`、`IOGVACaps`、`IOGVAEngine`：**官方 Navi21 personality 里根本没有这些键**（`PlistBuddy Print` 后 grep 计数 0）；`build/re/AMDRadeonX6000` 二进制字符串里同样 0 次。因此它们不是当前缺口，不要凭猜测新增。
- live 节点相对官方 personality 还缺的键是 `SWIP_properties`（`EnableSwVCNFWLoading=0`、`EnableVCNFWLog=0`、`EnableGDDR6MemoryTraining=0`、`EnableSwVCNUnifiedQueue=false`）以及 `GPUTaskSingleChannel`、`GPUDCCDisplayable` 等通用/平台键；这些不是视频能力键。`IOVARendererID` live 为 `16908292`（`0x1020004`），官方为 `16908288`（`0x1020000`），两者都在 AppleGVA 该函数接受的 `0x1020000/0x1020002/0x1020004` 集合内（disassembly `0x7ffa0c5ec8c0` 起的 bitmask 0x15）。
- 结论：**就属性层而言，解码需要的官方 Navi21 GVA 键已齐**；`vahw_set=63`、六个键回读匹配、HEVC 插件必需键存在。当前失败不是这些键缺失的直接证据，而是 GVA 在已有这些键的节点上仍然拿不到 AVD GPU accelerator 列表。

### 3.4 2cc stub 与当前解码障碍的关系

- `src/plugin/kern_start.cpp:5772-5780` 的 2cc stub 只 hook `AMDVCN2EncChannel::allocateMemoryResources`，无条件返回 true；**解码通道 `AMDVCN2DecChannel` 未被 stub**，也未被本 boot 的失败路径触发。2cc 不是当前解码失败的障碍；只保留为后续编码阶段的未验证嫌疑（且需 opt-in 真实分配才可验证）。

### 3.5 下一步（按风险从低到高）

**(a) 只读日志/静态深挖（最先做；无需重启、无新代码、无硬件写）**

1. 针对 `AVDCreateGPUAccelerators: Error loading GPU renderer` 反查：谁填充 `0x7ffa43422140` 的 AVD 设备列表，以及 `AVDLoadAllGPUAccelerators` 的调用条件；确认是否因为枚举 `IOAccelerator` 时过滤掉了插件节点（例如某个期望的 `IOClass`/属性组合），或该函数根本没有被调用。当前静态已知：列表查询 `0x7ffa0c5ecbac` 返回空 → 直接导致错误。
2. 在下一次运行 `vtdec` 时同时用 `/usr/bin/log stream --level debug --predicate 'process == "VTDecoderXPCService" OR process == "vtdec"'` 抓完整窗口，并在 `VTDecoderXPCService` 存活期做 `vmmap <pid> | grep -E 'AMDRadeonVADriver2|AppleGVA'`；本会话已证 `avconferenced` 映射了 VA2，尚未直接观测解码进程。
3. 检查 `IORegistry` 上是否存在 `IOAccelerator` 家族服务枚举差异（`ioreg -r -c IOAccelerator` 已能匹配到本节点），以及 AppleGVA 读取 `IODVDBundleName` 后究竟在哪个环节返回空列表。无硬件写，不改插件。

**(b) 静态做 VA2/GVA 失败路径分析（只读，低风险）**

- 继续沿 `AVDLoadAllGPUAccelerators`/`AVDCreateGPUAccelerators` 的调用图，定位“列表为空”的输入条件；这决定 (a) 的结论是否指向属性/节点，还是 GVA 的 machine/board gate。注意将 `0x7ffa0c5ed...` 这些 macOS 26 地址标注为按本机 cache 重新推导（规则 41）。

**(c) 2cc stub（不是当前解码障碍，暂不做）**

- 2cc 只影响 `AMDVCN2EncChannel`；解码先通之后再由总指挥决定是否做 `-rbgpuvcn2ccreal` opt-in 真实分配。

**(d) `IOGVA*` 不完整假设（当前证据不支持，不先补）**

- 官方 Navi21 没有 `IOGVADeviceNodeName`/`IOGVACaps`/`IOGVAEngine`；本节点已有全部解码相关官方键。唯一缺的 `IOGVAH264EncodeCapabilities` 是编码 capability，`SWIP_properties` 是固件加载开关，均不解释 `AVDCreateGPUAccelerators` 的列表为空。若未来静态证明需要补键，应新开 opt-in 任务、默认关闭、读回验证并单独一次 boot 对照；不要在本任务写入。

## 4. 构建与静态验证（本会话只读复核）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse HEAD` / `git branch --show-current` | `60d5215...` / `wujie14-680m` |
| live `vahw`/`vcnst` | `ioreg -rc RembrandtGPUPeer` | `vahw_on=1`、`refusal=0`、`set=63`、caps `2/2`；`vcnst_samples=92`、`verdict=1`、`status/power/vcpucntl/mastint/softrst/addrconfig/b0_* = 4294967295`、`ctl_gbaddr=578`、`base=32256` |
| 本 boot 解码日志 | `/usr/bin/log show --last boot --style compact --info --debug --predicate '...GVA/AVD/VTDecoder/VCN...'` | 20:42:57–58 `AVDCreateGPUAccelerators: Error loading GPU renderer`；`GVAVideoDecoder signalled err=-12900`；HEVC `Error creating the virtual accelerator`；无 `LoadAllGPUAccelerators` 行 |
| 错误码定义 | `VTErrors.h`（SDK 26.5） | `-12900=kVTPropertyNotSupportedErr`（:29）、`-12903=kVTInvalidSessionErr`（:32）、`-12906=kVTCouldNotFindVideoDecoderErr`（:35）、`-12913=kVTVideoDecoderNotAvailableNowErr`（:42） |
| GVA 静态定位 | `dscbase.sh`/`dsc.py macho`/`objdump` | 错误串 `0x7ffa0c699407` → xref `0x7ffa0c5ed332`；列表空判定 `0x7ffa0c5ed07b`；返回码 `0xa`；单数入口 `0x7ffa0c5ec7a6`→`0x7ffa0c5ec87a` |
| VA2 加载 | `vmmap 585`（`avconferenced`） | 映射 `AMDRadeonVADriver2`、`AppleGVA`、`AppleGVAHEVCDecoder`、`VideoToolbox` |
| VA2 能力字符串 | 缓存镜像 `strings` 等价扫描 | `Vcn2*`/`Vcn3*`、`VCNPowerManagement`、`ATIAVDVADriver` 等 VCN 类存在 |
| 官方 personality | `PlistBuddy Print :IOKitPersonalities:AMDNavi21GraphicsAccelerator` | 六个视频键 + `IOGVAH264EncodeCapabilities`；`IOGVADeviceNodeName/IOGVACaps/IOGVAEngine` 计数 0 |
| live 节点 | `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -w0` | 六个已发布键在；`IOGVACodec=AMDVCN2`、`IODVDBundleName=AMDRadeonVADriver2`；无 `IOGVADeviceNodeName/IOGVACaps/IOGVAEngine` |
| 2cc | `src/plugin/kern_start.cpp:5772-5780` | 只 stub `AMDVCN2EncChannel::allocateMemoryResources`；解码通道未 stub |
| 源码/硬件写 | 本会话仅只读命令与工具源码无改动 | 未改源码/测试/Makefile；无寄存器/mailbox 写；未 sudo |

## 5. 实机/用户验证

- 用户已在 boot `-rbgpuvcnfw -rbgpuvahw -rbgpuvcnstat` 中运行 `vtdec`：H.264 decode session err `-12913`、HEVC err `1`、均 0 帧、`SESSION_FAILED`；插件 UUID `5194557F-0692-3D13-823F-5A37D0421063`。本会话在同一 boot 只读复核了 `vahw`/`vcnst` 值与上述日志。
- **已证**：属性发布成功且解码能力 YES；GVA 报 `AVDCreateGPUAccelerators` 找不到 GPU renderer；VA2 可在用户态被映射；VCN 寄存器未离开全 1。
- **未验证（不得声称）**：
  1. `AVDCreateGPUAccelerators` 列表为空的具体输入条件（是节点过滤、GVA machine gate，还是 VA2 的 AVD 插件入口未被接受）。
  2. 真实解码帧输出、`CreateVcnContext`/`startQueue`/`initHardware` 是否在某些配置下被执行、VCN 是否可被上电。
  3. HEVC 原始 `1` 在 GVA 内的精确来源码（只知其对应日志与同一失败）。
  4. 2cc 真实分配对编码的影响（未实现、未测试）。

## 6. 风险与遗留

- 未闭合 1：GVA `AVDCreateGPUAccelerators` 的“GPU renderer”列表为空 → 需继续 (a)/(b) 只读定位；不要把根因写成“缺 `IOGVA*` 键”。
- 未闭合 2：本 boot 没有真实解码输出；VCN 全 1 符合“失败发生在 VCN 之前”，不是 VCN 硬件初始化失败的新证据。
- 未闭合 3：`IOGVADeviceNodeName`/`IOGVACaps`/`IOGVAEngine` 在官方 Navi21 personality 中不存在；不要新增未经静态证明的键。
- 回滚路径：本任务无任何改动；`-rbgpuvahw` 仍为 opt-in 默认关闭，可按需移除 token 重启。
- 需要总指挥决定：是否批准 (a) 的定向只读日志深挖（不改代码、不重启），以及在得到 GVA 列表为空的输入条件前不进入任何属性/2cc 改动。

## 7. 子代理结论

- `-12913` 是 `kVTVideoDecoderNotAvailableNowErr`，内层 GVA 返回 `-12900`（`kVTPropertyNotSupportedErr`）；HEVC `1` 与 H.264 同源于 AppleGVA 的 accelerator 创建失败（日志 `Error creating the virtual accelerator`），不是独立的解码器缺失结论。
- 本 boot 失败点在 **AppleGVA `AVDCreateGPUAccelerators`**（`GVA error: ... Error loading GPU renderer`）：AVD 设备/列表查询返回空，发生在 VA 驱动的 VCN 上下文创建之前，因此 `CreateVcnContext`/`startQueue`/`initHardware` 未触发、VCN 全 1 与 `verdict=1` 一致。
- 官方 Navi21 personality 不含 `IOGVADeviceNodeName`/`IOGVACaps`/`IOGVAEngine`；live 节点已有全部解码所需官方 GVA 键，唯一缺的 `IOGVAH264EncodeCapabilities` 是编码能力。2cc 只影响编码通道，不是当前解码障碍。
- 下一步最先做：**(a) 只读日志/静态深挖 GVA AVD 列表为空的输入条件**（不改源码、不写寄存器、不重启）；(b) 视需要继续 VA2/GVA 失败路径静态分析；(c) 2cc 留待解码之后；(d) 不凭猜测补 `IOGVA*` 键。
- 是否可进入下一阶段：否；先在只读层面确定 GVA 列表为空的原因，再由总指挥决定是否设计任何 opt-in 改动。
- 子代理签名/日期：vcn-p2f，2026-12-31
