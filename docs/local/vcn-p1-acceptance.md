# VCN Phase 1 验收报告（vcn-p1）— 静态/构建通过，实机待验证

> 总指挥：Particle-1（总指挥）。分支：`wujie14-680m`。基线 `e344900`，
> 子代理提交 `1f974f5`。日期：2026-12-30。
> 结论：**静态/构建部分验收通过**；Phase 1 的“固件真正加载进硬件”尚需用户实机
> 只读证据，阶段门暂不放开到 Phase 2（或 2cc 试验）。

## 1. 验收对象

- 报告：`docs/local/vcn-p1-report.md`（不提交，已由总指挥审阅）
- 提交：`1f974f5`（`Makefile`、`src/common/rb_vcn_fw.h`、`tools/hosttest/vcn_fw_test.c`、
  `tools/hosttest/hosttest.c`、`tools/vcn_fw_gen.py`、`src/plugin/kern_start.cpp`、
  `docs/JOURNAL.md`）
- 计划：`docs/local/vcn-plan.md`；Phase 0 验收：`docs/local/vcn-p0-acceptance.md`

## 2. 范围核对

| 检查项 | 结果 | 证据 |
|---|---|---|
| 分支/基线 | 通过 | `wujie14-680m`，基线 `e344900`，提交 `1f974f5` |
| 未改默认行为 | 通过 | `-rbgpuvcnfw` 仅 `rbgpu_arg` 判定，未进 `rb_defaults.h`；默认不安装 hook |
| 未改 2cc stub | 通过 | `git show 1f974f5 --stat` 无对应 hunk；`kern_start.cpp` 仅新增 VCN fw 段与一行调用 |
| 未改显示/1440 合同 | 通过 | 无 `src/fbkext`、无 `rb_dscl_regs.h`、无 `rb_defaults.h` 改动 |
| 未提交用户文件/固件/产物 | 通过 | `git status` 只剩用户原有未提交文件与未提交报告；`third_party/`、`build*/` 被 gitignore |
| 无硬件写/无 sudo/无 kext 加载/无重启 | 通过 | 代码只调用 Apple `createFirmware` 造对象；无寄存器访问 |
| 未读 NootedRed/NootRX | 通过 | 无引用 |

## 3. 源码/静态证据核对

| 项 | 核对结论 |
|---|---|
| 固件来源 | `amdgpu/yellow_carp_vcn.bin`，linux-firmware commit `9a2a3333…`，575056 B，sha256 `31176d1a…ffe8cb4`；本地 `third_party/amd-fw/yellow_carp_vcn.bin`（未提交） |
| 切片 | header: size 0x8c650 / hdr_size 0x20 / ucode_size 0x8c550 / offset 0x100 / ip 3.0 / ucode_version 0x04121022；镜像 574800 B，sha256 `6a80ac3f…2b9ad41`，+0x10 `$PS1`、+0xa0 `AMD@` 已校验（总指挥可用本地文件复核） |
| `rb_vcn_fw.h` | 只读解析/校验；拒绝码 1..13 互异；仅在 OK 时写输出；hosttest 覆盖 |
| hook 点 | `AMDFirmwareDirectory::getFirmware`（符号 `__ZN20AMDFirmwareDirectory11getFirmwareE16_AMD_DEVICE_TYPEPKc` 已用 `nm` 复核存在；地址 `0xc31cab0`）；`AMDFirmware::createFirmware`（`__ZN11AMDFirmware14createFirmwareEPhjjPKc`，`0xc31cba0`）已复核 |
| 反汇编依据 | getFirmware type>8 拒绝 → putFirmware(9) 不可行；createFirmware 对象布局 name@+0/size@+8/hdr@+0xc/data@+0x10（与 Phase 0 假设一致） |
| 注入逻辑 | 仅 name=="ativvaxy_vcn3_1.dat" 命中；返回 Apple `createFirmware(image, len, 0x300, name)` 对象；未命中调用原函数；`vcnfw_hits/obj/hooked/refusal/size/on` 诊断键 |
| 构建期生成 | `tools/vcn_fw_gen.py`：文件缺失/无效 → 空 stub、退出 0；`build/plugin/gen/rb_vcn_fw_data.c` 不提交 |
| 失败安全 | 无镜像→拒绝 11；createFirmware 未解析→12；路由失败→13；均只记录不 panic |

