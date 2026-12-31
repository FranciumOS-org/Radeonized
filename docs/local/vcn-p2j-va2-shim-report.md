# vcn-p2j — VA2 影子 bundle（vashim）最小用户态白名单绕过实验

> 分支 `wujie14-680m`，基线 HEAD `49c9046`（`git rev-parse --short HEAD` 确认；工作区另有用户既有改动
> `tools/modeset.m`、`.vscode/`、`__pycache__/`，未纳入）。
> 本任务：只读复核 AppleGVA 加载协议 + 新增用户态 shim 源码；**未** sudo、**未**写
> `/Library/GPUBundles`、**未**改系统 bundle/cache、**未**装/卸 kext、**未**改 boot-args、
> **未**重启、**未** push、**未**改 main、**未**读 NootedRed/NootRX、**未**运行 `vtdec`。
> 报告 `docs/local/vcn-p2j-va2-shim-report.md` 不提交；`build/vashim/` 不提交。

## 1. 任务与阶段

- 阶段：vcn-p2j（VA2 白名单绕过的**一次性用户态实验**：影子 `AMDRadeonVADriver2.bundle` + 进程内 identify patch）
- 基线提交：`49c9046`
- 分支：`wujie14-680m`
- 依赖背景：`docs/RULES.md`（21/24）、`docs/local/vcn-p2i-va2-identify-report.md`、
  `docs/local/vcn-p2i-acceptance.md`、`docs/local/vcn-p2h-boot-check-report.md`、`docs/JOURNAL.md` 的
  `vcn-p2h`/`vcn-p2i` 条目。
- 回答的问题：AppleGVA 如何加载 VA2 bundle、dlsym 哪些符号；能否用 `/Library/GPUBundles/`
  影子 bundle + 小 shim 在进程内把 `identify` 的 device-id 判定从 0x1681 映射到受支持 class，
  从而验证“过了白名单之后”是否还有路。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `tools/vashim/shim.c` | 新建：影子 VA2 shim 源码（转发 + 进程内 patch） | 否（用户态，仅进程内存） |
