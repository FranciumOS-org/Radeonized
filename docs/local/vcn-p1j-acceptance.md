# VCN Phase 1j 验收报告（vcn-p1j）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `18be831`，提交 `9076087`。
> 日期：2026-12-31。结论：**实现/构建验收通过**；PSP 加载状态实机读数待用户采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p1j-report.md`（不提交）
- 提交：`9076087`（`Makefile`、`src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、
  `tools/hosttest/pspstat_test.c`、`tools/hosttest/hosttest.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 | 证据 |
|---|---|---|
| 只读、不写 mailbox/寄存器 | 通过 | 反汇编确认 `psp_get_firmware_load_status` 的等待路径会写状态/释放槽 → 未调用；只读 `psp+0xb58+0x64*(id-1)`、`psp+0x2b28+id*4`、`psp+0x2c08` 列表字段 |
| PSP 指针来源 | 通过 | 既有 `hooked_psp_np_fw_load`/`hooked_psp_hw_init` 从 `rdi` 捕获；kalloc 区间校验；拒绝码 |
| opt-in 默认关 | 通过 | `-rbgpupspstat` 不在 `rb_defaults.h`；未改默认行为 |
| 未改 2cc/hevc/显示路径 | 通过 | `git show --stat 9076087` 无相关 hunk |
| 未提交用户文件/产物 | 通过 | git status 仅用户原有文件与未提交报告 |

## 3. 静态/构建验证（总指挥复核）

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | `hosttest: all passed`；`pspstat` 用例 ok；无 FAIL/error |
| break-it | 子代理报告：9 项（含 id 上界、entry_ok 门限、PENDING 分支等）真实 FAIL 后恢复 | 通过（子代理） |
| plugin 构建 | `make plugin` | UUID `2CA302B6-EC41-3189-911F-A358AA5891E0`（与总指挥 `dwarfdump` 一致） |
| 依赖/plist | `kmutil libraries` 0、`IOGraphicsFamily` 0 | 通过（子代理） |

## 4. 用户实机采集步骤（待执行，只读）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpupspstat -rbgpuvcnfw    # -rbgpuvcnstat 可选
# 重启，等 10 秒
kmutil showloaded | grep -i com.rembrandtgpu                # 期望 2CA302B6-…
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspstat_[a-z0-9_]+|vcnfw_[a-z]+)" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读（报告 §5.3）：

- `pspstat_on=1`、`pspstat_refusal=0`、`pspstat_wait=0`、`pspstat_calls>=1` 为采样正常；
- `pspstat_entry_ok=1`（PSP 列表中有 id 14）且 `pspstat_status=0` 且 `pspstat_loaded=1` →
  **PSP 报告 VCN0 固件已加载**（最强证据）；`verdict=1`。
- `entry_ok=1, status=2`（PENDING）→ 未加载，不能当成功；`status=4` → 拒绝/不支持；
  `calls>=1, entry_ok=0` → 列表无 VCN 条目（追查注入/SW init）。
- `pspstat_vcn1_*` 同判读；指针键已脱敏，`0/1` 不是地址。
- 1440 合同必须保持。

回滚：`sudo tools/efi.sh bootarg remove -rbgpupspstat`（及 `-rbgpuvcnfw`、`-rbgpuvcnstat`）后重启。

## 5. 结论

- **实现/构建验收通过**；PSP 是否接受/加载 VCN 的实机判定待用户 §4 读数后补签。阶段门不放开。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
