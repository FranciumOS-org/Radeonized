# VCN Phase 1g 同采样对照 boot 检查报告（vcn-p1g）

> 只读分析。分支 `wujie14-680m`，基线 HEAD `d531ad6`（`git rev-parse --short HEAD`
> 确认）。本报告区分“用户回报（任务给定，逐字）”与“总指挥同 boot 复核（2026-12-30
> 22:5x）”。子代理未改源码/测试/Makefile，未 sudo、未装/卸 kext、未改 boot-args、
> 未重启、未 push、未改 `main`。

## 1. 任务与阶段

- 阶段：VCN Phase 1g（`-rbgpuvcnstat` 新 boot 的同采样阳性对照 + VCN base[0] 对照读数核对）
- 基线提交：`d531ad6`（`docs(local): vcn-p1f report and static acceptance`）
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p1e-boot-check-report.md`、
  `docs/local/vcn-p1f-report.md`、`docs/local/vcn-p1f-acceptance.md`、
  `docs/JOURNAL.md`（`vcn-p1e`/`vcn-p1f` 条目）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1g-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1g` 条目（单独提交） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`；未改默认行为、2cc stub、
`-rbgpuhevc`、显示路径；未做任何硬件写；未提交 `docs/local` 报告、
`tools/modeset.m`、`.vscode/`、缓存目录。

## 3. 分析

### 3.1 本次读数

用户回报（逐字要点）：插件 `562A15E7-75BC-30A2-81CC-335ED89A0229` 已装载；
`vcnst_samples` 53 -> 61 递增；`vcnst_verdict=1`；显示合同
`RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`。
用户 grep 的正则 `vcnst_[a-z0-9]+` 不含下划线，因此未匹配到
`vcnst_ctl_gbaddr` 与 `vcnst_b0_*`。

总指挥同 boot 复核（22:5x，锚定正则）：

| 键 | 值 | 含义 |
|---|---|---|
| `vcnst_ctl_gbaddr` | `578` = **0x242** | 同采样 GC `GB_ADDR_CONFIG` 阳性对照，符合历史期望值 0x242 |
| `vcnst_b0_status` | `4294967295` = **0xFFFFFFFF** | VCN base[0]=0x7800 的 `mmUVD_STATUS`，全 1 |
| `vcnst_b0_power` | `4294967295` = **0xFFFFFFFF** | VCN base[0]=0x7800 的 `mmUVD_POWER_STATUS`，全 1 |
| `vcnst_status/power/vcpucntl/mastint/softrst/addrconfig` | 全部 `4294967295` = **0xFFFFFFFF** | VCN base[1]=0x7e00 六个寄存器，全 1 |
| `vcnst_samples` | `123` | 采样器仍在运行 |
| `vcnst_verdict` | `1` | UNREADABLE（对照有效且 VCN status/power 全 1） |
| `vcnst_refusal` | `0` | 地址窗/通道无拒绝 |
| `vcnst_base` | `32256` = **0x7e00** | base[1] |
| `vcnst_wait` | `0` | 已越过 HWLibs patch 等待 |
| `vcnfw_on/hooked/hits/refusal/size` | `1/1/1/0/574800` | 固件目录 hook 返回过对象一次 |

### 3.2 阳性对照与地址核对（问题 2）

- **`vcnst_ctl_gbaddr`**：GC seg0 = `0x1260`（`src/plugin/kern_start.cpp:1777,
  24678`，既有 GC 读均为 `(0x1260 + dw) * 4`，如 `:1794-1805`），
  `GB_ADDR_CONFIG` 为 dword `0x13de`、BASE_IDX 0（`:26911-26929`，2ky 历史值
  `0x242`，`JOURNAL:16374-16405`）。绝对 dword = `0x1260 + 0x13de = 0x263e`，
  BAR5 字节偏移 = `0x263e * 4 = 0x98f8`。`rb_vcn_stat.h:57-60,174-180` 定义该地址；
  `kern_start.cpp:12402` 用 `ctl_dw * 4` 读出，`smu13HwRreg()` 在
  `kern_start.cpp:587-596` 内做 `byte_off / 4` 后调用 CGS 读访问器（`cgs+0x40`）。
  因此它与 VCN 六个寄存器走的是**同一个 `g_hw.rreg` / CGS 通道、同一采样函数、
  同一次 timer 回调**；读回 `0x242` 与历史值一致，阳性对照成立。这同时排除了
  地址算术二次乘 4、窗口拒绝、CGS 通道整体失效。
- **`vcnst_b0_*`**：discovery 表 VCN `base[0]=0x7800`、`base[1]=0x7e00`
  （`rb_vcn_stat.h:35-52`；hosttest 已断言）。`mmUVD_STATUS` offset `0x80` ->
  dword `0x7880`、字节 `0x1e200`；`mmUVD_POWER_STATUS` offset `0x04` ->
  dword `0x7804`、字节 `0x1e010`（`rb_vcn_stat.h:164-172`；
  `kern_start.cpp:12403-12404` 读、`:12416-12417` 发布）。这两个寄存器在 Linux
  是 `_BASE_IDX 1`，在 base[0] 读是**跨段对照探针**，不是 Linux 正确地址；但若
  VCN 块在 base[0] 段可应答，应能读到非全 1。实测两者仍全 1，说明不是仅
  base[1] 选错/别名。两者乘法与窗检查同前，无拒绝。

### 3.3 对 p1e 候选排序的改变（问题 1）

p1e 候选：(a) VCN 块 power-gate/未初始化；(e) PSP 未接受固件导致未上电；
(c) CGS 访问器对 VCN 有额外限制；(b) base 选错；(d) 偏移二次乘 4。

本 boot 后：

| 候选 | 更新 | 依据 |
|---|---|---|
| **(a) VCN 块当前未上电/未初始化** | **仍排第一**，并进一步集中为“整块无应答” | 同一采样 GC 对照 0x242 正常，base[1] 六个与 base[0] 两个全 1；需排除的只是 VCN 自身 |
| **(e) PSP 未接受/未加载固件，块因此未上电** | **仍并列/紧随**，无法与 (a) 区分 | 本 boot 仍无 PSP 状态读数；`vcnfw_hits=1` 只证目录查询被命中 |
| **(c) 访问路径/访问器限制** | **降级为窄版本**：通用 CGS 通道、窗口、地址算术已排除；仅剩“VCN 块特有/受电源域影响而拒绝读”的可能 | 同采样同通道 GC 正常；但未做 MM_INDEX 直读交叉验证 |
| **(b) base[1] 选错/别名** | **进一步排除** | base[0] 也全 1；且源码/discovery 均指向 base[1]=0x7e00 |
| **(d) 偏移二次乘 4** | **排除** | 同一采样 GC 地址 `(0x1260+0x13de)*4` 返回 0x242，验证了 `*4` + `/4` 约定 |

现在能下的结论：**读通道和同采样阳性对照有效；VCN 在 base[1] 与 base[0] 两个段都
不应答；不是单一段选错，也不是通用访问器/地址算术错误。** 剩下的核心问题是
VCN 块为何整体不应答：最可能是采样时未上电/未初始化；PSP 是否接受固件仍未判。

### 3.4 是否证明“VCN 未上电/未初始化”，是否证明/否定 PSP 接受固件（问题 3）

- **不构成“VCN 未上电/未初始化”的硬证明**，只是最强一致解释：全 1 说明该块在
  采样时刻没有返回有效值；是否是 power-gate、clock-gate、未初始化，还是 VCN 特有
  的访问限制，现有寄存器无法再分。
- **既不能证明也不能否定 PSP 接受/加载/校验了 VCN 固件**。`vcnfw_on=1/hooked=1/
  hits=1/refusal=0/size=574800` 只证明 Apple 在 boot 早期请求过
  `ativvaxy_vcn3_1.dat` 且插件返回了一个 574800 字节对象；没有 PSP 响应/SOS/
  firmware load 状态读数，也没有 VCN VCPU 状态可读（全 1）。
- 也不能证明 Apple 在本 boot 尝试过 VCN `initHardware`/视频会话；没有视频客户端的
  情况下 VCN 可能按需保持关闭。因此“Apple 没上电”与“固件失败导致没上电”目前
  不可区分。
- 边界：在拿到直读交叉验证、触发一次视频客户端、或 PSP 只读状态之前，不应把
  (a)/(e) 任一方写成结论；更不应把全 1 写成“PSP 拒绝”。

### 3.5 下一步最小只读方案（问题 4）

1. **保持采样器运行，做一次用户级 VideoToolbox/解码尝试（推荐先做，无新代码）**
   - 做法：播放一个本地 H.264/HEVC 视频（QuickTime/Safari 或
     `ffmpeg -hwaccel videotoolbox`，若已有），前后读全部 `vcnst_*`（含
     `vcnst_ctl_gbaddr`、`vcnst_b0_*`），确认 `samples` 递增。
   - 预期判据：若六个寄存器或 b0 键离开 0xFFFFFFFF（例如 status/power 出现 0 或
     可解码值），且 `ctl_gbaddr` 仍为 0x242 -> VCN 块在该时刻被唤醒/应答；若始终
     全 1 -> 该客户端未让 Apple 上电 VCN，或 VCN 无法应答，仍不能单独判 PSP。
   - 风险：低；但 Apple VCN 路径可能在固件注入下尝试未完成初始化，属于既有路径，
     若出现卡死按回滚重启。**不需要新代码**（只用已装载 boot）。
2. **probe/MM_INDEX 直读交叉验证（排除 VCN 特有访问限制）**
   - 做法：用只读探针对同一字节地址做一次直读：VCN `0x1fa00`（base[1] STATUS）、
     `0x1e200`（base[0] STATUS），以及阳性对照 `0x98f8`；需遵循既有 probe 规则
     （只写 `MM_INDEX`/`MM_INDEX_HI` 并恢复，不写其他寄存器）。
   - 预期判据：若直读非全 1 而 CGS 全 1 -> 访问路径/访问器问题；若直读也全 1 且
     对照正常 -> 块确实无应答，进一步排除 (c)。
   - 风险：中低（MM_INDEX 是索引寄存器写，虽为既有只读 probe 允许的写，仍需按
     项目规则）；**需要新的只读 probe 代码/工具并重新构建安装**，不是当前 boot
     内可完成。
3. **静态确认 Apple 是否/何时调用 VCN `initHardware`，以及 `-rbgpuhevc` 是否相关**
   - 做法：用已有 `build/re/AMDRadeonX6000` 与 `tools/re/` 反汇编，找
     `AMDVCN3HWEngine::initHardware` / `initializeHWEngines` 的调用点、门条件，
     核对 `-rbgpuhevc` 只影响 HEVC capability 属性还是也影响引擎启动。
   - 预期判据：若 boot 阶段无条件调用而寄存器仍全 1 -> 指向 PSP/块本身；若按需
     延迟调用 -> 先做第 1 项触发。风险：无（纯静态，无新硬件访问）；**不需要新代码**
     （只读分析）。
4. **PSP 只读状态路线（最后考虑，需新代码）**
   - 做法：从 Linux `psp_v13_0` 等头文件核对 SOS/firmware load 状态寄存器/只读
     状态位，仅在确认无副作用、无 mailbox 写的前提下增加只读采样与发布；需新的
     opt-in 只读键与批准。
   - 预期判据：若 PSP 状态显示 VCN 固件已接受/加载，则问题在 Apple 上电/初始化
     时序；若显示未加载/失败，则 PSP/固件为主要嫌疑。
   - 风险：中（PSP 寄存器可能敏感、需先证明只读安全；严禁邮件箱写）；**需要新代码**
     并需总指挥批准，不能在本 boot 内直接做。

### 3.6 对用户当前 boot 的建议（问题 5）

**建议保持当前 boot，暂不回滚。** 理由：本 boot 只读、`vcnst_refusal=0`、
采样器存活、显示合同（`RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、
`RBFBReadbackOk=1`）保持；当前 boot 是继续做第 1 项无代码触发实验的最便宜窗口。
若第 1 项触发出现不稳定，或不再需要采集，再按既有回滚路径执行（用户操作）：
`sudo tools/efi.sh bootarg remove -rbgpuvcnstat`（如不再需要固件注入再移除
`-rbgpuvcnfw`）并重启。无需为这次读数回滚。

