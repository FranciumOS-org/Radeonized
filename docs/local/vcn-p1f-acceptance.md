# VCN Phase 1f 验收报告（vcn-p1f）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `98f262a`，提交 `480c1e3`。
> 日期：2026-12-30。结论：**实现/构建验收通过**；实机读数待用户采集后补签。

## 1. 验收对象

- 报告：`docs/local/vcn-p1f-report.md`（不提交）
- 提交：`480c1e3`（`src/common/rb_vcn_stat.h`、`src/plugin/kern_start.cpp`、
  `tools/hosttest/vcn_stat_test.c`、`tools/hosttest/hosttest.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 | 证据 |
|---|---|---|
| 只读、无写 | 通过 | 新增读仅 `g_hw.rreg`（GC `GB_ADDR_CONFIG`、VCN base[0] 两个寄存器）；无 `wreg` |
| opt-in 默认关 | 通过 | 仍只在 `-rbgpuvcnstat` 下采样；未改 `rb_defaults.h` |
| 未改 2cc / hevc / 显示路径 | 通过 | `git show --stat 480c1e3` 无相关 hunk |
| 对照地址有依据 | 通过 | GC seg0 0x1260 + `GB_ADDR_CONFIG` 0x13de → dword 0x263e（`kern_start.cpp` 既有写法）；VCN base[0]=0x7800 的 0x7880/0x7804；hosttest 断言 |
| 未提交用户文件/产物 | 通过 | git status 仅用户原有文件与未提交报告 |

## 3. 静态/构建验证（总指挥复核）

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；`vcn_stat` 新增用例 ok；无 FAIL/error |
| break-it | 子代理报告：`ctl_alive` 恒真 3 FAIL、`BASE0_DW` 改错 3 FAIL，恢复后过 | 通过（子代理） |
| plugin 构建 | `make plugin` | UUID `562A15E7-75BC-30A2-81CC-335ED89A0229`（与总指挥 `dwarfdump` 复核一致） |
| 依赖/plist | `kmutil libraries` 0、`IOGraphicsFamily` 0 | 通过（子代理） |

## 4. 用户实机采集步骤（待执行，只读）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnstat          # 保留 -rbgpuvcnfw
# 重启，等 10 秒
sysctl -n kern.boottime
kmutil showloaded | grep -i com.rembrandtgpu          # 期望 562A15E7-…
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(vcnst_[a-z0-9]+|vcnfw_[a-z]+)" ?= ?[0-9]+' | sort -u
sleep 4
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"vcnst_(samples|verdict)" ?= ?[0-9]+'
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：

- `vcnst_ctl_gbaddr` 应约 `0x242`（十进制 578）——同一采样阳性对照；若为 `0xFFFFFFFF` 或 `vcnst_verdict=6`（CTL_DEAD），本次 VCN 读数无效。
- `vcnst_b0_status`/`vcnst_b0_power`：VCN base[0]=0x7800 的同类寄存器；与 base[1] 对照判断是否 base 选错。
- 若对照正常且 base[0]/base[1] 均全 1 → 整块无应答（power-gate/未初始化最可能；PSP 接受与否仍需直读交叉验证）。
- 若 base[0] 有非全 1 值而 base[1] 全 1 → 重审 base 选择。
- 1440 合同必须保持：`RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`。

回滚：`sudo tools/efi.sh bootarg remove -rbgpuvcnstat`（及 `-rbgpuvcnfw`）后重启。

## 5. 结论

- **实现/构建验收通过**；硬件侧结论待用户 §4 读数后补签。阶段门不放开。

签名：Particle-1（总指挥） 日期：2026-12-30（静态/构建部分）
