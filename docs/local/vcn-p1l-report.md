# VCN Phase 1l 报告：`_psp_np_fw_load` 入口/出口只读快照（vcn-p1l）

> 分支 `wujie14-680m`，基线 HEAD `3f4c9b8`（`git rev-parse --short HEAD`）。
> 只读实现，无 mailbox/寄存器写；子代理未 sudo、未装/卸 kext、未改 boot-args、
> 未重启、未 push、未改 main、未读 NootedRed/NootRX、未提交 `docs/local`/用户文件。

## 1. 任务与阶段

- 阶段：VCN Phase 1l（解决 vcn-p1k 的 `count=0 但 status=0` 矛盾）
- 基线提交：`3f4c9b8`
- 分支：`wujie14-680m`
- 文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`vcn-p1i/p1j/p1k` 报告

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_pspstat.h` | 新增 `rb_pspstat_snap_t`、`RB_PSPSTAT_SNAP_SPAN`、有界读取 `rb_pspstat_rd32_bounded` / `rb_pspstat_snap_id` / `rb_pspstat_snap_scan`，新拒绝码 `E_SPAN=4`、`E_ARG=5` | 否 |
| `src/plugin/kern_start.cpp` | `hooked_psp_np_fw_load` 入口/出口调用 `rbgpu_pspnp_snapshot()`；仅当 `-rbgpupspstat && !rbgpu_stock()` 时发布 `pspnp_in_*`/`pspnp_out_*`；`rbgpu_pspnp_publish()` | 否（只读 dword） |
| `tools/hosttest/pspstat_test.c` | 新增快照扫描/守卫用例 12 条 | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1l` 条目 | 否 |

未改 Makefile（测试文件已存在列表）、2cc、`-rbgpuh evc`、显示路径、默认表。

## 3. 实现说明

### 3.1 快照时机与寄存器/指针来源

- 既有 hook `hooked_psp_np_fw_load(void *psp_buf)`（`kern_start.cpp:1584`）在调用
  `orig_psp_np_fw_load(psp_buf)` 前后已捕获 `psp_buf` 到 `g_pspstat_obj`；该函数只有
  一个参数，即 PSP 对象指针（p1j/p1k 静态反汇编确认 `_psp_np_fw_load` 的 `psp` 为
  `%rdi`/首个参数）。
- 入口快照：在 `orig_psp_np_fw_load` **调用前**；出口快照：在原函数 **返回后**。
  两次都读同一个 `psp_buf`，因此反映该次 load 调用前后列表与状态记录的变化。
- 判读意义：
  - `in_count>0 && in_ok14=1 && out_status14=0` → 列表在 load 前已含 VCN0，且本次
    调用把状态置 0（成功提交），强烈指向此前 p1k 采样对象/时机问题。
  - `in_count=0` → 这次 load 入口列表为空，原函数走 `0xc2c1483` 早退，未给 PSP 提交；
    VCN 注册问题在更早的 TTL→`psp_np_fw_init` 环节。
  - `in_count>0 && !in_ok14` → 列表有内容但无 VCN0，说明 VCN 未注册进 PSP 列表。

### 3.2 offset 证据（沿用 p1j/p1k 静态结论）

- `psp+0x34a0`：列表计数（`_psp_np_fw_init` 唯一写入 `0xc2c0ac4`）。
- `psp+0x2c08` 步长 `0x28`，ID 在 `+0x04`、指针在 `+0x10`、size 在 `+0x18`
  （`_psp_np_fw_load` `0xc2c14e7`/`0xc2c15d5`/`0xc2c15d9`）。
- 状态记录 `psp+0xb58+0x64*(id-1)`（id14 `0x106c`、id42 `0x1b5c`）。
- 列表容量 `0x37` 条；`RB_PSPSTAT_SNAP_SPAN = 0x34a4`（最大读取 offset 上界）。

### 3.3 守卫（拒绝给码，绝不越界解引用）

