# VCN Phase 1 执行报告（vcn-p1）

> 只做固件准备与 opt-in 注入路径。分支 `wujie14-680m`，基线提交 `e344900`
> （`git rev-parse --short HEAD` → `e344900`，完整 `e344900741aace6cc112d953e63c12e8204c2aa4`）；
> 本次提交 `1f974f5`（仅源码/测试/Makefile/JOURNAL）。
> 机器：macOS 26.7.4（25G429，`build/re/` 中 Apple HWLibs 提取物对应此版本）。
> 本报告区分“子代理构建/静态检查”与“用户实机观测”；本阶段未做任何实机启动或硬件读写。

## 1. 任务与阶段

- 阶段：VCN Phase 1（固件准备 + opt-in 注入；不改 2cc、不改默认行为）
- 基线提交：`e344900`（上方为完整哈希）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p0-acceptance.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_vcn_fw.h` | 新增：解析 `common_firmware_header`、PSP 镜像 `$PS1`/`AMD@` 校验、切片输出偏移/长度 | 否 |
| `tools/hosttest/vcn_fw_test.c` | 新增：合法/越界/错误头部/错误魔数拒绝路径的 hosttest；有真实文件时核对 0x100/0x8c550 | 否 |
| `tools/hosttest/hosttest.c` | 注册 `vcn_fw_tests()` | 否 |
| `tools/vcn_fw_gen.py` | 新增：构建期从 `third_party/amd-fw/yellow_carp_vcn.bin` 切出 PSP 镜像并生成 C 数组；缺失/无效时生成空 stub，不失败 | 否 |
| `Makefile` | hosttest 源列表；生成 `build/plugin/gen/rb_vcn_fw_data.c` 的规则；plugin 链接生成的 `rb_vcn_fw_data.o` | 否 |
| `src/plugin/kern_start.cpp` | 新增 opt-in `-rbgpuvcnfw`、`AMDFirmwareDirectory::getFirmware` hook（仅启用时安装）、诊断/日志；2cc stub 未动 | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1` 条目 | 否 |
| `docs/local/vcn-p1-report.md` | 本报告（不提交） | 否 |
| `third_party/amd-fw/yellow_carp_vcn.bin` | 本机下载的固件容器（目录被 gitignore，不提交） | 否 |
| `build/`、`build-release/` | 生成物/构建产物（不提交） | 否 |

明确未做：未改 2cc stub（`src/plugin/kern_start.cpp:5651-5659`、`:26047-26056` 保持原样）；
未改默认 token 表（`rb_defaults.h` 未加 `-rbgpuvcnfw`，默认关闭）；未装载/卸载 kext；
未 sudo；未改 boot-args；未重启；未 push；未写任何寄存器；未阅读 NootedRed/NootRX；
未提交 `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`、`third_party/`、`build/`。

## 3. 实现说明

### 3.1 固件来源与校验（构建/静态证据）

- 文件：`amdgpu/yellow_carp_vcn.bin`（linux-firmware）
- 固定 commit：`9a2a3333228a853a6e1f0fbb4ce0176335c337df`
  （`git ls-remote https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git HEAD`）
- URL：`https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain/amdgpu/yellow_carp_vcn.bin?id=9a2a3333228a853a6e1f0fbb4ce0176335c337df`
  （本机 `webfetch` 访问 cgit 时被 Anubis 挑战页拦截；改用同一官方仓库的 `git clone --depth 1`
  在该 commit 上取文件；`git -C /tmp/lf show HEAD:amdgpu/yellow_carp_vcn.bin`）
- 容器文件大小：575056 B（`0x8c650`）
- 容器 SHA-256：`31176d1a359aad08d462895eb02184b5d36c8d7570afc380ec889a9c7ffe8cb4`
- 按 `common_firmware_header` 解析（little-endian）：
  - `size_bytes` 0x00 = `0x8c650`
  - `header_size_bytes` 0x04 = `0x20`
  - header version 0x08/0x0a = 1.0；ip version 0x0c/0x0e = 3.0
  - `ucode_version` 0x10 = `0x04121022`
  - `ucode_size_bytes` 0x14 = `0x8c550`
  - `ucode_array_offset_bytes` 0x18 = `0x100`
  - CRC32 0x1c = `0xcc11e9fe`
