# VCN Phase 1d 验收报告（vcn-p1d）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `a26aa2a`，
> 子代理提交 `5039c11`。日期：2026-12-30。
> 结论：**实现/构建验收通过**；硬件侧只读读数待用户按 §4 采集后补签。

## 1. 验收对象

- 报告：`docs/local/vcn-p1d-report.md`（不提交）
- 提交：`5039c11`（`Makefile`、`src/common/rb_vcn_stat.h`、`src/common/rb_discovery.h`、
  `src/plugin/kern_start.cpp`、`tools/hosttest/vcn_stat_test.c`、
  `tools/hosttest/hosttest.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 | 证据 |
|---|---|---|
| 只读、无硬件写 | 通过 | `kern_start.cpp` 新块只有 `g_hw.rreg(...)` 6 次；无 `wreg` |
| opt-in、默认关 | 通过 | `-rbgpuvcnstat` 仅 `rbgpu_arg` 判定；不在 `rb_defaults.h`；`rbgpu_stock()` 排除 |
| 未改 2cc / `-rbgpuhevc` / 显示路径 | 通过 | `git show --stat 5039c11` 无相关 hunk |
| 基址有证据 | 通过 | `tests/data/rembrandt-680m-tufa15.bin`：`UVD/VCN 12 0 3.1.1.0 0x7800 0x7e00 0x2403000`；`rb_disc_reg` 语义核对；hosttest 断言 base[1]=0x7e00、`mmUVD_STATUS`=0x7e80 |
| 边界检查 | 通过 | `mmio_len` 比较；`rb_vcn_stat_dw` 溢出检查；拒绝码 1/2/3 |
| 未提交用户文件/固件/产物 | 通过 | git status 仅用户原有文件与未提交报告 |

## 3. 构建/静态验证（总指挥复核）

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；`vcn_stat` 用例 ok；无 FAIL/error |
| break-it | 子代理报告 §4：busy 分支、VCPU_REPORT shift、base 常量 3 项，均真实 `FAIL vcn_stat:` 后恢复 | 通过（子代理） |
| plugin 构建 | `make plugin` | UUID `8888C201-320D-3D17-B2A5-CB273C9557AF`（`build/out/RembrandtGPU.kext`），与总指挥 `dwarfdump` 复核一致 |
| 依赖/plist | 子代理 `kmutil libraries -p` 0、`IOGraphicsFamily` 0 | 通过 |

## 4. 用户实机采集步骤（待执行，只读）

前置：保留 `-rbgpuvcnfw`（否则固件注入不发生）。

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpuvcnstat
# 重启，等 10 秒
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnstat'
nvram rbgpu-boot; nvram rbgpu-safe
kmutil showloaded | grep -i com.rembrandtgpu        # 期望 8888C201-…
ioreg -rl -c RembrandtGPUPeer | \
  grep -aoE '"(vcnst_[a-z]+|vcnfw_[a-z]+|armed|arm_why|hwlibs_gate_ok)" ?= ?[0-9]+' | sort -u
# 隔 4 秒再读 vcnst_samples，应增加（约 +2）
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"vcnst_(samples|status|power|vcpucntl|mastint|softrst|verdict|refusal|wait|base)" ?= ?[0-9]+'
ioreg -l -w0 -c IOKitDiagnostics | tr ',' '\n' | grep -E 'AMDRadeonX6000_AMDVCN'
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读要点（详见报告 §5.4）：

- `vcnst_on=1`、`vcnst_refusal=0`、`vcnst_wait=0`、`vcnst_base=32256`、`vcnst_samples` 递增为采样器正常。
- `vcnst_verdict=4`（`vcnst_status & 0x7 == 0x2`，`UVD_STATUS__IDLE`）且 `vcnst_vcpucntl`
  `CLK_EN=1 / BLK_RST=0` → VCPU 已起动/响应（Linux `vcn_v3_0_start` 判据）。
- `verdict=2`（OFF）可能只是 Apple 懒加载 VCN，不能单独当 PSP 拒绝；`1` 全 1 不可读；`3` BUSY 需再采样。
- 1440 合同与 VCN 实例计数（2/2/3/2）不得回退。
- 读数只代表寄存器状态，不是解码/视觉成功。

回滚：`sudo tools/efi.sh bootarg remove -rbgpuvcnstat`（需要时同时移除 `-rbgpuvcnfw`）后重启。

## 5. 结论

- **实现与构建验收通过**；Phase 1 的硬件侧证据仍待用户 §4 输出后由总指挥补签。
- 未通过前不进入 Phase 2 / 2cc 试验。

签名：Particle-1（总指挥） 日期：2026-12-30（静态/构建部分）
