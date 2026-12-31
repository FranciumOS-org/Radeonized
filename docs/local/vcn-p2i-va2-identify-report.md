# vcn-p2i — VA2 `AVD_CreateAVDAccelerator` err=5 精确子分支静态报告

> 纯静态、只读分析。本报告不含任何新的实机读数；所有地址均按本机
> shared cache 重推（RULES 41）。

## 1. 任务与阶段

- 阶段：vcn-p2i（VA2 `AVD_CreateAVDAccelerator` err=5 精确子分支，设计不实现）
- 基线提交：`171d0f0073dab4ecbbfc89505ad90d3c3f16f224`（`171d0f0`）
- 分支：`wujie14-680m`
- 对应方案/背景：`docs/local/vcn-plan.md`、`docs/local/vcn-p2g-avd-list-report.md`、
  `docs/local/vcn-p2h-boot-check-report.md`、`docs/local/vcn-p2h-acceptance.md`
- 工具/镜像（本机重推）：
  - VA2 `AMDRadeonVADriver2` cache image base `0x7ffb10b00000`
    （`dscbase.sh` → `7ffb10b00000 b7800`）
  - AppleGVA `__TEXT` base `0x7ffa0c5c9000`
    （`dscbase.sh` → `7ffa0c5c9000 eac00`）
  - 分析用 slide 0x19040000（本 boot 由 dscbase/dscsym 实测；仅用于 atos 符号名）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| 无 | 纯静态只读；无源码/测试/Makefile/系统改动 | 否 |

- 明确未做：未改源码、未改系统 bundle/cache、未 sudo、未装/卸 kext、
  未改 boot-args、未重启、未跑 vtdec、未写硬件寄存器/邮箱。

## 3. 结论摘要（先说答案）

**err=5 的精确原因：VA2 的 `identify`（`0x7ffb10b00d98`）用
`IOConnectCallMethod(connect, 0x100, …)` 取回一个 0x118 字节结构体，读其
`+4` 处的 uint16 GPU device-id；ID 不在硬编码的 AMD PCI device-id 集合内即
返回 `0xb`（11）；调用方 `AVD_CreateAVDAccelerator` 在
`0x7ffb10b00b9a` 判断 `(ret-11) <= 1`（即 11/12）后走失败清理，`r12d` 仍为
初始值 5，`0x7ffb10b00b43` 返回 5。**

- supported id 集合（class 0..10）是 AMD PCI device-id（0x66a0–0x73ff 的
  子集），**0x1681（Rembrandt）不在其中** → `identify` 返回 11。
- 其余能返回 5 的路径（空参数、config 校验失败）在本机 AppleGVA 实际调用
  方式下被静态排除；`initDriverCapability` 失败**返回 1，不是 5**
  （修正 p2h 报告中的说法，见 §5）。
- 因此 `GVA error: AVD_api.Create failed err=5` 是 **`identify` 硬编码
  device-id 白名单拒绝 Rembrandt 0x1681**，不是 SWIP/属性/VCN 上电问题。
- 不是硬件/固件硬限制：是 Apple 用户态 VA2 的软件白名单。要过这一步必须
  改 VA2（或等效替换）的行为；继续的代价与收益见 §8。

## 4. `AVD_CreateAVDAccelerator` 反汇编证据

函数体 `0x7ffb10b009e0`–`0x7ffb10b00d97`（符号名为 p2h 起名；VA2 未导出该名）。
关键 import（stub 地址 → 目标符号，均由 `rdptr` + `atos` 解析）：