## 4. 构建与静态验证

- 本任务无源码改动，无需运行 hosttest/break-it/重新构建；基线 HEAD `d531ad6`。
- 地址核对全部来自现有源码常量与历史 JOURNAL，未改任何文件。

## 5. 实机/用户验证

- 用户回报（同 boot）：插件 UUID 一致；`vcnst_samples` 53 -> 61；`vcnst_verdict=1`；
  显示合同三项正常。用户未回报 `vcnst_ctl_gbaddr`/`vcnst_b0_*`（其 grep 正则不含
  下划线，属查询盲区，不是读数缺失）。
- 总指挥同 boot 复核：`vcnst_ctl_gbaddr=578`（0x242）、base[1] 六寄存器全 1、
  `vcnst_b0_status`/`vcnst_b0_power` 全 1、`samples=123`、`verdict=1`、
  `refusal=0`、`vcnst_base=0x7e00`、`wait=0`、`vcnfw_*` 同前。
- 未验证项：VCN 读数的原因（电源门控 vs 固件），PSP 是否接受固件，Apple 是否调用
  VCN `initHardware`，视频客户端触发后的状态。

## 6. 风险与遗留

- 未闭合：VCN 块整体无应答的根因；PSP 接受固件问题；Apple VCN 初始化时机；
  VCN 特有访问限制（尚未 MM_INDEX 直读交叉验证）。
- 回滚路径：`sudo tools/efi.sh bootarg remove -rbgpuvcnstat`（必要时再移除
  `-rbgpuvcnfw`）后重启；用户执行。
- 需总指挥决定：是否批准第 2 项（新只读 probe 代码）或第 4 项（PSP 只读状态）；
  第 1 项可由用户在当前 boot 立即执行。

## 7. 子代理结论

- 是否达成阶段目标：是（完成 p1g 同采样对照读数的只读检查与地址核对）。
- 结论：阳性对照 `vcnst_ctl_gbaddr=0x242` 正常，base[1] 六个与 base[0] 两个 VCN
  寄存器全为 0xFFFFFFFF；**通用读路径/地址/窗口已排除，base 选择进一步排除；整块
  不应答，最可能是采样时未上电/未初始化，但 PSP 是否接受固件既未证明也未否定**。
- 下一阶段建议：保持当前 boot，先做无代码的用户级解码触发 + 前后采样；若要继续
  排除访问限制，再做 MM_INDEX 直读交叉验证（需新只读代码与批准）。
- 子代理签名/日期：vcn-p1g，2026-12-30。
