# VCN Phase 1p 验收报告（vcn-p1p）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `e289e94`，提交 `381fcfb`。
> 日期：2026-12-31。结论：**实现/构建验收通过**；实机重测待用户采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p1p-report.md`（不提交）
- 提交：`381fcfb`（`src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、
  `tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md`）

## 2. 变更核对（对应 vcn-p1o 根因）

| 常量 | 旧（X6000） | 新（X6800） |
|---|---|---|
| COUNT_OFF | 0x34a0 | 0x3450 |
| INIT_FLAGS_OFF | 0x34a4 | 0x3454 |
| REC_BASE | 0xb58 | 0xb08（id14=0x101c、id42=0x1b0c） |
| SLOT_BASE | 0x2b28 | 0x2ad8 |
| LIST_BASE | 0x2c08 | 0x2bb8 |
| SNAP_SPAN | 0x34a4 | 0x3454 |

新增旧偏移对照键 `pspstat_old_count/old_status14/old_status42`（期望为 0）。

## 3. 验证（总指挥复核）

| 检查 | 结果 |
|---|---|
| 只读、无 mailbox/寄存器写 | 通过（仅偏移常量与对照读取） |
| opt-in 默认关 | 通过（未改 `rb_defaults.h`） |
| hosttest | `hosttest: all passed`；56 条 pspstat 用例 |
| break-it | 子代理：恢复旧偏移产生 11 条真实 `FAIL pspstat`，`error:` 0；恢复后通过 |
| plugin UUID | `466C88CF-157F-31F3-B6A9-37C8BBE0E239`（与 `dwarfdump` 一致） |
| 依赖/plist | 子代理：`kmutil libraries` 0、`IOGraphicsFamily` 0 |
| 未改 2cc/hevc/显示路径 | 通过 |

## 4. 用户实机采集步骤（待执行，只读）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启，等 10 秒
kmutil showloaded | grep -i com.rembrandtgpu          # 期望 466C88CF-…
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspinit_[a-z0-9_]+|pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：

- 期望 `pspinit_post_count=16`、`pspinit_post_status14=2`、`pspinit_verdict=1`、
  `pspnp_in_count=16`、`pspnp_in_ok14=1`、`pspnp_in_size14=574800`；旧偏移对照键应为 0；
- `pspstat_verdict` 可能 1（LOADED）/2/3/5；`pspnp_out_status14` 给出加载后状态；
- 1440 合同必须保持。

回滚：`sudo tools/efi.sh bootarg remove -rbgpuvcnfw -rbgpupspstat` 后重启。

## 5. 结论

- **实现/构建验收通过**；实机读数待用户 §4 后补签。阶段门不放开。
- 遗留：vcn-p1i 及更早基于 X6000 的静态结论需按 X6800 复核（下一批任务）。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
