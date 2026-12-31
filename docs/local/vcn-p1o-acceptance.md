# VCN Phase 1o 检查验收报告（vcn-p1o）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `6900deb`，检查提交 `af96558`。
> 日期：2026-12-31。结论：**检查报告验收通过；根因已证——反汇编取自未加载的 X6000HWLibs，真实加载为 X6800HWLibs，PSP 对象偏移整体 −0x50；p1k/p1m/p1n 的“空列表/未 init”结论撤回。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`af96558` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过 |
| 未做硬件访问/未 sudo/未重启 | 通过（只读解压到临时目录） |

## 2. 根因核对（总指挥验证）

- `kmutil showloaded` 本机加载 `com.apple.kext.AMDRadeonX6800HWLibs`
  （UUID `C3C1D191-CC3D-38F3-BBBE-2F99B74FE0F1`），未加载 X6000HWLibs；
  插件本身以 X6800HWLibs 为目标（`kern_start.cpp:163,199`）。
- 但 `build/re/hwlibs.dis` 来自 `AMDRadeonX6000HWLibs`（UUID `F8070234…`）→ 从 VCN 研究开始
  静态引用错 kext。
- 只读解压 X6800 后：`_psp_np_fw_init` = 0x125a5c0c，偏移比 X6000 整体 −0x50：
  count 0x3450、列表 0x2bb8、状态 0xb08（id14=0x101c、id42=0x1b0c）、flags 0x3454、槽 0x2ad8。
- 读数自洽解释：`arg_count=16`、`ret=0`、`same_obj=1` → 原函数在 X6800 上正确写了 16 条、
  状态写 2；探针按 X6000 偏移读到的是别处 0 → 所有 `pspstat_*`/`pspnp_*`/`pspinit_post_*` 的 0
  均为错偏移造成，不是 PSP 行为。
- 撤回：p1k/p1m/p1n 的“列表为空 / init 未运行 / status=0=未初始化”结论全部撤回。
  `pspinit` 已证：init 确实以 count=16 执行且返回成功；PSP 是否接受 VCN 仍 UNKNOWN。

## 3. 结论与下一步

- **检查报告验收通过**（根因已证，证据链完整）。
- 下一步 `vcn-p1p`（必要修正）：以 X6800 为权威重取常量并更新 `src/common/rb_pspstat.h`
  （COUNT 0x3450、LIST 0x2bb8、REC 0xb08、SLOT 0x2ad8、flags 0x3454；hosttest 断言 id14=0x101c、
  id42=0x1b0c），构建/安装/重启后重读 `pspinit_*`/`pspnp_*`/`pspstat_*`；
  判据：`pspinit_post_count=16`、`pspinit_post_status14=2`、`pspinit_verdict=1`、
  `pspnp_in_count=16`；随后 `pspstat_verdict` 可能为 1（LOADED）或 2/3 等。
- 同时应复核 vcn-p1i 等基于 X6000 的静态结论是否受同源影响（至少在 p1p 报告里注明需重做）。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
