# VCN Phase 2b 报告：VA 驱动匹配与 `VTIsHardwareDecodeSupported` 仍为 no 的原因（vcn-p2b）

> 分支 `wujie14-680m`，基线 HEAD `de6f894b9665ef3c9499b22a6a03726f95da7619`（`git rev-parse HEAD` 确认；工作区另有用户文件 `tools/modeset.m`、`.vscode/`、`__pycache__`，未纳入提交）。
> 本报告为**只读静态调查 + 只读系统注册表/缓存/日志查看**。未改 `src/`、`tools/`、`Makefile`；未 sudo、未安装/卸载 kext、未改 boot-args、未重启、未 push、未改 main；未读 NootedRed/NootRX；未做任何 GPU/PSP/VCN 寄存器读写。无新的用户实机读数（下文“当前会话只读查看”均为本机当前系统状态的只读查询，不是硬件寄存器读数）。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2b` 条目。本报告与 `build/` 产物不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2b（Apple VA / VideoToolbox 硬件解码接入条件只读调查）
- 基线提交：`de6f894b9665ef3c9499b22a6a03726f95da7619`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p0-acceptance.md`、`docs/local/vcn-p1-final-acceptance.md`、`docs/local/vcn-p2a-x6800-recheck-report.md`；`docs/JOURNAL.md` 的 `3gva` / `3gva-b` / `vcn-*` 条目。
- 回答的问题：Phase 1 已证 PSP 接受并加载注入的 VCN0 固件，但 `./build/out/vtcaps` 仍显示 H.264/HEVC 硬件解码 `no`、15 个 encoder 全部无硬件、硬件要求编码会话 `-12908`。本报告定位这个 `no` 的判定来源与优先级，并给出 opt-in 修正设计。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2b-va-driver-report.md` | 新建本报告（不提交） | 否（只读静态） |
| `docs/JOURNAL.md` | 追加 `vcn-p2b` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile、默认路径、2cc stub、`-rbgpuhevc`、显示路径；未改 boot-args；未提交用户文件与 `docs/local` 报告；未做硬件访问。

## 3. 调查结论

### 3.1 `AMDRadeonVADriver.bundle` / `AMDRadeonVADriver2.bundle` 的匹配方式

**结论：两者都不是 kext，没有任何 IOKit personality；不存在“按 PCI ID 覆盖 1002:1681”的匹配表，也不由 `kextutil -n` 加载。**

- 两个 bundle 的 `Contents/Info.plist` 都只有 26 行，顶层键只有 `CFBundleDevelopmentRegion`、`CFBundleExecutable`、`CFBundleGetInfoString`、`CFBundleIdentifier`、`CFBundleInfoDictionaryVersion`、`CFBundleName`、`CFBundlePackageType=BNDL`、`CFBundleShortVersionString`、`CFBundleSignature`、`CFBundleVersion`（`/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/Info.plist:1-26`，VA1 同构）。无 `IOKitPersonalities`、无 `IOClass`、无 `IOPCIMatch`、无 `IONameMatch`（统计 `plutil -p` 中这四项均为 0 次）。
- 包类型是 `BNDL`（`AMDRadeonVADriver2.bundle/Contents/Info.plist:18` 附近为 `CFBundlePackageType`，`plutil -p` 显示 `BNDL`），不是 `KEXT`；`Contents/Info.plist` 没有匹配字段，因此不能用 `kextutil -n`、也不能用 `ioreg -c` 找它们的匹配关系。
- 真正的设备->VA 绑定在加速器 kext 的 IOKit personality 里：`AMDRadeonX6000.kext` 五套 Navi 家族 personality 都声明 `IODVDBundleName = AMDRadeonVADriver2`，例如 Navi21 块 `/System/Library/Extensions/AMDRadeonX6000.kext/Contents/Info.plist:346-426`：
  - `IOClass = AMDRadeonX6000_AMDNavi21GraphicsAccelerator`（`:358-359`）
  - `IODVDBundleName = AMDRadeonVADriver2`（`:360-361`）
  - `IOGVACodec = AMDVCN2`（`:362-363`）
  - `IOGVAHEVCDecode = 1`（`:371-372`）及 `IOGVAHEVCDecodeCapabilities`（`:373-399`）
  - `IOGVAHEVCEncode = 1`（`:400-401`）及 `IOGVAHEVCEncodeCapabilities`（`:402-420`）
  - 官方 `IOPCIMatch = 0x73A21002 0x73AB1002 0x73BF1002 0x73A31002`（`:425-426`）——**官方 Navi21 表不含 `0x1681`**。
- `AMDRadeonVADriver.bundle` 与 `AMDRadeonVADriver2.bundle` 的 `Info.plist` 只有名称/ID 的差异，版本同为 `7.1.8 24649`；两包本身不区分 GPU 家族。`AMDRadeonX4000/X5000/X6000` 的 Info.plist 都引用 VA2 作为 `IODVDBundleName`；`AMDRadeonX4000.kext` 的库列表还列了 `AMDRadeonVADriver.bundle`（`/System/Library/Extensions/AMDRadeonX4000.kext/Contents/Info.plist:28`）但它的 `IODVDBundleName` 仍是 VA2（`:41-42`）。所以“哪个 GPU 家族用 VA2”由各加速器 personality 决定，不由 VA bundle 自身决定。
- 这两个 bundle 的 `Contents/MacOS` 目录在磁盘上为空（`ls -la` 可见），但并非缺失：dyld shared cache map 明确列出镜像
  - `/System/Library/Extensions/AMDRadeonVADriver.bundle/Contents/MacOS/AMDRadeonVADriver`（`/System/Volumes/Preboot/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64h.map:8763`）
  - `/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2`（同文件 `:8769`）
  也就是说本机 x86_64h 共享缓存里存在这两个 VA 驱动镜像；不能把“磁盘 MacOS 为空”当作“二进制缺失/无法加载”的证据。

### 3.2 它们如何被加载/匹配；为什么现在没有选中

- **当前 0x1681 加速器不是由 Apple 官方 Navi21 personality 实例化的，而是由 Radeonized 插件注入的 personality 实例化的。** `src/plugin/Info.plist:159-178` 的 `RembrandtGPU Accelerator (0x1681)` 指定：
  - `IOClass = AMDRadeonX6000_AMDNavi21GraphicsAccelerator`（`:163-164`）
  - `IOPCIMatch = 0x16811002 0x164d1002`（`:167-168`）
  - `IOPropertyMatch = { LoadAccelerator=true, RBGPULoad=true }`（`:169-175`）
  - 这个 personality **没有** `IODVDBundleName`、没有 `IOGVACodec`、没有 `IOGVAHEVC*`、没有 `IOAVD*` 任何键。
- 当前会话只读 `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l` 的实测显示 live 节点：
  - `IOClass = AMDRadeonX6000_AMDNavi21GraphicsAccelerator`
  - `IOPCIMatch = 0x16811002 0x164d1002`
  - `IOPersonalityPublisher = com.rembrandtgpu.plugin`
  - `IOPropertyMatch = {"LoadAccelerator"=Yes,"RBGPULoad"=Yes}`
  - 该节点的全部属性中 **0 条** `IODVDBundleName`、`IOGVACodec`、`IOGVAHEVCDecode`、`IOGVAHEVCEncode`、`IOAVD*`（`ioreg -rc ... | grep` 逐项为空；与 3gva 的 `JOURNAL.md:73571-73649` 一致）。
- 因此，VA 驱动不是被 IOAccelerator 直接加载的：加速器的 `IODVDBundleName` 是 Apple 提供的“用户态 VA 驱动 bundle 名称”声明；插件 personality 选择的是与官方 Navi21 相同的 IOClass，但丢掉了官方 personality 的这组视频属性。没有 `IODVDBundleName`，GVA/VideoToolbox 没有理由按名称去实例化 `AMDRadeonVADriver2`；当前日志中也没有该 bundle 的加载记录（`/usr/bin/log show --last 1h --predicate 'eventMessage CONTAINS[c] "AMDRadeonVADriver"'` 只返回查询进程自身，无系统加载日志）。
- `pluginkit` 仅用于应用扩展（app extensions），这两个 `BNDL` 不是应用扩展，因此 `pluginkit` 不适用，也不能作为加载证据。

### 3.3 `VTIsHardwareDecodeSupported` 的能力来源

**能力注册在 VideoToolbox 的解码器插件层，不在 VA 驱动 bundle 本身；VA 驱动是更下层的硬件访问实现。对于 HEVC，注册组件是 `AppleGVAHEVCDecoder.bundle`；它要求加速器节点发布 `IOGVAHEVCDecode`。**

- HEVC 硬件解码插件 `/System/Library/Video/Plug-Ins/AppleGVAHEVCDecoder.bundle/Contents/Info.plist`：
  - `CMClassID = com.apple.videotoolbox.videodecoder`（`:32-33`）
  - `CMClassImplementationName = HEVC HW Decoder`（`:36-37`）
  - `CMDependencies.IORegistryRequiredKey = IOGVAHEVCDecode`（`:42-45`）
  - `VTCodecType = hvc1`（`:58-59`）
  - `VTIORegistryCapabilitiesKey = IOGVAHEVCDecodeCapabilities`（`:60-61`）
  - `VTIsHardwareAccelerated = true`（`:62-63`）
- HEVC 硬件编码插件 `/System/Library/Video/Plug-Ins/AppleGVAHEVCEncoder.bundle/Contents/Info.plist` 同样要求 `IOGVAHEVCEncode`（`:42-43`），`hvc1`（`:56-57`），`VTIsHardwareAccelerated=true`（`:60`）。
- 官方 Navi21 加速器 personality 正是在 plist 里发布这些键（`AMDRadeonX6000.kext/Contents/Info.plist:360-420`），且 `configureDevice` 还会在 `MM_EnableHEVCDecode/Encode` 两个布尔属性都存在时再次发布 HEVC 键（3gva，`JOURNAL.md:73610-73670`；符号 `__ZN37AMDRadeonX6000_AMDGraphicsAccelerator15configureDeviceEP11IOPCIDevice` 在 `build/re/AMDRadeonX6000` 的 `nm` 地址 `0xbdc3e56`，对应 3gva 的 `0xbdc4163` 门/`0xbdc4249` skip 分支）。
- H.264 硬件解码在 `/System/Library/Video/Plug-Ins/` 中没有与 `AppleGVAHEVCDecoder.bundle` 对等的 GVA AVC 插件：
  - 唯一的硬件 AVD 解码器 `/System/Library/Video/Plug-Ins/AppleVideoDecoder.bundle/Contents/Info.plist` 的 AVC 项要求 `IOAVDHEVCDecodeCapabilities`（`:86-87`，`VTCodecType` 含 `avc1` `:100-102`，`VTIsHardwareAccelerated=true` `:110`）；而提供 `IOAVD*` 的 `/System/Library/Extensions/AppleAVD.kext/Contents/Info.plist` 只匹配 `IOProviderClass = AppleARMIODevice`（`:67-68`）和 Apple ARM AVD 节点（`:53-56`），本机 x86 AMD 不加载，ioreg 中也无 `IOAVD*` 键。
  - `AppleH264SW.bundle` 是软件 H.264 编解码器（`VTEncoderName = Apple H.264 (SW)`，`VTRating=200`，没有 `VTIsHardwareAccelerated`/`IORegistryRequiredKey`；`AppleH264SW.bundle/Contents/Info.plist:51-53,85-92`）。
  - 因而 H.264 的硬件解码在这台 Intel+AMD 机器上不能靠 AVD（Apple Silicon 路径）；它依赖 GVA 主干根据加速器的 `IOGVACodec`/`IODVDBundleName` 选择 VCN2 + VA 驱动。官方 Navi21 的 `IOGVACodec=AMDVCN2`（`AMDRadeonX6000.kext/Contents/Info.plist:362-363`）与 `IODVDBundleName=AMDRadeonVADriver2`（`:360-361`）目前都不在 live 节点上。

### 3.4 为什么现在 `vtcaps` 仍是 no：按证据排序

1. **最高：加速器节点缺少视频能力属性（直接原因）。** 当前 live 节点没有 `IOGVAHEVCDecode`、`IOGVAHEVCEncode`、`IOGVACodec`、`IODVDBundleName` 及对应 capability 字典；而 VT 的 `AppleGVAHEVCDecoder` 明确要求 `IOGVAHEVCDecode`（`Info.plist:44-45`），`AppleGVAHEVCEncoder` 要求 `IOGVAHEVCEncode`（`:42-43`）。这是 Radeonized 注入的 personality（`src/plugin/Info.plist:159-178`）与 Apple 官方 Navi21 personality（`AMDRadeonX6000.kext/Contents/Info.plist:360-420`）之间的差异；不是 VCN 固件加载失败的结果。已有实测也支持“属性是开关”：`-rbgpuhevc` 只补两个 `MM_Enable*`，`VTIsHardwareDecodeSupported` 的 HEVC 就从 NO 变 YES（`JOURNAL.md:74824`），但仍无 VCN 硬件编码（`-12903`）。
2. **第二：VA 驱动没有被选中，因此没有 VA->VCN 的用户态通道。** `AMDRadeonVADriver2` 没有 IOKit match（`Info.plist` 无 IOKitPersonalities）；它按加速器的 `IODVDBundleName` 被 GVA/VT 在需要时实例化。live 节点没有该键，且日志无加载记录。官方 Navi21 正是用 `IODVDBundleName=AMDRadeonVADriver2` 指定它（`AMDRadeonX6000.kext/Contents/Info.plist:360-361`）。即使 VCN 固件已由 PSP 接收，缺少 VA 驱动也不会出现任何 `AMDVCN*` 用户态上下文。
3. **第三（H.264 特有）：H.264 没有可用的硬件解码插件入口，GVA 的 VCN2/VA 配置又缺失。** AVD 只适用于 Apple Silicon（`AppleAVD.kext` 的 `AppleARMIODevice` 匹配），GVA 插件列表里只有 HEVC/VPX 的独立解码器；H.264 需要 GVA 主干通过 `IOGVACodec=AMDVCN2` + `AMDRadeonVADriver2` 工作。官方 Navi21 的两个键都缺失。3gva-b 已证 `configureDevice` 中的 H.264 **编码**分支在 Navi21 上因 `accel+0x1eb4 == 5` 不可达（`JOURNAL.md:73701-73740`），但这是编码分支，不是本项 H.264 解码为 no 的全部原因；解码侧还缺少上述 GVA 属性/VA 驱动。
4. **第四（后续障碍，不是当前 no 的原因）：VCN 引擎仍未上电/初始化。** Phase 1 只证明 PSP 接受并完成 VCN0 固件加载（`pspstat_loaded=1/status=0/entry_ok=1/entry_size=574800`，`vcn-p1-final-acceptance.md`），VCN 寄存器块此前仍全 1；引擎上电发生在 queue/context 初始化路径（`vcn-p2a` §7）。VT 的“是否有硬件解码器”查询发生在创建 session 之前，当前在属性门就已经返回 no，所以固件加载不是这个 no 的反例；修好属性后，VCN 上电/会话创建才会成为下一道验证。

### 3.5 opt-in 补丁可行性设计（只设计，不改代码）

**先纠正“补丁对象”：0x1681 的 PCI 匹配已经存在**（`src/plugin/Info.plist:159-178` 的 `IOPCIMatch 0x16811002 0x164d1002`），问题不是“把 0x1681 加进匹配表”，而是让由这个 personality 创建的 accelerator 节点带有官方 Navi21 的视频属性。选项如下：

#### 方案 A（推荐，最小风险）：新 opt-in token + 在 `configureDevice` 后发布官方视频属性

- Token 建议：`-rbgpuvahw`，默认关闭，且仅当 `-rbgpuvcnfw` 已武装（避免在无固件时暴露不可用能力）、非 stock（`rbgpu_stock()`）时工作；移除 token 重启即回滚。
- 现有位置：`src/plugin/RembrandtGPUPeer.cpp:1617-1655` 的 `-rbgpuhevc` 已在 `IOPCIDevice` 上设置 `MM_EnableHEVCDecode/Encode`，由 Apple 自己的 `configureDevice` 发布 HEVC 属性。新 token 可复用同一处 peer 逻辑，但还需作用于 accelerator IOService 本身。
- 具体目标（关键符号/地址，基于 `build/re/AMDRadeonX6000`，UUID `B2AB1641-ED43-300D-82EC-4C412643CD9F`，与运行主 kext 相同）：
  - `__ZN37AMDRadeonX6000_AMDGraphicsAccelerator15configureDeviceEP11IOPCIDevice` @ `0xbdc3e56`（`nm -m` 实测；3gva 的 `0xbdc4163` 是其内部 HEVC 门）。
  - 可在该函数返回后，对 `this`（accelerator service）发布 `IODVDBundleName`（string `AMDRadeonVADriver2`）和 `IOGVACodec`（string `AMDVCN2`）；如需与官方一致，再补齐 `IOGVAHEVCDecode=1`、`IOGVAHEVCDecodeCapabilities`、`IOGVAHEVCEncode=1`、`IOGVAHEVCEncodeCapabilities`（内容直接对齐 `AMDRadeonX6000.kext/Contents/Info.plist:360-420`）。`setProperty` 对字典走 `OSDictionary::withDictionary` 复制后再设置，遵守 RULES 42（不要写借用的注册表对象）。
  - 需要新增一条 Lilu 路由（按符号名）或由现有 `RembrandtGPUPeer` 在加速器创建后通过属性设置；只读实验前先记录 `was` 与 `set` 回读，区分“属性原本存在”和“本次写入”。
- 为什么不用改 Apple 的匹配判断：`configureDevice` 是属性消费者；`IODVDBundleName`/`IOGVACodec`/capability 字典不在代码里生成（官方是 plist 数据）。改匹配表不如把官方 personality 的视频键补到插件 personality/accelerator 上。

#### 方案 B：新增带视频键的独立 IOKit personality（只设计）

- 在 `src/plugin/Info.plist` 保留现有无视频键 personality，再增加一个同 IOClass、`IOPCIMatch=0x16811002 0x164d1002`、`IOPropertyMatch` 额外要求 peer 新发布的 `LoadVideoAccelerator=true` 的 personality，并把官方 Navi21 的视频键（`IODVDBundleName`/`IOGVACodec`/`IOGVAHEVC*`）放进该 personality；peer 只在 `-rbgpuvahw` 时发布 `LoadVideoAccelerator`。
- 风险：同 provider 同 IOClass 两个 personality 必须保证只有一个实例、且视频 personality 的 probe score 足够高；还要确认 `LoadAccelerator` 与 `LoadVideoAccelerator` 的发布时间顺序。调试成本高于方案 A。

#### 关键风险（两方案共同）

- 发布能力只是“广告”，不是“可用”（3gva 的警告）：若 VCN 尚未初始化或 VA 驱动/固件路径有任何失败，应用会从软件回退转去尝试硬件解码/编码并失败。因此默认必须关闭；先验证 `-rbgpuvcnfw` 同一 boot 内 `pspstat_loaded=1`，再验证真实 session。
- `IODVDBundleName` 在 live 节点上缺失是当前 VA 未被选中的直接可观测缺口，但尚未在本任务中实测“补属性后 AMDRadeonVADriver2 是否加载/VA client 是否出现”；需要用户实机 boot 验证。
- 不要同时打开 `-rbgpuhevc`、`-rbgpuvahw` 与 2cc 真实分配；先只测 decode 能力与 VA/启动日志，避免把编码 allocation 失败混进 decode 结论。
- 回滚：移除 boot-arg 并重启；若触发 panic/黑屏则由现有 sentinel 恢复（不依赖本报告的任何新硬件写）。

### 3.6 下一项低风险/只读实验（建议）

1. **先做静态再实机**：若总指挥批准实现方案 A，首个 boot 只开 `-rbgpuvahw -rbgpuvcnfw -rbgpupspstat`（或加上 `-rbgpuhevc` 以便 HEVC 对照），不做任何 VCN 写。boot 后读：
   - `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l` 确认 `IODVDBundleName`、`IOGVACodec`、`IOGVAHEVCDecode/Capabilities` 出现；
   - `build/out/vtcaps`：看 H.264 是否首次变 YES、HEVC 是否 YES；
   - `ioreg -l`/`log show` 确认 `AMDRadeonVADriver2` 是否被 GVA 加载（VA 驱动镜像在 dyld cache 中存在，排除“二进制缺失”）。
2. **如果属性出现但 H.264 仍 no**：下一步只读反汇编/符号追踪 `VideoToolbox` 的硬件解码查询和 `AppleGVA` 的 `IOGVACodec` 消费者，确认 H.264 是否还需要另一个 IORegistry key；不要先写 VCN 寄存器。
3. **如果 H.264 变 YES 但 session 仍失败**：此时才回到 Phase 2/3 的只读 VCN 状态采样（`-rbgpuvcnstat`）和 `AMDAccelShared::CreateVcnContext`/`AMDVCN3HWEngine::initHardware` 调用诊断；这就是 `vcn-p2a` §7.1 的下一步，而不是本报告的匹配问题。
4. **编码不要混入**：`-rbgpuhevc` 历史上只把 HEVC decode 变 YES，HEVC 硬件编码仍 `-12903`（`JOURNAL.md:74824`）；没有硬件编码成功证据前不要把 `VTCopyVideoEncoderList` 的列表数量当作通过。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/HEAD | `git rev-parse --show-toplevel/--abbrev-ref HEAD/HEAD` | `wujie14-680m` / `de6f894b9665ef3c9499b22a6a03726f95da7619` |
| VA bundle plist | `plutil -p` + XML 行号 | 两包 26 行，`BNDL`，无 IOKitPersonalities/IOClass/IOPCIMatch/IONameMatch |
| VA bundle 二进制 | `ls Contents/MacOS`；cache map 8763/8769 | 磁盘 MacOS 为空；dyld shared cache 中有两个 VA 镜像路径 |
| 加速器官方 personality | `AMDRadeonX6000.kext/Contents/Info.plist:346-426` | 含 VA2/IOGVACodec/IOGVAHEVC 键；官方 0x1681 不匹配 |
| 插件 personality | `src/plugin/Info.plist:159-178` | 匹配 0x1681 的 Navi21 accelerator；缺全部视频键 |
| live accelerator 属性 | `ioreg -rc AMDRadeonX6000_AMDNavi21GraphicsAccelerator -l`（当前会话只读） | 有 `IOPCIMatch=0x16811002 0x164d1002`、无任何 IODVD/IOGVA/IOAVD 键 |
| VT 解码插件依赖 | `AppleGVAHEVCDecoder.bundle/Contents/Info.plist:44-63` | `IORegistryRequiredKey=IOGVAHEVCDecode`，`VTIsHardwareAccelerated=true` |
| H.264 插件 | `AppleVideoDecoder.bundle/Contents/Info.plist:86-110`；`AppleH264SW.bundle/Contents/Info.plist` | AVD 需 IOAVD（AppleAVD 只匹配 AppleARMIODevice）；AVC SW 是软件 |
| 符号地址 | `nm -m build/re/AMDRadeonX6000 \| grep configureDevice` | `0xbdc3e56`（configureDevice）；`0xbdc6fea`（setDeviceType） |
| hosttest/break-it | 无源码改动 | 未运行；沿用基线（不声称本任务运行过） |
| 硬件访问 | 无 GPUVCN/PSP 寄存器读写 | 仅只读系统查询 |

## 5. 实机/用户验证

- 本任务**无新的用户实机读数**；`vtcaps` 的“H.264/HEVC 均 no、15 encoder 0 硬件、编码 -12908”沿用任务给定的 2026-12-31 boot 观测与 `docs/local/vcn-p1-final-acceptance.md`、`vcn-p2a` 的历史记录。
- 已有证据（`JOURNAL.md:74824`）：`-rbgpuhevc` 同 boot 内 `IOGVAHEVCDecode/Encode="1"`，`VTIsHardwareDecodeSupported` HEVC YES，H.264/VP9/AV1 NO；2 个硬件 HEVC encoder 被列出但硬件要求 session `-12903`。该史实与本次结论一致：缺少的是加速器属性发布，不是 VCN 固件加载本身。
- Phase 1 已证：`pspstat_loaded=1`、`pspstat_status=0`、`pspstat_entry_ok=1`、`pspstat_entry_size=574800`（`vcn-p1-final-acceptance.md`）；VCN 寄存器块仍全 1（`vcn-p2a` §5），不构成本次“VT no”的反证。

## 6. 风险与遗留

- 未闭合 1：未实现 opt-in 属性补丁，因此“补上 `IODVDBundleName`/`IOGVACodec`/GVA 字典后 H.264 是否变 YES、VA2 是否加载”尚未实测。
- 未闭合 2：`AMDRadeonVADriver2` 在 dyld cache 中存在，但其用户态客户端是否会在属性发布后正确打开 VCN context 未验证。
- 未闭合 3：缺少 VCN 引擎上电/会话证据；在能力门修好后，仍需 `vcn-p2a` §7.1 的只读采样或诊断。
- 未闭合 4：H.264 硬件解码在 Intel AMD 上的准确 GVA key 组合（只确认官方 Navi21 plist 的组合，未做代码级消费者验证）。
- 回滚路径：若未来实现 opt-in token，移除该 boot-arg 并重启即可回到当前默认行为；本报告未修改任何默认路径或 boot-args。
- 需要总指挥决定：是否批准方案 A（小步 opt-in 属性发布实验，需用户一次装/重启）以及是否把该实验与 `-rbgpuhevc` 分开记录。

## 7. 子代理结论

- 已完成只读调查：VA 驱动 bundle 不是 IOKit 匹配对象；`AMDRadeonVADriver2` 由加速器 personality 的 `IODVDBundleName` 声明，而本机 0x1681 的加速器由 Radeonized 插件 personality 创建且缺少官方 Navi21 的全部视频属性。
- 当前 `VTIsHardwareDecodeSupported` 全 no 的最高优先级原因是：live Navi21 accelerator 节点缺少 `IOGVAHEVCDecode`/`IOGVAHEVCEncode`/`IOGVACodec`/`IODVDBundleName`（HEVC 由 `AppleGVAHEVCDecoder` 显式要求该 IORegistry key；H.264 则无 GVA AVC 插件且依赖 `IOGVACodec`+VA 驱动）；VA 未被选中是同一缺口的第二层；VCN 固件已由 PSP 加载但引擎未上电是后继阶段问题。
- 是否可进入下一阶段：静态调查完成；建议先批准**默认关闭的 opt-in 属性发布实验**（`-rbgpuvahw` 方向），再观察 `vtcaps` 与 VA 加载，之后才回到 VCN 上电/会话实验。本任务未改代码或硬件。
- 子代理签名/日期：vcn-p2b，2026-12-31