| stub | 目标 | 用途 |
|---|---|---|
| `0x7ffb10b874e8` | `IOAccelDeviceCreate` | 由 IOService id 创建 device |
| `0x7ffb10b874ee` | `IOAccelDeviceGetConfig` | 取 config（5 个输出） |
| `0x7ffb10b874f4` | `IOAccelDeviceRelease` | 失败清理 |
| `0x7ffb10b87530` | `IOAccelSharedCreate` | 创建 shared |
| `0x7ffb10b87542` | `IOAccelVideoContextCreate` | 创建 video context |
| `0x7ffb10b8754e` | `IOAccelVideoContextGetConnect` | 取 user client connect |
| `0x7ffb10b87578` | `IOConnectCallMethod` | identify 里 selector 0x100 |
| `0x7ffb10b8759c` | `IORegistryCreateIterator` | 成功路径 0xf58 用 |
| `0x7ffb10b87584` | `IOIteratorNext` | 同上 |
| `0x7ffb10b875a2` | `IORegistryEntryCreateCFProperty` | 同上（key = CFString `IOVARendererID`） |
| `0x7ffb10b8758a` | `IOObjectRelease` | 同上 |

参数：`rdi`=out(void**), `rsi`=config（AppleGVA 栈上 `-0x60(rbp)` /
`-0x1c8(rbp)`）, `rdx`=AVDInfo 输出结构（AppleGVA 0x128 字节栈 buffer）。
- config 布局（VA2 读取）：`+0` 索引 u32、`+8` 表指针（`&node->field_0x450`）、
  `+0x10` 位掩码 u32、`+0x18..0x27` 拷贝到 dev。
- dev/表逻辑 `0x7ffb10b00a69`–`0x7ffb10b00ace`：
  - `mask = *(u32*)(config+0x10)`；找 mask 的最低置位 `first`；
  - 要求 `index = *(u32*)(config+0)` 满足 `index <= first` 且该位为 1；
  - `IOAccelDeviceCreate(table[index])`，`table = *(u64*)(config+8)`；
  - 任一条不满足 → `0x7ffb10b00b18` 清理 → 返回 5。
- 真机 AppleGVA 调用点构造的 config（静态复核）：
  - 单路 `0x7ffa0c5ec7a6` 的 config（`rbp-0x60`）：node 由
    `bzero(node,0x468)`（AppleGVA `0x7ffa0c5edbb5` 调 `0x7ffa0c68eff4`
    → `_platform_bzero`）清零 ⇒ `node+0x44c == 0 != -1` ⇒
    `config+0 = 0`、`config+8 = &node+0x450`、`config+0x10 = 0xffffffff`；
  - 多路 `0x7ffa0c5ed1cd` 构造完全相同的三个值（`-0x1c8=0`、
    `-0x1c0=&node+0x450`、`-0x1b8=0xffffffff`、`-0x1b0..` 清零）；
  - `node+0x450` 来自 AppleGVA 的 IOService id 数组（`0x7ffa0c5edbd6`
    `movl 0x4(%r15,%r12,4),%r15d` → 存 `node+0x450`），非 0。
  - 所以 `index=0`、`first=0`、`table[0]!=0`，config 校验**通过**，
    一定到达 `IOAccelDeviceCreate`/`IOAccelVideoContextGetConnect`/`identify`。

### 4.1 全部返回 5 的路径（精确指令）

| # | 位置 | 条件 | 结果 |
|---|---|---|---|
| A | `0x7ffb10b009ff`–`0x7ffb10b00a15` | `rsi==0 || rdx==0`（`test rsi; je; test rdx; jne`） | `r12d=5` → `0x7ffb10b00b43` 返回 5 |
| B | `0x7ffb10b00ac3` / `0x7ffb10b00acc` → `0x7ffb10b00b18` | config index/mask/table 校验失败，或 `table[index]==0` | `r12d=5` → 5 |
| C | `0x7ffb10b00b9a`–`0x7ffb10b00ba0` → `0x7ffb10b00ba2` 清理 | `identify` 返回值 ∈ {11,12}（`addl $-0xb; cmpl $1; ja 0xbf2`，只有 11/12 落入 fallthrough 清理） | `r12d` 仍为 5 → `0x7ffb10b00b43` 返回 5 |
| D | `0x7ffb10b00c71` 调 `initDriverCapability`，`0x7ffb10b00c79` `testl` | 返回值非 0 → 清理 `0xc7d..0xca8` → `0x7ffb10b00b0e` → **`0x7ffb10b00b3d` `movl $1,%r12d`** | **返回 1，不是 5** |

