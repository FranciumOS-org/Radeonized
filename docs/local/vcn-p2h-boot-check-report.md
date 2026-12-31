# VCN Phase 2h 检查报告：force 旁路生效，失败推进到 VA2 `AVD_CreateAVDAccelerator` 返回 5（vcn-p2h）

> 分支 `wujie14-680m`，HEAD `bb148fd1a8a50fda2bacbf1dafa3580f274e1374`（`git rev-parse HEAD` 确认）；工作区另有用户文件 `tools/modeset.m`（已修改）、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入。
> 本任务为**只读分析**：未改源码/测试/Makefile，未 sudo，未安装/卸载 kext，未改 boot-args，未重启，未 push，未改 main；未运行 `vtdec`；未读 NootedRed/NootRX。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2h` 条目；本报告与 `docs/local` 不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2h（`gvaForceAMDAVCDecode`/`gvaForceAMDHEVCDecode` 强行旁路实验后的只读 boot 日志/静态检查）
- 基线提交：`bb148fd1a8a50fda2bacbf1dafa3580f274e1374`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-p2f-boot-check-report.md`、`docs/local/vcn-p2g-avd-list-report.md`、`docs/local/vcn-p2g-acceptance.md`、`docs/local/vcn-p2e-report.md`；`docs/JOURNAL.md` 的 `vcn-p2g` 条目。
- 回答的问题：本 boot 最近一次 `vtdec`（约 22:06）是否出现 force/AVD/VA2/VCN 日志；HEVC err 1→7 与 H.264 仍 -12913 说明什么；force 是否真正生效；VA2 是否进入；下一步按风险排序。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2h-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p2h` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile；未改 boot-args；未安装/卸载 kext；未 sudo；未重启；未 push；未运行 `vtdec`；未做任何 GPU/PSP/VCN 寄存器或 mailbox 写；未读 NootedRed/NootRX。

## 3. 结论（基于本 boot 日志与静态）

### 3.1 本 boot 的 `vtdec` 时间窗与关键日志

本 boot：`kern.boottime` = 2026-12-31 20:41:36 CST；用户本次 `vtdec` 在 **22:06:36-22:06:37**：

- `vtdec[18756]`；`VTDecoderXPCService[18758]`（XPC 服务为新进程，不是此前 20:42 的 pid 1383）。
- `defaults read com.apple.AppleGVA` 现在报 `Domain com.apple.AppleGVA does not exist`（用户已删键）；但**日志证明了 force 在当时被读到并执行**。

关键行（`/usr/bin/log show --last boot --style compact --info --debug`）：

```text
22:06:36.724 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA info: Playback Usage, resolution constrains: 64x64
22:06:36.727 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA info: AVDGetGPUAccelerators, force AMD for flow_id 2
22:06:36.729 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA error: AVD_api.Create failed err=5
22:06:36.729 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA info: AVDGetGPUAccelerators, force AMD for flow_id 2
22:06:36.729 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA error: Flow_QT0::physicalAcceleratorDispose, m_physical_accel_created == false
22:06:36.729 E  VTDecoderXPCService[18758:15e52] [com.apple.coremedia:] <<<< GVAVideoDecoder >>>> signalled err=-12900 at <>:1128
22:06:36.729 E  vtdec[18756:15e33] [com.apple.coremedia:] <<<< VTVideoDecoderSelection >>>> signalled err=-12906 at <>:4702
22:06:36.729 E  vtdec[18756:15e33] [com.apple.coremedia:] <<<< VT-DS >>>> signalled err=-12913 at <>:2627
22:06:36.888 Df vtdec[18756:15e35] (AppleGVA) GVA error: AVDCreateGPUAccelerator: Error loading GPU renderer
22:06:37.187 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA info: AVDGetGPUAccelerators, force AMD for flow_id 14
22:06:37.187 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA error: AVD_api.Create failed err=5
22:06:37.189 Df VTDecoderXPCService[18758:15e52] (AppleGVA) GVA info: AVDGetGPUAccelerators, force AMD for flow_id 14
22:06:37.189 Df VTDecoderXPCService[18758:15e52] (AppleGVA) [HEVC] GVA ERROR: Error creating the physical accelerator
22:06:37.189 Df VTDecoderXPCService[18758:15e52] (AppleGVA) [HEVC] GVA info: Successfully disposed the main virtual accelerator
22:06:37.189 Df VTDecoderXPCService[18758:15e52] (AppleGVA) [HEVC] GVA info: Successfully destroyed the API interface
22:06:37.189 E  vtdec[18756:15e33] [com.apple.coremedia:] <<<< VTVideoDecoderSelection >>>> signalled err=-12906 at <>:4702
22:06:37.189 E  vtdec[18756:15e33] [com.apple.coremedia:] <<<< VT-DS >>>> signalled err=7 at <>:2627
```

判读：

1. **force 生效**：`force AMD for flow_id 2`（H.264 decode）与 `force AMD for flow_id 14`（HEVC decode）都出现。
2. **旧的 board-id 门错误从 decoder XPC 路径消失**：本时间窗内 `VTDecoderXPCService` 不再打印 `AVDCreateGPUAccelerators: Error loading GPU renderer`；该串此前是 20:42/21:37 的失败点。
3. **仍有一条 `AVDCreateGPUAccelerator: Error loading GPU renderer` 于 `vtdec[18756:15e35]`（22:06:36.888）**：这是 `vtdec` 进程内的单数入口/另一条路径（非 `VTDecoderXPCService` 的 flow 2/14 解码路径）。本次编码为软件编码，不能把它当作 force 对解码无效。
4. **没有进入 VA2/VCN 的深层路径**：本 boot 日志中没有 `AVD_CreateAVDAccelerator`/`CreateVcnContext`/`Vcn2`/`VAIOConnect` 文本行（并非被谓词滤掉；全 boot 关键字符串搜索为 0 条非 `log` 自身 argv 的匹配）。`AVD_api.Create failed err=5` 就是 AppleGVA 对 VA2 导出函数 `AVD_CreateAVDAccelerator` 的间接调用返回 5。
5. **VCN 未动**：`vcnst_samples` 从用户观察的 2551 增到 3244，`status/power/vcpucntl/mastint/softrst/addrconfig/b0_*` 仍为 `4294967295`，`vcnst_verdict=1`、`vcnst_on=1`、`vcnst_refusal=0`、`vcnst_wait=0`。与“还未到 VCN 上下文创建”一致。

### 3.2 err 1 → 7 与 H.264 仍 -12913 的语义

- 查 `MacOSX26.5.sdk/System/Library/Frameworks/VideoToolbox.framework/Headers/VTErrors.h`：
  - `-12913 = kVTVideoDecoderNotAvailableNowErr`（`VTErrors.h:42`）
  - `-12906 = kVTCouldNotFindVideoDecoderErr`（`:35`）
  - `-12900 = kVTPropertyNotSupportedErr`（`:29`）
  - **没有 +1 或 +7**；`VTErrors.h` 中这些都是负值。`vtdec` 打印的 HEVC `7`（以及此前 `1`）是 `VTDecompressionSessionCreate` 返回的原始正数 OSStatus，不是 `VTErrors.h` 的 decoder 错误码。
- H.264 路径：force 确实走了（flow_id 2 行存在）；内层 GVA 从旧日志的 `AVDCreateGPUAccelerators: Error loading GPU renderer` + `GVAVideoDecoder err=-12900` 变为 `AVD_api.Create failed err=5` + `GVAVideoDecoder err=-12900`；外层 `VT-DS` 仍是 `-12913`，因为 VT 把 decoder 创建失败统一映射为 `kVTVideoDecoderNotAvailableNowErr`。**这不表示 force 对 H.264 没生效。**
- HEVC 路径：旧日志为 `force 未走` → `Error creating the virtual accelerator`；本次为 `force AMD for flow_id 14` → `AVD_api.Create failed err=5` → `[HEVC] GVA ERROR: Error creating the physical accelerator` → `VT-DS err=7`。即 force 把 HEVC 从 board-id 门推进到了物理 accelerator 创建阶段，`err 1 → 7` 是 GVA/VT 在该新失败点返回的原始状态码，不是新的 VCN 错误。
- 结论：**两个 codec 现在都死在同一个 VA2 `AVD_api.Create` 返回 5 上**；`err` 数字差异只是外层 VT 对失败的映射不同。

### 3.3 force 的持久性、CFPreferences 与 VA2 映射

- 用户运行后已删除两个 defaults 键；当前 `defaults read com.apple.AppleGVA` 确实不存在。**但本 boot 已发生的日志是 force 生效的直接证据**：
  - `VTDecoderXPCService[18758]` 在 22:06:36.701 打印 `Loading Preferences From User CFPrefsD`；
  - 0.026 s 后打印 `force AMD for flow_id 2`；
  - HEVC 时再次打印 `force AMD for flow_id 14`。
  - 进程是新起的 XPC 服务（pid 18758），**不需要 `killall`/重启**，每次 `vtdec` 都会重新读 CFPreferences。
- 目前进程已退出，无法 `vmmap`；但 `AVD_api.Create failed err=5` 这一行只能来自 AppleGVA 调用了已 `dlsym` 的节点回调（`AVDLoadAllGPUAccelerators` 写入 node+0x438 的 `AVD_CreateAVDAccelerator`）。因此 **VA2 bundle 在这条路径上被 dlopen/dlsym 且函数指针非空并被实际调用**（进程退出后不能再补 `vmmap`，这是日志+静态证据而非进程证据）。
- 静态确认：AppleGVA 的错误串 `GVA error: AVD_api.Create failed err=%d` = `0x7ffa0c6993de`（本机 macOS 26.7.4 重新推导，AppleGVA `__TEXT` = `0x7ffa0c5c9000`），运行时在 `0x7ffa0c5ec91a`（单数入口）和 `0x7ffa0c5ed21e`（复数入口）引用；调用点分别是 `0x7ffa0c5ec90e` / `0x7ffa0c5ed1cd` 的 `callq *0x438(%r12/%r14)`。`err=5` 即该间接调用的 EAX 返回值。

### 3.4 VA2 返回 5 的静态定位与根因修正

VA2 镜像（dyld shared cache）：`/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2`，`__TEXT` 基址 `0x7ffb10b00000`（缓存实读）。`AVD_CreateAVDAccelerator` 位于 `0x7ffb10b009e0`（dyld_info 导出）：

- 参数 `rsi == 0` 或 `rdx == 0` 直接返回 `5`（`0x7ffb10b009f5-0xa09`）；
- 常见失败路径（如 `AvdCapability::initDriverCapability` 返回非 0）走清理后返回 `r12d = 5`（`0x7ffb10b00c76-0xca8` → `0xb43`）；成功路径在 `0x7ffb10b00d73` 置 `r12d = 0`。
- `VAAcceleratorInfo::identify`（`0x7ffb10b00d98`）默认返回 `0xb`（11，未知设备），只对若干设备 ID 范围返回 0..10；`0x7ffb10b00bf2` 之前检查 `identify` 返回 11/12 即走失败清理返回 5。其支持的 ID 区间来自 `m_hwInfo+4` 的比较（`0x67c0..`、`0x699f` 附近、`0x7310..`、`0x73a0..`、`0x9910..` 等），**不包含 Rembrandt 的 `0x1681`**。
- `AvdCapability::initDriverCapability`（`0x7ffb10b010c4`）先调用 `VAAcceleratorInfo::getExtraIdInfo`（`0x7ffb10b01694`）；若返回 bit0 为 0，则返回 `0xa`（10）→ 上层转为 `5`。

因此 `err=5` 是 VA2 的**通用 accelerator 创建失败**，不是某条 VCN 寄存器路径的错误；最可能的直接位置是 device-id/能力表识别失败（Rembrandt 设备未被这个 VA2 表识别），但需下一步静态/运行证据确认具体分支。**根因判断需要修正**：

- p2g 的 board-id 门确实是 force 之前的直接阻塞，force 已成功绕过；
- 现在的新失败点是 **VA2 的 `AVD_CreateAVDAccelerator` 返回 5**，发生在 `VAIOConnect`/`AvdCapability` 初始化阶段，仍早于 `CreateVcnContext` 和 VCN 上电；
- 因此“只要绕过 board-id 就能到 VCN”的前提已被证伪：还需要 VA2 接受/初始化这个设备，或替换/补齐 VA2 设备支持。

## 4. 证据汇总（只读命令/结果）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/基线 | `git rev-parse HEAD`; `git branch --show-current` | `bb148fd1...` / `wujie14-680m` |
| boot 时间/当前时间 | `sysctl -n kern.boottime`; `date` | 2026-12-31 20:41:36 CST；检查时 22:08-22:10 CST |
| 本 boot 解码时间窗 | `/usr/bin/log show --last boot --style compact --info --debug --predicate 'process == "VTDecoderXPCService" OR process == "vtdec"'` | 22:06:36.72-37.19：`force AMD for flow_id 2/14` + `AVD_api.Create failed err=5`；H.264 -12913；HEVC 7 |
| 是否仍有旧 GVA 错误 | 同上/全 boot 搜索 `AVDCreateGPUAccelerators` | 20:42/21:33/21:37 有；本次 22:06 decoder XPC 无；`vtdec[18756]` 22:06:36.888 有一行单数入口旧错 |
| force 执行证据 | 日志行 | `force AMD for flow_id 2`（22:06:36.727）、`force AMD for flow_id 14`（22:06:37.187） |
| 当前偏好 | `defaults read com.apple.AppleGVA` | `Domain com.apple.AppleGVA does not exist`（已回滚） |
| VCN 状态 | `ioreg -rc RembrandtGPUPeer` | `vcnst_samples=3244`、`vcnst_verdict=1`、状态/power/addrconfig 全 `4294967295`、`ctl_gbaddr=578`、`base=32256`；`vahw_on=1`、`vahw_set=63` |
| VA2/AVD 日志 | 全 boot 搜索 `AVD_CreateAVDAccelerator`/`CreateVcnContext`/`Vcn2`/`VAIOConnect` | 无非 `log` 自身 argv 命中 |
| VTErrors | `MacOSX26.5.sdk/.../VTErrors.h` | `-12913=kVTVideoDecoderNotAvailableNowErr`、`-12906=kVTCouldNotFindVideoDecoderErr`、`-12900=kVTPropertyNotSupportedErr`；无 +1/+7 |
| AppleGVA 静态 | `dscbase.sh`/`ripxref.py`/`dscdis.sh` | `AVD_api.Create failed err=%d` `0x7ffa0c6993de`；引用点 `0x7ffa0c5ec91a`、`0x7ffa0c5ed21e`；调用 `*0x438` 位于 `0x7ffa0c5ec90e`、`0x7ffa0c5ed1cd` |
| VA2 静态 | `dyldcache.py`/`objdump`（缓存镜像） | `AVD_CreateAVDAccelerator` `0x7ffb10b009e0`；`identify` `0x7ffb10b00d98` 默认返回 11；`initDriverCapability` `0x7ffb10b010c4`；5 为通用失败返回 |
| 源码/硬件写 | 本次仅只读命令与本报告写入 | 无寄存器/mailbox 写；无源码/测试/Makefile 改动 |

## 5. 实机/用户验证

- 用户在本 boot 上执行了 force defaults + `./build/out/vtdec`，结果为 H.264 `-12913`、HEVC `7`、均 0 帧、SESSION_FAILED；VCN 全 1、`verdict=1`；之后删除 defaults 键。
- 本会话只读复核了该时间窗日志、当前 VCN 状态、当前 defaults、以及 AppleGVA/VA2 静态，**未重新运行 `vtdec`**。
- **已证**：
  1. force 对该次运行确实生效（flow_id 2/14 两次日志）；
  2. decoder 路径的 board-id 门错误已被绕过，失败进入 AppleGVA 的 AVD API 创建调用；
  3. VA2 的 `AVD_CreateAVDAccelerator` 被调用并返回 5；
  4. VA2 失败早于 VCN，VCN 寄存器仍未变化。
- **未验证（不得声称）**：
  1. VA2 返回 5 的精确内部子分支（是 `identify` 的 device-id 拒绝，还是 `initDriverCapability` 的其它失败）——静态候选已列出，需下一阶段确认；
  2. VA2 在 `VTDecoderXPCService` 存活期间的 `vmmap`（进程已退出）；
  3. Rembrandt 是否在 Apple 的这个 VA2 二进制中完全不受支持（需要确认 `identify` 的输入确实是 0x1681 或 `getExtraIdInfo` 的失败返回值）。

## 6. 下一步建议（按风险）

1. **零风险、只读（最先做）**：静态确认 VA2 `err=5` 的具体分支。
   - 确认 AppleGVA 传给 `AVD_CreateAVDAccelerator` 的 device id 来源（`IOAccelDeviceGetConfig` / registry 属性）与 `VAAcceleratorInfo::identify` 的比较值，判断 Rembrandt `0x1681` 是否必然返回 `0xb`；若是，检查 `AvdCapability::initDriverCapability`/`getExtraIdInfo` 的失败返回（`0xa`）路径。
   - 可读 `AMDRadeonVADriver2` 导出的 `VAAcceleratorInfo`/`AvdCapability` 符号与常量表，不需启动/写硬件。
2. **低风险用户实验（只在需要时）**：再次保留 force 键后用 `log stream --level debug` 抓完整窗口 + 在 `VTDecoderXPCService` 存活期间 `vmmap <pid>`，确认 VA2 映射；理论上无必要，因为 `AVD_api.Create` 已被调用，但可作为进程级控制。无需 `killall`（新 XPC 进程会读新 prefs）。
3. **不改属性、不重试 board-id 补丁**：`IOGVA*` 属性已齐，p2g 的 board-id 门已被 force 绕过；继续补属性/改 SMBIOS 不会解决 VA2 返回 5。
4. **需要新代码/批准（若只读确认 VA2 不支持 Rembrandt）**：
   - 方向 A（用户态）：在 decoder XPC 进程侧对 VA2 的 `VAAcceleratorInfo::identify`/能力表做定点 hook/补丁（或替换 VA2 bundle 的等价实现），让 `0x1681` 映射到支持的 VCN 家族；
   - 方向 B：寻找/实现另一个支持 Rembrandt 的 VA 后端；或在 VA2 初始化前注入正确的 device-family 配置（需先有静态/硬件证据，不能凭猜测写值）。
   - 这类改动需要新的 opt-in boot、单独验证和回滚，不在本阶段实施。
5. **H.264 软件编码路径的 `AVDCreateGPUAccelerator: Error loading GPU renderer`（vtdec 进程内）**：它不是本次硬件解码失败的阻塞点（flow 2/14 decoder 已经走到 VA2），暂不处理。

## 7. 子代理结论

- **force 实验改变了根因判断**：p2g 的 board-id 门已被 `force AMD for flow_id 2/14` 成功绕过；失败点推进到 AppleGVA 的 `AVD_api.Create`，其返回值 `err=5` 来自 VA2 `AVD_CreateAVDAccelerator`（`0x7ffb10b009e0`，通用失败返回）。
- `AVDCreateGPUAccelerators: Error loading GPU renderer` 在本次 decoder XPC 路径不再出现（仅 `vtdec` 进程内的单数入口仍有一行，属另一路径）；本 boot 未出现任何 `CreateVcnContext`/`Vcn2`/VCN 日志，`vcnst_*` 仍全 1/verdict=1，说明 VA2 初始化失败早于 VCN。
- HEVC `err 1→7` 不是 `VTErrors.h` 中的错误码；它是 VT-DS 在新失败点的原始 OSStatus。H.264 仍 `-12913` 是 VT 对同一类 decoder 创建失败的外层映射，不代表 force 未生效。两者内层都是 `AVD_api.Create failed err=5`。
- `defaults` 键虽已删除，但本 boot 日志的 CFPreferences 读取与 `force AMD for flow_id` 证明了当时生效；新 XPC 进程无需 `killall`。
- 下一步最先做：只读确认 VA2 的 `identify`/`initDriverCapability` 对 Rembrandt（`0x1681`）的判定，定位 `err=5` 的具体子分支；若确为 VA2 不支持 Rembrandt，需新代码（VA2 用户态 hook/支持表补齐或替代 VA 后端）并经批准。
- 是否可进入下一阶段：可以先做零风险的 VA2 静态细化；真正的功能修复需要总指挥批准新的新代码阶段。
- 子代理签名/日期：vcn-p2h，2026-12-31
