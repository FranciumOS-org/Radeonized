# VCN Phase 1 最终验收报告（固件加载）— 通过

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。
> 验收日期：2026-12-31。最终证据提交：`vcn-p1p` `381fcfb`；检查 `vcn-p1q` `72966ef`。
> 结论：**Phase 1（固件准备 + 注入 + PSP 加载）验收通过。** 允许进入 Phase 2/3 验证（Apple 栈路线）。

## 1. 验收对象

- `docs/local/vcn-p1q-boot-check-report.md`（子代理 vcn-p1q，JOURNAL `72966ef`）
- 实现链：`vcn-p1`（`1f974f5` 固件切片+注入）→ `vcn-p1c/p1d/p1e/p1f/p1g`（实机验证与对照）
  → `vcn-p1j`（`9076087` PSP 只读探针）→ `vcn-p1o`（根因：X6800 偏移）→ `vcn-p1p`（`381fcfb` 修正）
- 实机 boot：插件 UUID `466C88CF-157F-31F3-B6A9-37C8BBE0E239`，boot-args 含
  `-rbgpupspstat -rbgpuvcnfw`，`kern.boottime` 2026-12-31 16:39:46。

## 2. Phase 1 交付核对

| 验收项 | 结果 | 证据 |
|---|---|---|
| 固件获取/切片/校验 | 通过 | `amdgpu/yellow_carp_vcn.bin`（linux-firmware 固定 commit），切片 574800 B，`$PS1`/`AMD@` 校验；hosttest `vcn_fw` |
| Apple 栈注入（opt-in、默认关） | 通过 | `-rbgpuvcnfw` hook `AMDFirmwareDirectory::getFirmware`；`vcnfw_on=1 hooked=1 hits=1 refusal=0 size=574800` |
| 固件进入 PSP 加载列表 | 通过 | `pspnp_in_count=16`、`pspnp_in_ok14=1`、`pspnp_in_size14=574800`、`pspnp_in_status14=2` |
| PSP 接受/加载 VCN0 | **通过** | `pspnp_out_status14=0`（PSP 响应成功）且 `pspstat_status=0`、`pspstat_entry_ok=1`、`pspstat_loaded=1`、`pspstat_verdict=1`；37 次采样稳定；旧偏移对照键全 0 |
| 旧偏移误读清理 | 通过 | `pspstat_old_count/old_status14/old_status42=0`；X6800 偏移已生效（`pspinit_post_count=16`、`pspinit_verdict=1`） |
| 注入未破坏显示/加速 | 通过 | `RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`；VCN 实例计数与基线一致 |
| 历史硬件状态 | 通过（符合预期） | VCN 寄存器块仍全 1（引擎未上电/未初始化，属 Phase 2/3，不是 Phase 1 失败）；`pspstat_vcn1_*` NO_ENTRY 是单实例正常 |

## 3. 结论边界

- 已证：**PSP 接受了我们注入的 VCN0 固件（status 0 = completion response success）**，
  固件加载路径（Apple 栈、路线 A）打通。
- 未证：VCN 引擎上电、ring/命令队列、解码/编码帧输出、VideoToolbox 选取硬件——
  这些属于后续阶段，本文不声称。
- 检查报告（p1q）的判读与总指挥独立复核一致；其建议的“X6800 静态复核清单”
  （`build/re/hwlibs.dis` 重生成、`psp_np_fw_load`/`getFirmware` 链、TTL/SW init、engine 字段）
  列为 Phase 2/3 前置项，不阻塞本验收。

## 4. 遗留与下一步（进入 Phase 2/3 验证，Apple 栈路线）

1. X6800 静态复核（重生成 `build/re/hwlibs.dis`，复核 p1i 等基于 X6000 的结论）。
2. 只读触发一次 H.264 解码会话，观察 VCN 寄存器是否离开全 1（引擎上电）；
   保留 `-rbgpuvcnstat` 采样。
3. 以默认关闭的 opt-in token 试点关闭 2cc stub（`kern_start.cpp:5651-5659`、`26047-26056`），
   验证 EncChannel `allocateMemoryResources`。
4. 在固件加载成立前提下重试 `-rbgpuhevc` 的 HEVC hardware session（此前 -12903）。
5. VideoToolbox / AppleGVA 选取与 `IODVDBundleName` 核对（Phase 4）。

## 5. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