- 非 5 失败：`IOAccelDeviceCreate/GetConfig/SharedCreate/VideoContextCreate`
  失败路径在 `0x7ffb10b00b3d` 置 `r12d=1`，返回 1。
- 在真机 AppleGVA 调用方式下 A、B 不成立；C 是否发生取决于 identify 读取的
  device-id（见 §5）；**D 即使发生也返回 1，不会产生实机日志的 err=5**。

## 5. `identify`（`0x7ffb10b00d98`）逐行逻辑

签名（p2h 命名）: `int identify(uint32_t connect, int flag)`，调用处
`0x7ffb10b00b7d`–`0x7ffb10b00b9f`：`edi = *(u32*)(dev+0x50)`（即
`IOAccelVideoContextGetConnect` 的返回值）、`esi = 1`，结果存 `dev+0x54`。

```
0x7ffb10b00d98  push rbp; ...; movl $0xb, %ebx           ; 默认 11
0x7ffb10b00dae  cmpl $0x1, %esi; jne 0x...de9             ; flag!=1 -> 11
0x7ffb10b00dd1  movl $0x100, %esi                         ; selector = 0x100
0x7ffb10b00dd6  xor edx,edx; xor ecx,ecx; xor r8d,r8d; xor r9d,r9d
0x7ffb10b00dbc  lea 0x7ffb439ab9c0, %rax -> [rsp+0x10]    ; outputStruct
0x7ffb10b00db3  lea -0x10(%rbp), %rax -> [rsp+0x18]       ; outputStructCnt (=0x118)
0x7ffb10b00de0  call IOConnectCallMethod(connect, 0x100, 0,0,0,0, 0,0, &0x7ffb439ab9c0, &0x118)
0x7ffb10b00de5  testl %eax,%eax; je 0x...df2              ; 调用失败 -> 返回 11
0x7ffb10b00df2  movzwl 0x7ffb439ab9c4, %eax               ; 取 outputStruct+4 的 u16 = device id
```

随后按 device-id 分派（位掩码/区间，全部硬编码），支持的 class 与 ID
集合（对 0..0xffff 模拟反汇编所得，class 不是导出 API）：

| class | ID 范围/掩码 |
|---|---|
| 0 | `0x67c0-0x67c2,0x67c4,0x67c7-0x67ca,0x67cc,0x67cf-0x67d0,0x67df` |
| 1 | `0x67e0-0x67e1,0x67e3,0x67e7-0x67e9,0x67eb,0x67ef,0x67ff` |
| 2 | `0x6860-0x6864,0x6867-0x686e,0x687f` |
| 3 | `0x69a0-0x69a3,0x69af` |
| 4 | `0x66a0-0x66a3,0x66a7,0x66af` |
| 5 | `0x7310,0x7312,0x7318-0x731b,0x731f` |
| 6 | `0x7360` |
| 7 | `0x7340-0x7341,0x7343,0x7347` |
| 8 | `0x73a0,0x73a2-0x73a3,0x73ab,0x73bf` |
| 9 | `0x73c0-0x73c1,0x73c3,0x73df` |
| 10 | `0x73e0-0x73e1,0x73e3,0x73ff` |

- 这些全部是 AMD PCI device-id（Polaris/Vega/Navi 系列）。
- **`0x1681` 不属于任何 class → 默认 `ebx=0xb` = 11。**
- **调用者转换**：`0x7ffb10b00b9a` `addl $-0xb,%eax` /
  `cmpl $0x1,%eax` / `ja 0x7ffb10b00bf2`；11/12 不跳转，落入
  `0x7ffb10b00ba2` 清理，最后 `0x7ffb10b00b43` 返回 `r12d=5`。
  **即 identify 的“不支持设备”默认值 11 被转换成了 err=5。**