| `tools/vashim/Info.plist` | 新建：最小 bundle Info.plist（loader 实际不读，见 §3） | 否 |
| `tools/vashim/vashim_test.c` | 新建：本地无特权 dlopen/符号/patch 验证程序 | 否 |
| `tools/vashim/Makefile` | 新建：构建/签名/本地测试 | 否 |
| `Makefile` | 增加 `vashim` / `vashim-test` 委托 target | 否 |
| `docs/local/vcn-p2j-va2-shim-report.md` | 本报告（不提交） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p2j` 条目（提交） | 否 |

明确未做：未写 `/Library/GPUBundles`（仍为空目录）、未改系统 cache/bundle、未 sudo、未跑 `vtdec`、
未做任何 GPU/PSN/VCN 寄存器或 mailbox 写、未读 NootedRed/NootRX。

## 3. AppleGVA 的 VA bundle 加载协议（本机重推证据）

本机 macOS 26.7.2 (25G332)，x86_64；AppleGVA `__TEXT` base `0x7ffa0c5c9000`
（`tools/re/dscbase.sh`），VA2 image base `0x7ffb10b00000`（`dscbase.sh`）。

### 3.1 完整路径构造（优先 `/Library/GPUBundles/`）

加载函数入口 `0x7ffa0c5ec533`。它把设备家族名与固定后缀拼成**可直接 dlopen 的 Mach-O 路径**：

1. `0x7ffa0c5ec4d1`–`0x5ec4df`：`strcpy(node+0x28, name)`（name 来自设备表，AMD 为
   `AMDRadeonVADriver2`），随后 `strlen`。
2. `0x7ffa0c5ec4e4`–`0x5ec4fb`：在 name 后追加
   `0x7ffa0c699353` 的 16 字节 `.bundle/Contents` + `/MacOS/\0`。
3. `0x7ffa0c5ec508`：再次 `strcat(node+0x28, name)` ⇒
   `<name>.bundle/Contents/MacOS/<name>`。
4. `0x7ffa0c5ec588`–`0x5ec59d`：遍历路径表 `0x7ffa0c691a24`（4 字节相对偏移）：
   - 表项 0 → `0x7ffa0c6919f0` = **`/Library/GPUBundles/`**
   - 表项 1 → `0x7ffa0c691a05` = **`/System/Library/Extensions/`**
   - `strcpy` + `strcat` 得到完整路径 `<dir><name>.bundle/Contents/MacOS/<name>`。
5. `0x7ffa0c5ec5a5` 调 stub `0x7ffa0c68f09c`（路径存在性检查；非 0 则试下一个目录）。
6. `0x7ffa0c5ec5b1`：`esi=1` 调 stub `0x7ffa0c68f036`，结果存 `node+0x430`。
   该 stub 在运行时已核实绑定到 **`dlopen`**（见 §3.3）；`esi=1` = `RTLD_LAZY`。
7. `0x7ffa0c5ec5c9` 调 stub `0x7ffa0c68f030` → **`dlerror`**；非空则失败、试下一个目录。
8. 成功后（`0x7ffa0c5ec6cf`–`0x5ec6fc`）用 stub `0x7ffa0c68f03c`（**`dlsym`**）解析：
   - `0x7ffa4341ecc0` = C 字符串 **`AVD_CreateAVDAccelerator`** → 存 `node+0x438`
   - `0x7ffa4341ecf0` = C 字符串 **`AVD_DestroyAVDAccelerator`** → 存 `node+0x440`

**结论：AppleGVA 对 VA2 是“按完整 Mach-O 文件路径直接 `dlopen(path, RTLD_LAZY)` + 两次 `dlsym`”，
不是 CFBundle，也不读 bundle 的 Info.plist。** 因此影子 bundle 只需提供
`AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2` 可 dlopen 文件（我们仍按规范
附带最小 Info.plist 和 `codesign -s -`）。由于表项 0 在表项 1 前，`/Library/GPUBundles/` 中的
同名 bundle 会先被选中。

### 3.2 哪些符号需要导出

本加载路径只 `dlsym` 两个符号：`AVD_CreateAVDAccelerator`、`AVD_DestroyAVDAccelerator`。其它
AppleGVA 内的 dlopen/dlsym 调用点（`0x7ffa0c624e89`、`0x7ffa0c6658e8`、`0x7ffa0c66ea3b` 等）
属于别的加载器，不在此路径上。VA2 返回的 AVD 结构体里后续函数指针由真实 VA2 自己填充，
不需要影子 bundle 再导出。

### 3.3 加载协议复核命令与结果

- `dscbase.sh`：AppleGVA `0x7ffa0c5c9000`；VA2 `0x7ffb10b00000`。
- 自定义小工具（仅本地进程）对已 `RTLD_NOW` 加载的 AppleGVA 读取 stub 的 GOT 目标并与
  `dlsym(RTLD_DEFAULT, ...)` 比较：
  - `0x7ffa0c68f036` → `dlopen`（`0x7ff81baa7fbf`）
  - `0x7ffa0c68f030` → `dlerror`（`0x7ff81baa847b`）
  - `0x7ffa0c68f03c` → `dlsym`（`0x7ff81baa7fe8`）
- `VTDecoderXPCService` entitlements 实测（`codesign -dv --entitlements -`）：
  `com.apple.security.cs.disable-library-validation = true`，允许加载 ad-hoc dylib。

## 4. VA2 patch 点（精确字节与地址）

VA2 image base `0x7ffb10b00000`（macOS 26.7.2 cache），ASLR 后以 base 为基准：

| 项 | 值 |
|---|---|
| `AVD_CreateAVDAccelerator` | base **+0x9e0** |
| `identify` | base **+0xd98** |
| patch 点（identify+0x5a） | base **+0xdf2** |
| 原始 7 字节 | `0f b7 05 cb ab ea 32`（`movzwl 0x32eaabcb(%rip),%eax`，读 `base+0x32eab9c4` 的 u16 device-id） |
| 替换 7 字节 | `b8 ff 73 00 00 90 90`（`movl $0x73ff,%eax; nop; nop`） |
| 语义 | 跳过实际 device-id（0x1681），强制 identify 按 **0x73ff** 分派 |

**为何 0x73ff 是 class 10**（`identify` 反汇编，base+0xf1e 起）：`leal -0x73e0(%rax),%ecx`
得 `0x1f`（≤0x1f 通过），`movl $0x8000000b,%edx; btl %ecx,%edx` 的 bit31 为 1，
落入 `movl $0xa,%ebx` → 返回 class 10。class 10 的 ID 集合为
`0x73e0-0x73e1, 0x73e3, 0x73ff`。

**class 10 的选择与理由**：class 10 是 Apple VA2 白名单中受支持的 VCN 3.x 家族
（0x73e0–0x73ff，Navi 23 代），`getExtraIdInfo`（`0x7ffb10b01694`）有独立的 class-10 分支。
Rembrandt 的 VCN 3.1.2 与该家族（VCN 3.0 代）并不完全一致；本次实验只验证“越过白名单后
是否有下一段路径”，不是正确性匹配，故选用指令中建议的 class 10 作为代表。

**ASLR**：patch 位置全部用 image base 相对偏移；shim 在运行时从真实
`AVD_CreateAVDAccelerator` 指针反推 `base = create - 0x9e0`，再取 `base + 0xdf2`。
本地测试进程实测 base `0x7ffb29b40000`（slide `0x19040000`），patch 后 7 字节读回
`b8 ff 73 00 00 90 90`。
**安全 guard**：写入前 `memcmp(site, 原始 7 字节)`；不匹配则不写、日志 `patch REFUSED`、继续
原样转发；页面保护失败则日志 `patch FAILED`、继续原样转发，不崩溃。仅 `mach_vm_protect`
（失败回退 `mprotect`）→ 写 7 字节 → `sys_icache` 清理 → 恢复 `R-X`。**只改当前进程内存，
不改磁盘/共享缓存/系统文件。**

## 5. shim 设计

- bundle 布局：`build/vashim/AMDRadeonVADriver2.bundle/Contents/Info.plist` +
  `Contents/MacOS/AMDRadeonVADriver2`（x86_64 dylib，install name 指向
  `/Library/GPUBundles/...`，避免与系统 cache image 的 install name 混淆）。
- `__attribute__((constructor)) vashim_init()`：
  1. stderr + `os_log`（subsystem `com.rembrandtgpu.vashim`）打印 `vashim: loaded pid=...`；
  2. `dlopen("/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2", RTLD_LAZY|RTLD_LOCAL)`
     —— 该文件磁盘不存在，但 dyld 从共享 cache 解析（已实测成功）；
  3. `dlsym` 真实 `AVD_CreateAVDAccelerator`/`AVD_DestroyAVDAccelerator`；
  4. 做 §4 的 guard + patch，打印 `vashim: patched=1 base=... site=... 0fb705cbabea32 -> b8ff7300009090`。
- 导出并转发：
  - `int AVD_CreateAVDAccelerator(out, config, info)` → 调真实函数；未解析时返回 5；
  - `void AVD_DestroyAVDAccelerator(acc)` → 调真实函数。
- 任何阶段失败都保留“原样转发、不 patch、不崩溃”。

## 6. 构建与本地验证（无 sudo）

命令（项目根目录）：

```sh
make vashim        # 产物 build/vashim/AMDRadeonVADriver2.bundle，自动 codesign -s -
make vashim-test   # 本地 dlopen + 符号 + patch 验证（不安装）
```

实测结果：

- `file`：`Mach-O 64-bit dynamically linked shared library x86_64`。
- `nm -gU`：导出 `_AVD_CreateAVDAccelerator`、`_AVD_DestroyAVDAccelerator`。
- `codesign -dv`：`Identifier=com.rembrandtgpu.vashim`、`flags=0x2(adhoc)`、`Signature=adhoc`；
  `codesign --verify --deep --strict` 通过。
- `make vashim-test` 输出（本地进程，无特权）：
  ```text
  vashim: loaded pid=39254
  vashim: patched=1 base=0x7ffb29b40000 site=0x7ffb29b40df2 0fb705cbabea32 -> b8ff7300009090 (forced device-id 0x73ff, class 10)
  shim handle=...
  shim create=... destroy=...
  real create=0x7ffb29b409e0 (same-as-shim=0)
  real base=0x7ffb29b40000 identify+0x5a bytes: b8 ff 73 00 00 90 90
  patched=1
  ```
- `/Library/GPUBundles/` 仍为空（未安装）；未修改任何系统文件。

## 7. 用户实机步骤（需用户 sudo，助手不执行）

```sh
# 0) 确认当前没有同名 bundle（应为空）
ls -la /Library/GPUBundles/