- 切片：offset `0x100`，length `0x8c550` = 574800 B
- 切片镜像 SHA-256：`6a80ac3fa3fa7cbf594519e6c77ba79d1666ac15b547222fabb4ebfd82b9ad41`
- 镜像头部核对（与 Phase 0 报告 §6.2 一致）：
  - 前 16 字节：`f7226320fad75045f1c80129286fa0b5`
  - `+0x10`：`$PS1`（`24 50 53 31`）
  - `+0xa0`：`AMD@`（`41 4d 44 40`）
- 许可证：同目录 `LICENSE.amdgpu` 已在；未反汇编微码。

### 3.2 注入点静态确认（本机 25G429 `build/re/AMDRadeonX6000HWLibs`）

反汇编证据（`build/re/hwlibs.dis`，地址为 VA）：

- `AMDFirmwareDirectory::getFirmware` @ `0xc31cab0`
  - 调用约定：`rdi = this`，`esi = _AMD_DEVICE_TYPE`（32-bit），`rdx = name`；返回值在 `rax`
    （`AMDFirmware *` 或 NULL）。
  - `0xc31cabe: cmpl $0x8, %esi; jg 0xc31cb14` → **type > 8 直接返回 NULL**。
  - 数组布局：`base = this + type*0x18`；`count = *(u32 *)(base+0x4)`，
    `entries = *(AMDFirmware ***)(base+0xc)`；循环每个 `AMDFirmware*`，取 `+0` 的 name
    做长度/比较（`0xc31cae0..0xc31cb10`，helper 在 `0x10102`/`0x101da`）；
    命中返回该对象（`0xc31cb18`）。
- `AMDFirmwareDirectory::putFirmware` @ `0xc31cb40`
  - `rdi = this`，`esi = type`，`rdx = AMDFirmware*`；返回 `al` bool。
  - `0xc31cb44: cmpl $0x8, %esi; jg 0xc31cb72`，越界返回 0。
  - **Phase 0 的 `putFirmware(9, fw)` 方案不可行**（type 9 直接被拒绝），因此采用
    `getFirmware` hook。
- `AMDFirmware::createFirmware` @ `0xc31cba0`（4 参数重载）
  - 调用约定：`rdi = data`，`esi = size (u32)`，`edx = header_size (u32)`，
    `rcx = name`；返回 `AMDFirmware *` 在 `rax`。
  - `0xc31cbb7: movl $0x20, %edi` 分配 0x20 字节；写入：
    `+0x10 = data`（`0xc31cbc1`）、`+0x8 = size`（`0xc31cbc5`）、
    `+0xc = header_size`（`0xc31cbc9`）、`+0x0 = name`（`0xc31cbcd`）、
    `+0x18 = 0`（`0xc31cbd0`）。
  - 确认 Phase 0 布局：`+0x0 name`、`+0x8 size`、`+0xc header_size`、`+0x10 data`，
    另有 `+0x18`（5 参数重载用于 registry property 名称，4 参数为 0）。
  - Apple 自己的 VCN3.0 注册用 `createFirmware(ptr, 0x85980, 0x300, "ativvaxy_vcn3.dat")`
    （`populateFirmwareDirectory` @ `0xc273c30`，调用 `0xc273e14`）；因此本注入使用
    `header_size = 0x300`。
- `AmdTtlServices::getFirmware` @ `0xc31efb0`
  - `rdi = this`，`rsi = name`，`rdx = _TtlFwInfo *`（`+0` buffer、`+0x8` capacity、
    `+0xc` written length）。
  - `0xc31efd9: movq 0x970(%rdi), %rdi` 取 directory；`0xc31efe9: movl 0x968(%r13), %esi`
    取 type；`0xc31eff3: call 0xc31cab0` 调 directory `getFirmware`。
  - 返回 NULL：`0xc31f0fe` 打印 `"Firmware %s not found in directory, for deviceId 0x%08x"`
    （字符串 VA `0xc4c797e`），返回 0。
  - 成功路径：检查 `info->capacity` 足够后 `memcpy(info->buf, fw->data, fw->size)`
    （`0xc31f178`），`info->+0xc = fw->size`（`0xc31f17d`），
    `movb $1, %r15b`（`0xc31f185`）→ **返回 bool 1/0**。