- 本机 GPU PCI device-id 为 `0x1681`：`ioreg -rc IOPCIDevice` 显示
  `"device-id" = <81160000>`（little-endian 0x16810000）。
  若 selector 0x100 返回别的值（含 0/调用失败），identify 仍返回 11，
  结论不变；若它返回上述某个受支持 ID 才会越过该检查（本机 0x1681
  不在其中）。
- 静态旁证：`0x7ffb10b01068` 起的 `AvdCapability` 构造与
  `0x7ffb10b01694` `getExtraIdInfo` 都把 identify 返回的 class 或
  `0x7ffb439ab9c0` 全局 GPU 信息结构作为输入，说明该值决定后续
  GPU 家族信息/引擎能力表。

### 5.1 p2h 结论的一处修正

`initDriverCapability`（`0x7ffb10b010c4`）失败时，返回到
`AVD_CreateAVDAccelerator` 后走 `0xc7d` 清理并汇入 `0xb0e`；
`0x7ffb10b00b3d` 会执行 `movl $0x1, %r12d`，最终返回 **1**。
因此 **`initDriverCapability` 失败不是本机 err=5 的来源**；
p2h 报告中“返回 0xa → 上层转为 5”的说法应更正为“返回 0xa → 上层返回 1”。

## 6. 其他失败源排查（按证据强度排序）

1. **（已证实，实际生效）identify 返回 11 → err=5**：见 §4/§5；且实机
   err=5 只能由该路径产生（见 §4.1 表：A/B 被排除，D 返回 1）。
2. **（已排除）config index/mask/table 失败**：AppleGVA 两个调用点均
   构造 `index=0/mask=0xffffffff/table=&node+0x450`，node 由 bzero
   清零且 `node+0x450` 为 IOService id，static 证明校验通过。
3. **（已排除）空参数**：两个调用点都传栈上非空指针。
4. **（已排除）`initDriverCapability`**：其非 0 失败返回 1；且不可达
   （identify 先返回 11）。
5. **（已排除）IORegistry 属性**：`AVD_CreateAVDAccelerator` 内唯一
   IORegistry 使用是成功路径的 `0xf58`（用 `IOVARendererID` 填充
   AVDInfo），其结果不影响返回码；identify 仅用 `IOConnectCallMethod`
   selector 0x100（无 CFProperty 读取）。
6. **（已排除）SWIP_properties / `EnableSwVCN*`**：VA2 镜像内无
   `EnableSw`、`SWIP`、`VCNFW`、`UnifiedQueue` 字符串（`__cstring` +
   全镜像 raw 扫描）；VA2 的 CFPreferences 调用（`0xd6bd/0xd6ed/0xd79c`）
   只读 `com.apple.spot` 的 `autoCollect`/`autoCollectWS`/`autoFlushRate`，
   是性能日志开关，不参与 Create。
7. **（已排除）VCN 上电/固件加载**：`AVD_CreateAVDAccelerator`/identify
   只做 IOAccel 对象创建 + device-id 分派，没有 VCN 寄存器/固件/邮箱
   操作；实机 VCN 状态全 1 与这条路径无关。

## 7. 鉴权/签名/entitlement 门

- VA2 自身导入表（`dyld_info` + stub 解析）只有 CoreFoundation、
  IOKit/IOAccelerator、IOSurface、libc++/libSystem 与 CFPreferences，
  没有 Security/audit/entitlement 校验调用；`AVD_CreateAVDAccelerator`
  与 identify 内没有签名/授权检查。
- 调用方是用户态 AppleGVA（`VTDecoderXPCService` 内 `dlopen`
  `IODVDBundleName`）。`VTDecoderXPCService` 的 entitlements 含
  `com.apple.security.cs.disable-library-validation = true`
  （`codesign -dv --entitlements -` 实测），因此它**允许加载非 Apple
  签名的 dylib/bundle**（library validation 不拦），这是替换/注入方案的
  有利条件；但它本身是 Apple 平台二进制。
