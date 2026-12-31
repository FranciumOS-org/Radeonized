# VCN Phase 1l 验收报告（vcn-p1l）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `3f4c9b8`，提交 `84e7956`。
> 日期：2026-12-31。结论：**实现/构建验收通过**；实机 `pspnp_*` 读数待用户采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p1l-report.md`（不提交）
- 提交：`84e7956`（`src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、
  `tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 |
|---|---|
| 只读快照、不写 mailbox/寄存器 | 通过：在 `hooked_psp_np_fw_load` 调用原函数前/后各读一次列表/状态字段 |
| 指针/计数/跨度校验 | 通过：`rb_pspstat_ptr_ok` + count ≤ 0x37 + span 守卫，拒绝码 E_NO_PSP/E_SPAN/E_COUNT/E_ARG |
| 门控 | 通过：仅 `-rbgpupspstat && !rbgpu_stock()` 发布 `pspnp_*`；默认行为不变 |
| 未改 2cc/hevc/显示路径 | 通过 |
| 未提交用户文件/产物 | 通过 |

## 3. 验证（总指挥复核）

| 检查 | 结果 |
|---|---|
| hosttest | `hosttest: all passed`；pspstat/pspnp 新用例 ok |
| break-it | 子代理：count 守卫 2 FAIL、span 守卫 1 FAIL（`-Werror` 截获后重做），恢复后过 |
| plugin UUID | `579DB68F-C281-3259-82B3-BFBF55E42043`（与 `dwarfdump` 一致） |
| 依赖/plist | 子代理：`kmutil libraries` 0、`IOGraphicsFamily` 0 |

## 4. 用户实机采集步骤（待执行，只读）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启，等 10 秒
kmutil showloaded | grep -i com.rembrandtgpu          # 期望 579DB68F-…
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：

- `pspnp_in_refusal=0`、`pspnp_in_count>0`、`pspnp_in_ok14=1`、`pspnp_in_size14=574800` →
  `_psp_np_fw_load` 进入时 VCN 条目在列表里（证明注入的固件进入过 PSP 加载列表）；
- 出口 `pspnp_out_count`？（若被清空）与 `pspnp_out_status14` 给出加载后的状态；
- 若 `in_count=0` 且 `in_ok14=0` → 进入加载器时列表为空（与 `calls=1` 的返回一致），
  下一步 hook `_psp_np_fw_init` 记录入参/源列表；
- 1440 合同必须保持。

回滚：`sudo tools/efi.sh bootarg remove -rbgpupspstat`（及 `-rbgpuvcnfw`）后重启。

## 5. 结论

- **实现/构建验收通过**；实机判定待用户 §4 读数后补签。阶段门不放开。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