- `AmdTtlServices::cosReadFirmware` @ `0xc320440`
  - `rdi = this`，`rsi = cos_read_fw_input *`（`+0` name、`+0x8` capacity、`+0x10`），
    `rdx = cos_read_fw_output *`（`+0` written size）。
  - `0xc320485` 调 `AmdTtlServices::getFirmware`；成功把 length 写入 output 并返回 0
    （`0xc32048e..0xc320493`）；失败打印 `"Unable to get firmware %s"`（VA `0xc4c8262`，
    `0xc3204f8`）返回 1；空参数返回 2（`0xc3204d7`）。
  - 因此失败路径不是 panic，返回状态码；但本 hook 的目标是让它走成功路径。

**推荐 hook 点（已实现）：`AMDFirmwareDirectory::getFirmware`**
- 符号：`__ZN20AMDFirmwareDirectory11getFirmwareE16_AMD_DEVICE_TYPEPKc`
- 前 5 字节为 `push rbp; mov rsp,rbp; push r15`，无 rel8/rel32 分支，满足 RULES 2。
- 只对 `name == "ativvaxy_vcn3_1.dat"` 返回由 Apple `AMDFirmware::createFirmware`
  构造的对象；**type 不做限制**（现有 `patchDeviceTypeTable` 可能把 0x1681 的 type
  改为 6，而静态默认是 9；按名字匹配可覆盖两者），其余名称调用原函数。
- 选择 directory 层而不是 `AmdTtlServices::getFirmware`：后者的 size 检查/拷贝/返回 1
  逻辑继续由 Apple 自己执行；只需提供对象。未用 `putFirmware`（上面已证实 type 9
  无法插入）。

### 3.3 新增 pure logic / 构建生成

- `src/common/rb_vcn_fw.h`
  - `rb_vcn_fw_parse(file, file_len, &off, &size)`：校验 header 长度字段、offset 与
    size 为 0/溢出/越界/落在 header 内，然后调用 `rb_vcn_fw_image_check`。
  - `rb_vcn_fw_image_check(img, len)`：长度与 `$PS1`@+0x10、`AMD@`@+0xa0 魔数校验。
  - 拒绝码 `RB_VCN_FW_E_*` 0..13 互不相同；仅在 `RB_VCN_FW_OK` 写输出。
- `tools/vcn_fw_gen.py`
  - 输入 `third_party/amd-fw/yellow_carp_vcn.bin`；相同偏移/魔数规则校验后生成
    `build/plugin/gen/rb_vcn_fw_data.c`，数组 4096 对齐。
  - 文件缺失、过短、header 越界或魔数缺失时生成 `len = 0` 的空 stub，**退出码仍为 0**；
    Makefile 仍打印 `GEN ... empty stub`，不使构建失败。
  - `NOFW=1` 时也生成 stub。
- Plugin：
  - token：`-rbgpuvcnfw`（opt-in，默认关闭；`rbgpu_arg` 未在 `rb_defaults.h` 注册）。
  - 仅当 token 且非 `-rbgpustock` 时，在 `processHWLibs` 安装 hook。
  - 诊断键：`vcnfw_on`、`vcnfw_refusal`、`vcnfw_size`、`vcnfw_hits`、`vcnfw_hooked`、
    `vcnfw_obj`；日志前缀 `vcnfw:`。
  - 无镜像/镜像校验失败/createFirmware 未解析/路由失败分别以
    `RB_VCN_FW_E_NO_IMAGE(11)`、`RB_VCN_FW_E_NO_CREATE(12)`、`RB_VCN_FW_E_ROUTE(13)`
    或校验码记录拒绝，不 panic，不安装 hook。
  - 新足迹手动 token 扫描：`-rbgpuvcnfw` 与现有 211 个 `-rbgpu*` token 无前缀冲突
    （`vcn` 相关 token 只有它自己）。

### 3.4 明确未做

- 未改 2cc stub，未改 `rb_defaults.h` 默认表，未改 1440 合同/显示路径，未写任何寄存器。
- 未调用 `putFirmware`（type 9 被 Apple 的 `putFirmware` 拒绝，见 3.2）。
- 未反汇编固件微码；只按 container header 与固定魔数搬运。