- AppleGVA 的插件搜索顺序（`0x7ffa0c5ec533` 起，路径表
  `0x7ffa0c691a24`，索引 0/1 循环）：
  - 0 = `/Library/GPUBundles/`
  - 1 = `/System/Library/Extensions/`
  路径拼接用 `.bundle/Contents/MacOS/`（字符串 `0x7ffa0c69935b`）+
  bundle 名。**`/Library/GPUBundles/` 优先于系统路径**。
- 无法修改系统 VA2：它驻留在 Apple 签名的 dyld shared cache（RULES 24），
  系统盘 `/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/`
  无独立文件。任何“原地改系统 VA2/缓存”的方案都不可行。

## 8. 下一步方案设计（不实现）

前提：已确认卡点是 VA2 用户态 device-id 白名单。各方案的评估：

### 方案 A（推荐优先验证）：在解码 XPC 进程内运行时 hook `identify`

- 做法：在 `VTDecoderXPCService` 进程内注入一个小 dylib，用 fishhook/
  Mach-O inline patch 改 `0x7ffb10b00d98` 的前几条指令（或只在
  `movzwl 0x7ffb439ab9c4` 后把 0x1681 映射成某个受支持 class，比如 10 /
  8），使 identify 返回 class 而非 11。
- 前置：需要进程内注入手段。`disable-library-validation=true` 使其可
  加载未签名 dylib；但 **不能**用 launchd 框架环境变量
  （RULES 21 禁止 `DYLD_INSERT_LIBRARIES` in launchd environment）——
  需要独立的、用户态且可回滚的注入机制（或仅用于一次性实验的调试器
  attach）。
- 风险：hook 必须精确命中 VA2 的 identify；class 的选择会进入
  `getExtraIdInfo` 的硬编码家族表，可能选到不匹配 VCN 3.1 的家族。
- 持久性/更新：仅当前进程生命周期，重启/更新无残留；需要进程每次启动
  重新注入。无 SIP 改动。**可逆性最好**。
- 收益：能验证“过了白名单之后”是否会出现新的失败（例如
  initDriverCapability 或 VCN firmware 路径），这是决定是否值得继续的
  关键实验。

### 方案 B：在 `/Library/GPUBundles/` 放影子 VA2 bundle（AppleGVA 优先加载）

- 做法：从 shared cache 重建/修补一个 `AMDRadeonVADriver2.bundle`
  放入 `/Library/GPUBundles/`，让 AppleGVA 的搜索顺序 0 选中它；
  在副本里把 `identify` 的 device-id 判断加上 0x1681（或改掉比较）。
- 优点：不用注入进程；路径顺序已验证；XPC entitlement 允许加载第三方
  签名（ad-hoc/自签即可，只要进程能 dlopen）。
- 关键成本：VA2 只存在于 dyld shared cache，**没有可直接复制的磁盘
  二进制**；从 cache 重建一个可加载的、符号/绑定/修正都正确的 dylib
  是一个不小的工程（Mach-O/chained fixup 重建）。改写后的副本还需
  导出 AppleGVA 依赖的全部符号。
- 风险：更新时 Apple 可能改 ABI/符号；bundle 可能被 Gatekeeper/系统
  更新清理；需要管理员写 `/Library/GPUBundles`。
- 持久性：跨重启持久（除非用户/更新删除）；不改 SIP；不改系统签名
  缓存。相对干净，但工程量大。

### 方案 C：直接改系统 cache/VA2 或关闭 SIP

- 不可行/不推荐：违反 RULES 24；Apple 签名 cryptex 无法原地改；
  关 SIP 的风险远大于收益。**排除**。

### 方案 D：绕开 AppleGVA/VA2，直接对 X6000 的 VCN 接口做自定义前端

- 依据：`AMDRadeonX6000.kext`（`build/re/AMDRadeonX6000`）已有
  `AMDAccelVCNContext` / `AMDAccelShared*CreateVcnContext` 等符号，
  IORegistry 服务也已有 `HWChannel VCN0Dec/VCN1Dec` 等通道。
- 做法：不经过 Apple VA2 的白名单，自己实现/复用最小用户态 VA 前端
  调 IOAccelVideoContext/VCN 相关用户客户端方法。