- 指针：`rb_pspstat_ptr_ok(psp)`（kalloc 区间 `0xffffff8000000000..0xfffffffffff00000`）；
  不满足 → `pspnp_*_refusal=1 (E_NO_PSP)`，不读任何字段。
- 跨度：`rb_pspstat_rd32_bounded` 每次读取检查 `off <= span && span-off >= 4`；
  越界 → `E_SPAN=4`，不读。
- 计数：`count > 0x37` → `E_COUNT=3`，保留 `count` 原值发布，不扫描条目。
- 空指针参数 → `E_ARG=5`。

### 3.4 诊断键（与 `-rbgpupspstat` 同门控，默认关闭时不发布）

`pspnp_<in|out>_refusal`、`_count`、`_ok14`、`_size14`、`_status14`、`_ok42`、
`_size42`、`_status42`（共 16 键）。门控条件：
`rbgpu_arg("-rbgpupspstat") && !rbgpu_stock()`；未加 token 时 hook 行为与之前完全一致。

判读表：

| in_count | in_ok14 | in_status14 | out_status14 | 判读 |
|---|---|---|---|---|
| >0 | 1 | 2 | 0 | 列表已含 VCN0 且本次提交成功 → PSP 接受 |
| >0 | 1 | 2 | 4 | 列表含 VCN0，PSP 返回不支持 |
| >0 | 0 | any | any | 列表有条目但无 VCN0 → 更早注册缺失 |
| 0 | 0 | 0 | 0 | 入口即空列表（本次 load 早退），与 p1k 一致 |
| refusal≠0 | - | - | - | 指针/计数/跨度被拒，不构成结论 |

## 4. 构建与静态验证

| 检查 | 命令 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 全过（含 `pspstat` 42+ 条新用例，0 FAIL） |
| break-it 1 | `rb_pspstat_snap_scan` 注释掉 count>0x37 检查 | 2 FAIL（`count above 0x37 refused...`、`refused count scans no entries`），恢复后过 |
| break-it 2 | `rb_pspstat_rd32_bounded` 去掉 span 检查 | 编译先被 `-Werror` 截获（unused span）；改用 `(void)span` 后 1 FAIL（`span shorter than the count dword...`），恢复后过；全程 grep `error:` |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功 |
| UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `579DB68F-C281-3259-82B3-BFBF55E42043` |
| 解析检查 | `kmutil libraries -p build/out/RembrandtGPU.kext \| grep -c SystemKernelExtensions.kc` | 0 |
| Info.plist | `grep -c IOGraphicsFamily src/plugin/Info.plist` | 0 |

## 5. 实机/用户验证

用户步骤（本子代理未执行）：

```sh
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnfw -rbgpupspstat
# 重启
ioreg -rl -c RembrandtGPUPeer | grep -aoE '"(pspnp_[a-z0-9_]+|pspstat_[a-z0-9_]+)" ?= ?[0-9]+'
# 按 §3.4 表判读
sudo tools/efi.sh bootarg remove -rbgpuvcnfw -rbgpupspstat   # 回滚后再重启
```

未验证项：实机 `pspnp_in_*`/`pspnp_out_*` 读数（待用户 boot）。

## 6. 风险与遗留

- 未闭合：VCN 是否进入 PSP 列表仍待实机读数；若 `in_count=0`，下一步为 p1k 方案 3
  （hook `_psp_np_fw_init` 记录入参 count / 源列表）。
- 回滚：移除 token 即不发布键；代码改动可 revert 本次提交。
- `-rbgpupspstat` 未加时零行为变化。

## 7. 子代理结论

- 达成阶段目标：实现只读入口/出口快照、守卫、hosttest 与 break-it、plugin 构建。
- 是否可进入下一阶段：待用户按步骤实机采集一次 `pspnp_*` 读数后判定。
- 签名/日期：vcn-p1l，2026-12-31。
