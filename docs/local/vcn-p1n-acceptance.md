# VCN Phase 1n 验收报告（vcn-p1n）— 静态/构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `159632f`，提交 `5be3fae`。
> 日期：2026-12-31。结论：**实现/构建验收通过**；实机 `pspinit_*` 读数待用户采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p1n-report.md`（不提交）
- 提交：`5be3fae`（`src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、
  `tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 |
|---|---|
| 只读 hook、无 mailbox/寄存器写 | 通过：`_psp_np_fw_init` wrapper 调原函数后读 `psp+0x34a0`/列表/状态；不调用 Apple 状态函数 |
| 门控 | 通过：仅 `-rbgpupspstat && !rbgpu_stock()` 发布 `pspinit_*` |
| 参数/偏移证据 | 通过：rdi=psp、rsi=entries、edx=count |
| `0x280001`/`0x200001` 解释 | 通过：是 IPI 包装函数 bool true 的 AL=1 + 高位残留，非错误；真实 `_psp_hw_init`/`_psp_sw_init` 返回 0 成功 |
| 未改 2cc/hevc/显示路径/默认表 | 通过 |
| 未提交用户文件/产物 | 通过 |

## 3. 验证（总指挥复核）

| 检查 | 结果 |
|---|---|
| hosttest | `hosttest: all passed`；pspstat 用例 ok（52 条） |
| break-it | 子代理：2 项真实 FAIL 后恢复 |
| plugin UUID | `74F859AC-639B-33C3-AABB-F7345A78B517`（与 `dwarfdump` 一致） |
| 依赖/plist | 子代理：`kmutil libraries` 0、`IOGraphicsFamily` 0 |

## 4. 用户实机采集步骤（待执行，只读）

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启，等 10 秒
kmutil showloaded | grep -i com.rembrandtgpu          # 期望 74F859AC-…
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspinit_[a-z0-9_]+|pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读（报告 §4.1）：

- `pspinit_calls=0` → `_psp_np_fw_init` 未执行（解释 `pspnp_in_count=0`/status=0）；
- `pspinit_calls>=1`、`pspinit_arg_count`（入参计数）、`pspinit_post_count`（写后 `psp+0x34a0`）、
  `pspinit_post_status14`（2 表示 init 已写状态）、`pspinit_same_obj`（0 表示与 `g_pspstat_obj` 不同对象）；
- `pspinit_post_ok14=1`、`pspinit_post_status14=2` 后需再等下一次 `pspnp` 快照（或读取 `pspstat_*`）判断加载；
- 1440 合同必须保持。

回滚：`sudo tools/efi.sh bootarg remove -rbgpuvcnfw -rbgpupspstat` 后重启。

## 5. 结论

- **实现/构建验收通过**；实机判定待用户 §4 读数后补签。阶段门不放开。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