- 风险/成本：需要逆 IOAccelVideoContext/VCN 的私有用户客户端协议、
  固件与能力表；工作量最大、未知最多。
- 持久性：独立于 Apple VA2 更新；仍是用户态方案，无需 SIP 变更。

### 排序建议

1. **先做一次性“越过白名单”实验（方案 A 的临时形态）**：在受控调试
   下把 identify 的返回值/ID 映射改掉（例如 0x1681 → class 10），观察
   VA2 是否开始走 `initDriverCapability`、`CreateVcnContext` 路径以及
   是否出现新的错误。这是判定“白名单之后是否还有路”的最小成本实验，
   风险最低、可回滚。
2. 如果该实验显示后继路径能走通：再评估 **方案 B（影子 bundle）** 作为
   持久形态（需要先解决从 cache 重建 dylib 的工程问题）。
3. 若 class 之后的家族表/固件仍是硬障碍：转为 **方案 D** 或停止，
   不再在 Apple VA2 上投入。
4. 绝不采用 C。

### 是否值得继续

- **不是被硬件卡死**：已证明卡点在 Apple VA2 的软件 device-id 白名单
  （0x1681 不在 10 个 class 的 mask 表里）。越过它在技术上可行。
- 但**继续前应先验证白名单之后**：VA2 的 class 还驱动
  `getExtraIdInfo` 的硬编码家族表（引擎名、时钟、能力位等），Rembrandt
  VCN 3.1 未必能被任意一个现有 class 正确描述。如果 class 之后的路径
  仍失败，就变成“要 fork Apple VA2 的家族表”，ROI 明显下降。
- 结论：**值得做一次低风险的白名单验证实验**；不建议在未验证前投入
  UI/长期方案。当前不应再改 board-id/属性/GVA 键来绕这个 err=5。

## 9. 证据清单

| 项 | 地址/文件 | 说明 |
|---|---|---|
| VA2 image base | `0x7ffb10b00000` | `tools/re/dscbase.sh` |
| `AVD_CreateAVDAccelerator` | `0x7ffb10b009e0` | 入口；与 p2h 一致 |
| identify | `0x7ffb10b00d98` | `IOConnectCallMethod(sel 0x100)` + ID 分派 |
| identify ID 检查 | `0x7ffb10b00df2` `movzwl 0x7ffb439ab9c4,%eax` | device-id@+4 |
| identify→err=5 判定 | `0x7ffb10b00b9a` `addl $-0xb` / `cmpl $1` / `ja` | 11/12 → 清理→5 |
| 全部 ret5 路径 | `0xa01`、`0xac3/0xacc→0xb18`、`0xb9a→0xba2` | §4.1 |
| initDriverCapability 失败 | `0xc71→0xc79→0xc7d..0xca8→0xb0e→0xb3d` `movl $1` | 返回 1（非 5） |
| AppleGVA 插件路径 | `0x7ffa0c5ec533`；路径表 `0x7ffa0c691a24` | 0=`/Library/GPUBundles/`, 1=`/System/Library/Extensions/` |
| AppleGVA 单/多路调用 | `0x7ffa0c5ec90e` / `0x7ffa0c5ed1cd` | `callq *0x438(%r14)` |
| AppleGVA config 构造 | `0x7ffa0c5ec8ca..`、`0x7ffa0c5ed0ba..` | index0/mask-1/table=&node+0x450 |
| IORegistry device-id | `ioreg -rc IOPCIDevice` → `<81160000>` | 1002:1681 |

## 10. 子代理结论

- 达成阶段目标：是（只读静态定位到 err=5 精确路径与 0x1681 被拒事实）。
- 可进入下一阶段：可，但下一步应是“是否越过白名单后仍有路”的受控验证
  （方案 A 实验），并需总指挥批准；DA 之外不实施。
- 回滚路径：本任务无任何系统/源码改动；无回滚需求。
- 子代理：vcn-p2i，2026-12-31。