## 4. 构建与静态验证（子代理执行，不是实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过：`hosttest: all passed`；无 FAIL；新增 `vcn_fw` 21 条 ok（含真实文件 off=0x100, size=0x8c550） |
| break-it 1 | `rb_vcn_fw.h` 去掉 `off < hdr_len` 守卫 | `FAIL vcn_fw: payload offset inside header refused`；恢复后通过 |
| break-it 2 | `rb_vcn_fw.h` 把 header_size 下限改成 `0x10` | `FAIL vcn_fw: header_size below common header refused`；恢复后通过 |
| break-it 3 | `rb_vcn_fw.h` 禁用 `$PS1` 校验 | `FAIL vcn_fw: missing $PS1 magic refused`；恢复后通过 |
| break-it 4 | `rb_vcn_fw.h` 禁用 `AMD@` 校验 | `FAIL vcn_fw: missing AMD@ magic refused`；恢复后通过 |
| 无固件构建 | 临时移走 `yellow_carp_vcn.bin` 后 `make plugin RELEASE=1` | 成功；生成 `vcn fw: absent ... empty stub`，`rb_vcn_fw_image_len = 0`；恢复文件后重新生成 574800 B 镜像 |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin RELEASE=1` | 成功（注：默认 dev 构建因本机缺 `firmware/680m-vbios.rom` 在 `vbios_data.h` 规则处失败，这是本工作区既有缺文件，与本改动无关；有该文件的正常树可直接 `make plugin`） |
| 产物 UUID | `dwarfdump --uuid build-release/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `42C19BE3-2827-37BC-AA86-7B385B50C1F5 (x86_64)`；路径 `build-release/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU`；SHA-256 `87ca9e41cddd57f1117c0cff212371b1423638f84e21e03175851f01720adf12` |
| plugin 依赖 | `kmutil libraries -p build-release/out/RembrandtGPU.kext` | rc=0；从 `SystemKernelExtensions.kc` 解析数 = **0** |
| plist 检查 | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |
| 符号/字符串 | `nm build-release/plugin/rb_vcn_fw_data.o`; `strings ... RembrandtGPU` | `_rb_vcn_fw_image`、`_rb_vcn_fw_image_len` 存在；`rbgpuvcnfw`、`AMDFirmwareDirectory` 字符串存在 |

`-Werror` 陷阱：break-it 期间检查过 `error:` 与 `FAIL` 两行；每次破坏都产生真实
`FAIL vcn_fw:` 行，恢复后重新 `make hosttest` 通过（见上表）。

## 5. 实机/用户验证（由用户执行，子代理未执行）

> 以下均为用户步骤；本阶段没有实机读数。不要跳过 `rbgpu-boot` 基线核对。