## 4. 构建/静态验证（总指挥复核）

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；`vcn_fw` 用例 ok；无 FAIL |
| break-it | 子代理报告 §4：4 项（off/hdr 守卫、header_size 下限、`$PS1`、`AMD@`）均真实 `FAIL vcn_fw:` 后恢复 | 通过（子代理执行） |
| 无固件构建 | 移走固件后 `make plugin RELEASE=1` → 空 stub，成功 | 通过（子代理） |
| plugin 构建 | 子代理 `make plugin RELEASE=1`（dev 构建缺 `firmware/680m-vbios.rom`，是工作区缺文件） | 成功；UUID `42C19BE3-2827-37BC-AA86-7B385B50C1F5`（`build-release/out/RembrandtGPU.kext`） |
| 依赖检查 | `kmutil libraries -p` 从 SystemKernelExtensions.kc 解析数 0；Info.plist IOGraphicsFamily 计数 0 | 通过（子代理） |

## 5. 用户实机验证（待执行）

> 本阶段**尚无可验收的实机读数**。以下步骤由用户在实机执行并回报输出；
> 未完成前，按阶段门不得进入 Phase 2 / 2cc 试验。

### 5.1 构建与安装

前置：本工作区缺 `firmware/680m-vbios.rom`（gitignored）。二选一：
- 从既有备份/原树恢复 `firmware/680m-vbios.rom`（优先，保持不变），然后：

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU
kmutil libraries -p build/out/RembrandtGPU.kext | grep -c SystemKernelExtensions.kc   # 期望 0
grep -c IOGraphicsFamily src/plugin/Info.plist                                        # 期望 0
sudo tools/efi.sh install
```
- 若无法恢复 VBIOS，可使用已构建的 release 产物（不含 baked VBIOS/DMCUB 行为不同），
  但**不推荐**：`sudo RBGPU_KEXT="$PWD/build-release/out/RembrandtGPU.kext" tools/efi.sh install`
  （UUID `42C19BE3-2827-37BC-AA86-7B385B50C1F5`）。

### 5.2 武装与采集（重启后）

```sh
sudo tools/efi.sh bootarg add -rbgpuvcnfw
# 重启，等待约 10 秒
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'      # 确认 token 在
/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "vcnfw"'
/usr/bin/log show --last boot --predicate 'eventMessage CONTAINS "ativvaxy_vcn3_1"'
ioreg -rl -c RembrandtGPU | grep -E 'vcnfw_|rbgpu-boot'
ioreg -rl -c AMDRadeonX6000_AMDVCN3HWEngine | grep -c IORegistryEntryName   # 历史基线 2
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

### 5.3 预期读数表（判读）

| 读数 | 期望 | 失败判读 |
|---|---|---|
| `vcnfw_on` | 1 | 0 → token 未生效/boot 未武装 |
| `vcnfw_hooked` | 1 | 0 → 看 `vcnfw_refusal`（11 无镜像 / 12 createFirmware 未解析 / 13 路由失败） |
| `vcnfw_size` | 574800 | 0 → 装到了空 stub 构建 |
| `vcnfw_hits` | >0 | 0 → Apple 未查询该名字（记录 `type`） |
| `log` 中两条 `ativvaxy_vcn3_1.dat not found/Unable to get` | 不再出现 | 仍出现 → 看 refusal/hooked |
| `AMDVCN3HWEngine` 实例 | 2（与历史一致） | 变 0 → 回滚 |
| 1440 合同读数 | 正常（`RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0` 等） | 异常 → 立即回滚 |
| 图形加速/Metal | 正常 | 异常 → 立即回滚 |

### 5.4 回滚

```sh
sudo tools/efi.sh bootarg remove -rbgpuvcnfw
# 重启；token 关闭时 hook 根本不安装，无需换回旧 kext
```
若 EFI 异常：`sudo tools/efi.sh restore`；必要时 OpenCore 救援/重装上一验证 UUID。
**验证完成后请移除临时 token `-rbgpuvcnfw` 并重启。**

## 6. 风险与遗留

- PSP 是否接受 Linux 签名镜像未证，需 5.2 的实机读数。
- `firmware/680m-vbios.rom` 缺失导致 dev 构建失败，需用户恢复（或接受 release 构建风险）。
- 2cc stub 与 `-rbgpuhevc` 本阶段未动，等固件加载证据后再分别 A/B。
- `AMDFirmwareDirectory::getFirmware` 首字节/hook 依据来自 25G429；其他版本未验（route 失败会拒绝 13）。

## 7. 结论

- **静态/构建验收通过**：代码范围、固件来源与校验、hook 依据、hosttest、break-it、构建与依赖检查均符合要求。
- **Phase 1 未完全验收**：缺少用户实机证据（`vcnfw_hits>0`、两条日志消失、VCN 引擎实例不变、显示/加速不回退）。
  用户回报 5.2 输出后，总指挥补签本报告并把 Phase 1 标记为完成。

签名：Particle-1（总指挥） 日期：2026-12-30（静态/构建部分）
