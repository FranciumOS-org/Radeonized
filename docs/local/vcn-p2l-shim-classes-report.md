# vcn-p2l — vashim 多 class 变体构建（identify device-id 可配置）报告

> 分支 `wujie14-680m`，基线 HEAD `bd1339c`（`git rev-parse --short HEAD` 确认）。
> 工作区另有用户既有改动 `tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、
> `tools/re/__pycache__/`，未纳入、未改动。
> 本任务只改 `tools/vashim/*`、根 `Makefile`（新增变体 target）、`docs/JOURNAL.md`；
> **未** sudo、**未**写 `/Library/GPUBundles`、**未**改系统 bundle/cache、**未**装/卸 kext、
> **未**改 boot-args、**未**重启、**未** push、**未**改 main、**未**读 NootedRed/NootRX、
> **未**运行 `vtdec`、**未**做任何 GPU/PSP/VCN 寄存器或 mailbox 写。
> 报告 `docs/local/vcn-p2l-shim-classes-report.md` 不提交；`build/` 不提交。

## 1. 任务与阶段

- 阶段：vcn-p2l（把 `tools/vashim` 强制 device-id 改为构建变量，生成 class 8/9/5/7/6/10
  变体 bundle，供用户逐 class 实测找能通过 `Couldn't set the stream resolution` 的 class）
- 基线提交：`bd1339c`
- 分支：`wujie14-680m`
- 背景：`docs/RULES.md`、`docs/local/vcn-p2i-va2-identify-report.md`、
  `docs/local/vcn-p2j-va2-shim-report.md`、`docs/local/vcn-p2j-acceptance.md`、
  `docs/local/vcn-p2k-boot-check-report.md`、`docs/local/vcn-p2k-acceptance.md`；
  `docs/JOURNAL.md` 的 `vcn-p2i`/`vcn-p2j`/`vcn-p2k` 条目。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `tools/vashim/shim.c` | 强制 device-id 改为编译期宏 `VASHIM_FORCE_ID` / `VASHIM_CLASS_ID`（默认 `0x73ff`/10），7 字节替换由代码生成 `b8 <id32 LE> 90 90`；原始字节 guard 不变 | 否（仅进程内存） |
| `tools/vashim/vashim_test.c` | 增加可选 expected-id 参数，按 `<id32 LE>` 校验 7 字节 patch | 否 |
| `tools/vashim/Makefile` | 支持 `VASHIM_FORCE_ID`/`VASHIM_CLASS_ID`/`VASHIM_IDENT`/`VASHIM_OUT`；新增 `variants`（class5-10）；`test` 逐个变体校验；bundle Info.plist 与 codesign identifier 按 class 加后缀 | 否 |
| `Makefile` | 新增 `vashim-variants` 委托 target；`vashim`/`vashim-test` 行为保持，`vashim-test` 现在覆盖全部变体 | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p2l` 条目（提交） | 否 |
| `docs/local/vcn-p2l-shim-classes-report.md` | 本报告（不提交） | 否 |

## 3. class 区间与代表 ID（来自 p2i identify 反汇编重推）

`identify`（VA2 base `0x7ffb10b00000` + `0xd98`）读取 selector 0x100 返回结构体 `+4`
的 u16 device-id（`0x7ffb10b00df2`，`movzwl 0x7ffb439ab9c4,%eax`），随后按硬编码位掩码
分派 class 0..10；0x1681 不在任何集合 → 返回 11 → `AVD_CreateAVDAccelerator` 返回 5。
支持集合（p2i §5）：

| class | device-id 区间/集合 | 本任务代表 ID | 备注 |
|---|---|---|---|
| 5 | `0x7310,0x7312,0x7318-0x731b,0x731f` | **`0x731f`** | 较老家族 |
| 6 | `0x7360` | **`0x7360`** | 单点集合 |
| 7 | `0x7340-0x7341,0x7343,0x7347` | **`0x7347`** | 较老家族 |
| 8 | `0x73a0,0x73a2-0x73a3,0x73ab,0x73bf` | **`0x73bf`** | AppleGVA 对 class 8 走 `0x24=1` 分支（p2k） |
| 9 | `0x73c0-0x73c1,0x73c3,0x73df` | **`0x73df`** | 与 class 8/10 相邻 |
| 10 | `0x73e0-0x73e1,0x73e3,0x73ff` | **`0x73ff`** | 已实测（p2k）：err=5 消失，HEVC -12907 仍在；AppleGVA 对 class 10 走 `0x24=2` 分支 |

家族含义：`getExtraIdInfo`（VA2 `0x7ffb10b01694`）对 class 0..10 做跳转表
（`cmpl $0xa,%edi; ja default`），class 10 有独立分支（VCN 3.0 / Navi 23 代，可能与
Rembrandt VCN 3.1.2 不匹配）。AppleGVA 自身在 `0x7ffa0c6711f1` 读取 class 并写入
`0x24(%rbx)`：class 10→2、class 8→1、其他→0——换 class 会改变 GVA 侧解码器路径。
代表 ID 的选择规则：取该 class 集合中最高且确认落入 class 的 id（掩码验证）。

## 4. 变体表与产物路径

| class | 强制 device-id | patch imm 字节 | bundle 路径（构建产物，不提交） | Info.plist / codesign identifier |
|---|---|---|---|---|
| 5 | `0x731f` | `b8 1f 73 00 00 90 90` | `build/vashim/class5/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class5` |
| 6 | `0x7360` | `b8 60 73 00 00 90 90` | `build/vashim/class6/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class6` |
| 7 | `0x7347` | `b8 47 73 00 00 90 90` | `build/vashim/class7/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class7` |
| 8 | `0x73bf` | `b8 bf 73 00 00 90 90` | `build/vashim/class8/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class8` |
| 9 | `0x73df` | `b8 df 73 00 00 90 90` | `build/vashim/class9/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class9` |
| 10 | `0x73ff` | `b8 ff 73 00 00 90 90` | `build/vashim/class10/AMDRadeonVADriver2.bundle` | `com.rembrandtgpu.vashim.class10` |

- 默认 `make vashim` 仍输出 `build/vashim/AMDRadeonVADriver2.bundle`（`0x73ff`/class 10，
  identifier `com.rembrandtgpu.vashim`），与原 p2j 路径兼容。
- 每个 bundle 结构：`Contents/Info.plist` + `Contents/MacOS/AMDRadeonVADriver2`
  （x86_64 dylib，ad-hoc 签名，两个导出符号）。
- 自定义其他 class/id 可构造：
  `make -C tools/vashim VASHIM_OUT=../../build/vashim/classN VASHIM_FORCE_ID=0xID VASHIM_CLASS_ID=N VASHIM_IDENT=com.rembrandtgpu.vashim.classN all`

## 5. 构建与本地验证（无 sudo）

命令（项目根目录）：

```sh
make vashim            # 默认 class10 影子 bundle
make vashim-variants   # 构建 class5/6/7/8/9/10 六个变体
make vashim-test       # 本地 dlopen + 符号 + 每个变体 patch imm 校验
```

实测结果：

- 六个变体与默认 bundle 全部构建成功、`codesign --verify --deep --strict` 通过；
  `plutil` 读回与 `codesign -dv` 的 `Identifier=` 均为 `com.rembrandtgpu.vashim.classN`。
- `file`：`Mach-O 64-bit dynamically linked shared library x86_64`；
  `nm -gU`：导出 `_AVD_CreateAVDAccelerator`、`_AVD_DestroyAVDAccelerator`。
- `make vashim-test` 对默认 + 六个变体逐进程 dlopen 并读回 VA2 `base+0xdf2` 7 字节：
  - class5：`b8 1f 73 00 00 90 90`，`patched=1`
  - class6：`b8 60 73 00 00 90 90`，`patched=1`
  - class7：`b8 47 73 00 00 90 90`，`patched=1`
  - class8：`b8 bf 73 00 00 90 90`，`patched=1`
  - class9：`b8 df 73 00 00 90 90`，`patched=1`
  - class10：`b8 ff 73 00 00 90 90`，`patched=1`
  每个进程日志的 `(forced device-id 0xXXXX, class N)` 与变体表一致；原始 7 字节
  `0f b7 05 cb ab ea 32` guard 保持（本地测试进程运行时 base `0x7ffb1b63c000`，
  site `0x7ffb1b63cdf2`）。
- `/Library/GPUBundles/` 仍为空（未安装、未修改任何系统文件）。

## 6. 用户逐 class 实测步骤（需用户 sudo，助手不执行）

每个 class 独立一轮；每轮前先删除旧 bundle，再复制该 class 变体。建议顺序：
**class8 → class9 → class5 → class7 → class6 → class10（对照）**。

```sh
cd /Users/monoku/Downloads/Radeonized

# 每轮替换 N = 8 / 9 / 5 / 7 / 6 / 10
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
sudo cp -R build/vashim/classN/AMDRadeonVADriver2.bundle /Library/GPUBundles/
defaults write com.apple.AppleGVA gvaForceAMDAVCDecode -bool true
defaults write com.apple.AppleGVA gvaForceAMDHEVCDecode -bool true
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u
/usr/bin/log show --last boot --info --debug --predicate 'process == "VTDecoderXPCService"' | tail -30

# 全部 class 测完后的回滚（必做）
defaults delete com.apple.AppleGVA gvaForceAMDAVCDecode
defaults delete com.apple.AppleGVA gvaForceAMDHEVCDecode
sudo rm -rf /Library/GPUBundles/AMDRadeonVADriver2.bundle
```

每轮先确认日志里有：

- `vashim: loaded pid=...`
- `vashim: patched=1 ... -> b8 <id bytes> 90 90 (forced device-id 0xXXXX, class N)`

若出现 `patch REFUSED`/`patch FAILED`，该轮无效（未 patch，原样转发）；记录 `got=` 字节。

### 每 class 判读要点

公共判读：

1. **`AVD_api.Create failed err=5`**：应消失（任一受支持 class 下 identify 通过）。
   若仍在，说明 bundle 未加载/未 patch 或复制了错误变体。
2. **HEVC `Couldn't set the stream resolution`（-12907）**：本轮核心。消失 → 该 class
   的 VA2 能力/家族表让 GVA 的属性 0x11（stream resolution）返回 0，继续看下一层；
   仍在 → 该 class 仍不匹配。
3. **H.264 `GVAVideoDecoder signalled err=-12900`**：是否消失/变化；-12900 为
   `kVTPropertyNotSupportedErr`，发生在 AVD Create 之后。
4. **`vtdec` 输出**：err 是否从 -12913/-12907 变为其他值或 `OK`/有帧。
5. **VCN 状态**：`vcnst_verdict` 是否离开 1，`status/power/vcpucntl/mastint/softrst/
   addrconfig/b0_*` 是否不再全 `4294967295`；出现 VCN 上电迹象/`CreateVcnContext` 日志
   意味着已过属性层进入 VCN 初始化。

各 class 预期/关注点（假设，需实测）：

| class | 关注点 |
|---|---|
| 8（`0x73bf`，首试） | AppleGVA 走 `0x24=1` 分支（p2k），同属 Navi 2x/VCN 3.x；最可能改变 HEVC 属性结果。若 -12907 消失而 -12900 仍在，记录 H.264 新阶段。 |
| 9（`0x73df`） | 与 8/10 相邻，非 GVA 特殊分支（`0x24=0`）；对照看是否仅 class10/8 的特殊路径失效。 |
| 5（`0x731f`） | 较老家族；若通过反而说明属性失败与 VCN 版本表无关而与 class 分支字段有关。 |
| 7（`0x7347`） | 较老家族，单点/小集合；同上。 |
| 6（`0x7360`） | 单点集合；用于排除“id 数值附近”差异。 |
| 10（`0x73ff`，对照） | 已知结果：err=5 消失、-12907/-12900 仍在、VCN 全 1；用于确认环境一致。 |

### 若某 class 改善

记录该轮：`vashim: patched=1` 行（含 forced id/class）、是否出现 `Couldn't set the
stream resolution`、`vtdec` err、VCN `vcnst_*` 与日志尾部；保留该 class 变体路径，
不要改系统文件。之后可在该 class 基础上继续定位下一个属性/上下文失败点。

## 7. 风险与回滚

- 每个变体只在加载进程的内存里替换 7 字节；不落盘、不改系统 cache/SIP。删除
  `/Library/GPUBundles/AMDRadeonVADriver2.bundle` 并删除两个 defaults 即完全回滚。
- 每轮务必先 `rm -rf` 旧 bundle，避免 AppleGVA 选中上一 class 的 bundle。
- 偏移基于本机 macOS 26.7.2 x86_64 cache；OS 更新后 guard 会 `patch REFUSED`。
- 非 class10 的家族表可能与 Rembrandt VCN 3.1.2 更不匹配，可能出现新错误或异常；
  实验仅用于找可通过属性层的 class，不代表长期方案。
- `VTDecoderXPCService` hardened 若拒绝改页，日志会显示 `patch FAILED` 并原样转发。

## 8. 未闭合问题

1. 哪个 class（8/9/5/7/6）能通过 HEVC `Couldn't set the stream resolution` 尚需用户按 §6
   实测；本任务只完成了变体构建与本地 patch imm 校验。
2. 若所有 class 的 -12907 都不变，说明属性 0x11 失败与 class 能力表无关，需进入 p2k §5
   方案 2（AVD 方法表属性调用包装/日志）定位。
3. 若某 class 通过属性层，下一层是 H.264 `-12900` 还是 VCN 初始化/`CreateVcnContext`
   尚未知。
4. `getExtraIdInfo` 各 class 家族表的具体字段差异未逐项重推；本任务仅引用 p2i/p2k 的
   区间与 class 分支证据。

## 9. 证据清单

| 项 | 值/位置 | 说明 |
|---|---|---|
| 基线 | `bd1339c` / `wujie14-680m` | `git rev-parse --short HEAD` |
| identify class 表 | p2i §5，`docs/local/vcn-p2i-va2-identify-report.md` | class 0..10 device-id 集合 |
| patch 点 | VA2 base+0xdf2（identify+0x5a） | 原 `0f b7 05 cb ab ea 32` → `b8 <id32> 90 90` |
| 构建变量 | `tools/vashim/Makefile` `VASHIM_FORCE_ID` | 默认 `0x73ff`；`variants` 生成 class5-10 |
| 变体产物 | `build/vashim/class{5,6,7,8,9,10}/AMDRadeonVADriver2.bundle` | 不提交 |
| 本地验证 | `make vashim-test` | 默认 + 6 变体全部 `patched=1`，imm 与代表 ID 一致 |
| 系统目录 | `/Library/GPUBundles/` | 仍空 |

## 10. 子代理结论

- 已将 shim 强制 device-id 改为构建变量，并构建/签名 class5/6/7/8/9/10 六个变体；
  本地测试确认每个变体的 7 字节 patch imm 与代表 ID 一致，原始字节 guard 保留。
- 实机效果需用户按 §6 逐 class 运行确认；本任务未执行任何 sudo/系统改动/`vtdec`。
- 子代理：vcn-p2l，2027-01-01。