### 5.1 构建/安装（用户在自己的工作树、已有 `firmware/680m-vbios.rom` 时）

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU
kmutil libraries -p build/out/RembrandtGPU.kext | grep -c SystemKernelExtensions.kc   # 期望 0
grep -c IOGraphicsFamily src/plugin/Info.plist                                        # 期望 0
sudo tools/efi.sh install
```

（若安装的是本报告构建的 `build-release` 产物，需 `sudo RBGPU_KEXT="$PWD/build-release/out/RembrandtGPU.kext" tools/efi.sh install`，
且 release 产物不含 VBIOS，按 README 先用 `tools/vbios_plist.py` 写入或准备 VBIOS；优先在已
有 VBIOS 的开发树里 `make plugin` 后安装。）

### 5.2 武装与只读采集

```sh
sudo tools/efi.sh bootarg add -rbgpuvcnfw
# 重启
# 重启后先确认本次 boot 编号与 token 生效（按项目既有只读方式）
nvram boot-args
/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "vcnfw"'
/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "ativvaxy_vcn3_1"'
```

预期（待用户实测，不是本阶段结果）：
- `log` 中应出现 `vcnfw: -rbgpuvcnfw ARMED (embedded image 574800 bytes)`、
  `vcnfw: AMDFirmwareDirectory::getFirmware hooked ...`，并出现
  `vcnfw: directory getFirmware(type=..., name=ativvaxy_vcn3_1.dat) -> our AMDFirmware ...`
  （`vcnfw_hits` 增加）。
- 之前的 `HWLibs: Firmware ativvaxy_vcn3_1.dat not found in directory, for deviceId 0x1681`
  与 `HWLibs: Unable to get firmware ativvaxy_vcn3_1.dat` 应不再由该路径产生；
  若仍出现则查看 `ioreg` 的 `vcnfw_refusal` 与 `vcnfw_hooked`。
- 只读检查 VCN 引擎/通道（不写任何寄存器）：
  ```sh
  ioreg -rl -c AMDRadeonX6000_AMDVCN3HWEngine
  ioreg -rl -c AMDRadeonX6000_AMDVCN2DecChannel
  ioreg -rl -c AMDRadeonX6000_AMDVCN2EncChannel
  ioreg -rl -c AMDRadeonX6000_AMDVCN2DecRing
  ioreg -rl -c AMDRadeonX6000_AMDVCN2EncRing
  ```
  历史基线（JOURNAL 3ftp-b，boot 633）为 2 个 `AMDVCN3HWEngine`、2 个 `AMDVCN2DecChannel`、
  3 个 `AMDVCN2EncChannel`、2 个 `AMDVCN2EncRing`；本阶段**未**改变这些默认路径，
  用户应记录与基线相同的实例数，并检查新 boot 是否出现固件注入后的额外变化。

**预期读数表（用户实机填写；static/build 阶段无法给出）**：

| 读数 | 注入前（历史基线） | 本次 boot（用户填） | 说明 |
|---|---|---|---|
| `rbgpu-boot` 非零且递增 | 是 |  | 先确认 boot 已武装 |
| `vcnfw_on` / `vcnfw_hooked` | n/a |  | ioreg/diag 期望 1/1 |
| `vcnfw_hits` | n/a |  | >0 表示 Apple 目录查询命中 |
| `Firmware ativvaxy_vcn3_1.dat not found` | 出现 |  | 期望消失 |
| `AMDVCN3HWEngine` 实例 | 2 |  | 只读计数，不得回退显示/加速 |
| 显示/1440 合同/图形加速 | 正常 |  | 任何回退立即回滚 |

> 本阶段不改 `-rbgpuhevc`；待固件注入有效后，再按 Phase 0 验收的下一项单独评估 2cc stub
> 与 `-rbgpuhevc`，不要在同一 boot 混入多个新变量。

### 5.3 回滚

```sh
sudo tools/efi.sh bootarg remove -rbgpuvcnfw
# 重启
```

无需重建 kext（token 默认关闭时 hook 根本不安装）。若 EFI 配置损坏：`sudo tools/efi.sh restore`
恢复上次配置；或从 OpenCore 备份条目启动。若需要回到上一插件 UUID，重新
`sudo tools/efi.sh install` 安装上一版 `build/out/RembrandtGPU.kext`。boot 60 s 内失败时
sentinel 会按既有规则让下次 stock 启动。**验证完成后请移除临时 token。**

## 6. 风险与遗留

- **未闭合**：PSP 是否接受 Linux 签名的 `yellow_carp_vcn.bin` 镜像尚未实证；目前只验证了
  字节布局、Apple 目录查询注入链路和构建。
- **未闭合**：本机默认 dev `make plugin` 因工作区缺少 `firmware/680m-vbios.rom` 无法完成；
  已验证 `RELEASE=1` 构建。用户正常工作树有 VBIOS 时按常规 `make plugin`。
- **未闭合**：2cc stub 仍无条件开启，`-rbgpuhevc` 仍为 opt-in；本阶段按任务未改。
- **未闭合**：`AMDFirmwareDirectory::getFirmware` 的 hook 在 25G429 的符号/首字节已确认；
  其他 macOS 版本未验证（`RouteRequest` 失败时会记录 `vcnfw_refusal=13`，不 panic）。
- 回滚路径：移除 `-rbgpuvcnfw` 并重启；EFI `restore`；重装上一 UUID 插件。
- 需总指挥决定：是否在固件注入成功后单独安排 2cc stub 的条件关闭试验，以及是否将
  `-rbgpuhevc` 与本次注入合并做一次实机 A/B（不建议单次混入）。

## 7. 子代理结论

- 是否达成阶段目标：是（固件来源/commit/大小/SHA-256、切片偏移/长度、反汇编确认的
  hook 点与对象布局、opt-in 注入实现、hosttest + 4 项 break-it、无固件 stub 构建、
  plugin 构建与 UUID/依赖检查均完成）。
- 是否可进入下一阶段：可提交总指挥验收；实机是否“固件已加载/引擎起动”必须由用户在
  上述步骤后提供读数，本报告不把它写成已完成。
- 子代理签名/日期：vcn-p1，2026-12-30。