# 1) 安装影子 bundle（可先备份/确认）
sudo cp -R build/vashim/AMDRadeonVADriver2.bundle /Library/GPUBundles/
ls -la /Library/GPUBundles/

# 2) 打开 force 键（当前 boot 不带 force 时必做；新的 XPC 进程会重新读 CFPreferences）
defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true
defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true

# 3) 运行探针
cd /Users/monoku/Downloads/Radeonized
./build/out/vtdec
sleep 2

# 4) VCN 状态（是否离开 verdict=1 / 全 0xffffffff）
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u

# 5) 日志（应看到 vashim: loaded / patched；以及 AVD_api.Create 的结果）
/usr/bin/log show --last boot --info --debug \
  --predicate 'process == "VTDecoderXPCService"' | tail -60

# 6) 回滚（测试完务必执行）
defaults delete com.apple.AppleGVA gvaForceAMDAVCDecode
defaults delete com.apple.AppleGVA gvaForceAMDHEVCDecode
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
```

判读：

1. 日志出现 `vashim: loaded ...`：AppleGVA 选中并 dlopen 了影子 bundle。
2. 出现 `vashim: patched=1 ...`：identify 的 device-id 判定已被映射到 0x73ff/class 10。
   - 若是 `patch REFUSED` 或 `patch FAILED`：shim 已原样转发但未 patch，`err=5` 预期仍在；
     记录日志里的 `got=` 字节，说明 VA2 镜像或页保护与基线不同。
3. 原先的 `GVA error: AVD_api.Create failed err=5` 消失：白名单已越过；之后若出现新失败
   （例如 `initDriverCapability` 返回 1，或其它 GVA 错误），说明进入了白名单之后的路径，
   应记录新日志/新返回码并检查 `vcnst_*`。注意 p2i 已修正：`initDriverCapability` 非 0
   返回 1（不是 5）。
4. `vcnst_verdict` 离开 1，且 `status/power/vcpucntl/mastint/softrst/addrconfig/b0_*` 不再全为
   `4294967295`：VCN 侧被触达/上电。若仍全 1：即使过了 identify，后续仍卡在 VCN 之前。
5. `vtdec` 的 `OK`/err 变化作为外层参考；以日志 + VCN 状态为主。

## 8. 风险与回滚

- **只影响当前加载该 bundle 的进程内存**：patch 不落盘、不改系统 cache/SIP；关闭 vtdec/回滚
  bundle 即消失。影子 bundle 只在 `/Library/GPUBundles/` 存在期间对 AppleGVA 生效，务必
  按 §7 回滚删除。
- **hardened runtime 页保护**：`VTDecoderXPCService` 是 Apple 平台进程（有
  `com.apple.developer.hardened-process` + `disable-library-validation`）。本地无 hardened
  进程测试 `mach_vm_protect` 成功；若实机 XPC 拒绝改页，shim 会记录 `patch FAILED` 并原样
  转发，不崩溃，但实验不生效。
- **class 10 家族不匹配**：class 10 是 VCN 3.0 代（0x73e0–0x73ff），Rembrandt 为 VCN 3.1.2；
  `getExtraIdInfo` 的时钟/引擎能力表可能与硬件不符，后续路径可能以新错误失败或行为异常。
  本实验仅验证流程，不代表长期可用。
- **VA2 全局 GPU 信息仍为 0x1681**：patch 只改 identify 的判定值，不写
  `0x7ffb439ab9c4` 的全局结构体（仍由 IOConnect 填写 0x1681）；后续若还有按 device-id
  分支的逻辑，可能仍是 0x1681 行为。
- **偏移/ABI 漂移**：所有偏移基于本机 macOS 26.7.2 x86_64 cache；OS 更新后 guard 会拒绝
  写入（`patch REFUSED`），需要重推偏移。
- **签名**：shim 为 ad-hoc 签名；加载依赖
  `VTDecoderXPCService` 的 `disable-library-validation`（当前已验证为 true）。
- **RULES 21**：未在 launchd 环境注入 `DYLD_INSERT_LIBRARIES`；本方案通过 AppleGVA 自己
  的路径顺序加载，无 launchd 环境改动。
- **RULES 24**：未修改共享缓存/系统文件。

## 9. 未闭合问题

1. 实机 `VTDecoderXPCService` 内 `mach_vm_protect` 是否成功（需用户按 §7 运行确认
   `patched=1` 与 `patch FAILED` 两种分支）。
2. 越过 identify 后，`initDriverCapability`/`setupStaticCoreFunctions` 以 class 10 进入时
   是否能走通，还是会返回新错误（本次只做静态与本地进程验证，未跑 `vtdec`）。
3. 仅映射 identify 返回值是否足够；VA2 后续是否还会使用全局 0x118 结构体中的 0x1681
   device-id（本任务未改全局值）。
4. class 10 与 Rembrandt VCN 3.1.2 的能力表差异导致的后续行为（本次实验不保证正确性）。
5. 若 shim 未出现在日志中：需要检查 `/Library/GPUBundles` 权限/签名/AppleGVA 是否在缓存中
   保留了旧句柄（新 XPC 进程每次重新加载）。

## 10. 证据清单

| 项 | 地址/文件 | 说明 |
|---|---|---|
| 基线 | `49c9046` | `git rev-parse --short HEAD` |
| AppleGVA 路径构造函数 | `0x7ffa0c5ec533` | 入口；路径表/后缀/`dlopen`/`dlsym` 均在此 |
| 搜索目录表 | `0x7ffa0c691a24` → `0x7ffa0c6919f0` / `0x7ffa0c691a05` | `/Library/GPUBundles/` 先于 `/System/Library/Extensions/` |
| 后缀串 | `0x7ffa0c699353`（`.bundle/Contents`）+ `/MacOS/\0` | 之后再次 `strcat` 名称得到完整可执行路径 |
| dlopen/dlerror/dlsym stubs | `0x7ffa0c68f036` / `0x7ffa0c68f030` / `0x7ffa0c68f03c` | GOT 实测分别绑定 `dlopen`/`dlerror`/`dlsym` |
| dlsym 符号串 | `0x7ffa4341ecc0` `AVD_CreateAVDAccelerator`；`0x7ffa4341ecf0` `AVD_DestroyAVDAccelerator` | 只有这两个 |
| VA2 image base | `0x7ffb10b00000` | `dscbase.sh` |
| identify / patch 点 | `0x7ffb10b00d98` / `+0xdf2` | 原始 `0fb705cbabea32` → `b8ff7300009090` |
| 0x73ff→class10 证明 | identify `0x7ffb10b00f1e` 起 | 位掩码 bit31 → `movl $0xa,%ebx` |
| shim 产物/符号 | `build/vashim/...`；`nm -gU` | 两个导出符号，x86_64 dylib，ad-hoc |
| 本地测试 | `make vashim-test` | `patched=1`，运行时 base `0x7ffb29b40000`，7 字节读回一致 |
| 系统目录 | `/Library/GPUBundles/` | 仍空；未 sudo 写入 |

## 11. 子代理结论

- 已确认 AppleGVA 用完整路径 `dlopen(path, RTLD_LAZY)` 加载 VA bundle，并仅 `dlsym`
  `AVD_CreateAVDAccelerator` + `AVD_DestroyAVDAccelerator`；`/Library/GPUBundles/` 优先，
  bundle 的 Info.plist 不参与加载。
- 已实现并本地验证 shim：构造了带导出符号、ad-hoc 签名的影子 bundle；在本地进程内成功
  把真实 VA2 的 `identify` device-id 读取指令（base+0xdf2）patch 为 0x73ff（class 10），
  校验读回一致；未触碰任何系统文件。
- 实机效果（`vashim: loaded`/`patched=1`、`err=5` 是否消失、`vtdec` 与 `vcnst_*` 变化）
  需用户按 §7 安装并运行后确认；本任务未执行任何 sudo/实机步骤。
- 可进入下一步：用户实机执行 §7。若 `patched=1` 且 `err=5` 消失但后续失败，则按新错误
  决定是否继续 VA2 class 表适配或转方案 D；若 patch 在 XPC 内失败，则回到 `restricted`
  的注入方式评估（但不使用 launchd 环境变量，遵守 RULES 21）。
- 子代理签名/日期：vcn-p2j，2026-12-31。
