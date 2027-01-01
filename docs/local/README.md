# 本机专用修改（MECHREVO WUJIE 14 2023 / 7735H / 680M）

> 本目录只属于本地分支 `wujie14-680m`。`main` 跟随 `origin/main`，保持干净；
> 这里的提交、文档与安装步骤均不推送到远端，也不合并回 `main`。

## 1. 机器与面板

- 机型：MECHREVO WUJIE 14 2023。
- CPU：AMD Ryzen 7 7735H；GPU：Radeon 680M（1002:1681 rev 0x06），16 GB 内存，
  2 GB VRAM（UMA）。
- 系统：macOS Tahoe 26.7.4（25G429，`sw_vers` 实测）。
- 内置面板：BOE NE140QDM-NX2，2560x1600 120 Hz eDP；EDID 30x19 cm
  （300x190 mm，约 14.0"）。

## 2. 分支模型、更新流程与 main 保持干净

- `wujie14-680m`：本机唯一工作分支，承载 WUJIE 14 专用修复与验收文档。
- `main`：仅跟随 `origin/main`，不在其上提交本地修改；本地提交不 push 到远端。
- 更新流程建议：
  1. `git fetch origin`，在 `wujie14-680m` 上 rebase/cherry-pick 上游 2.0.1
     更新，解决冲突时保留本目录记录的机器特化改动。
  2. `make hosttest && make fbkext`，核对 UUID 变化。
  3. 由用户（仅用户）执行 `sudo tools/fbinstall.sh` 安装并重启。
  4. 重启后按第 7 节命令核对运行时读数，把新证据写入 `docs/local/`。
- 助手不执行安装、不加载 kext、不改 boot-args、不 sudo、不 push。

## 3. 当前状态（2026-12-30）

- VCN 硬件编解码研究（新）：Phase 0 已验收通过（基线 `dfc3b40`，JOURNAL 提交
  `9b59265`）。结论：本芯片 VCN IP = 3.1.1；Apple `AMDRadeonX6000` 现有 VCN 栈
  可用（路线 A），缺的是 `AMDFirmwareDirectory` 中 device type 9 的
  `ativvaxy_vcn3_1.dat`（非文件目录，内存表加载，0x1681 不在 deviceTypeTable）。
  Phase 1 计划：从 linux-firmware 取 `amdgpu/yellow_carp_vcn.bin`，切 PSP 镜像，
  用 opt-in boot token 注入并只读验证 `UVD_STATUS`/日志。详见
  `docs/local/vcn-plan.md`、`docs/local/vcn-p0-hardware-report.md`、
  `docs/local/vcn-p0-acceptance.md`。
- VCN Phase 1（vcn-p1，提交 `1f974f5`）：固件注入实现完成——`amdgpu/yellow_carp_vcn.bin`
  切出 PSP 镜像（574800 B），`-rbgpuvcnfw`（opt-in，默认关）hook
  `AMDFirmwareDirectory::getFirmware` 注入 `ativvaxy_vcn3_1.dat`；构建 UUID
  `42C19BE3-2827-37BC-AA86-7B385B50C1F5`（release 树）。**静态/构建已验收，
  实机待验证**：见 `docs/local/vcn-p1-acceptance.md` §5（用户步骤）。
- VCN Phase 1 首 boot（vcn-p1c，`8c30539`，验收 `docs/local/vcn-p1c-acceptance.md`）：
  用户已在 `-rbgpuvcnfw` 下启动，只读复核 `vcnfw_on=1`、`vcnfw_hooked=1`、
  `vcnfw_hits=1`、`vcnfw_refusal=0`、`vcnfw_size=574800`（目录注入路径已在实机命中）；
  VCN 实例计数与 3ftp-b 基线一致，1440 合同未回退。**仍缺硬件侧只读证据**
  （PSP 接受/ VCPU 起动，如 `UVD_STATUS`/`UVD_POWER_STATUS`），阶段门未放开。
  注：`ioreg -c RembrandtGPU` 类名错误，正确为 `RembrandtGPUPeer`；`log show`
  不承载插件 `IOLog` 行。
  `firmware/680m-vbios.rom` 已恢复（用户提供的 VFCT 镜像，sha256 `d8391903…`；
  与旧 pin `27ed5802…` 不同，已按本机 VBIOS 更新 `tools/vbios_header.py` 与
  `portpick_test.c` 实 ROM 期望，提交 `ee32367`）。dev 插件重建 UUID
  `183780D7-C950-3033-A571-6AF07B7FFCD6`（`build/out/RembrandtGPU.kext`）。
- VCN Phase 1d（vcn-p1d，提交 `5039c11`，验收 `docs/local/vcn-p1d-acceptance.md`）：
  opt-in 只读探针 `-rbgpuvcnstat`（默认关，只 `g_hw.rreg` 读 6 个 VCN 状态寄存器，
  基址 base[1]=0x7e00，hosttest `vcn_stat` 全过、3 项 break-it、构建 UUID
  `8888C201-320D-3D17-B2A5-CB273C9557AF`）。**实机读数待用户采集**（§4 步骤）；
  `vcnst_verdict=4` 才算 VCPU 起动证据。阶段门仍未放开。
- VCN Phase 1e 首探针 boot（vcn-p1e，`29488db`，验收 `docs/local/vcn-p1e-acceptance.md`）：
  `-rbgpuvcnstat` 采样器正常（samples 递增、base=0x7e00、refusal=0），但 6 个 VCN
  寄存器全 0xFFFFFFFF（`vcnst_verdict=1`）；同通道阳性对照 `fb_base_reg=0xF400`
  正常。结论：VCN 块无应答，最可能是 power-gate/未初始化，**不构成 PSP 拒绝证据**；
  Phase 1 硬件侧仍未证。下一步建议 p1f：同一采样加阳性对照与 base[0] 读数。
- VCN Phase 1f（vcn-p1f，提交 `480c1e3`，验收 `docs/local/vcn-p1f-acceptance.md`）：
  `-rbgpuvcnstat` 增加同采样阳性对照 `vcnst_ctl_gbaddr`（GC `GB_ADDR_CONFIG`，期望
  0x242）与 base[0] 读数 `vcnst_b0_status`/`vcnst_b0_power`，对照失效记
  `vcnst_verdict=6`。hosttest 全过、break-it 2 项、构建 UUID
  `562A15E7-75BC-30A2-81CC-335ED89A0229`。**实机读数待用户采集**。
- VCN Phase 1g 对照 boot（vcn-p1g，`51417c3`，验收 `docs/local/vcn-p1g-acceptance.md`）：
  同采样阳性对照 `vcnst_ctl_gbaddr=0x242` 正常；VCN base[0] 与 base[1] 全部 `0xFFFFFFFF`
  → 整块无应答（未上电/未初始化最可能），PSP 接受与否仍未证。下一步：保持采样器运行做
  一次用户级解码尝试并前后对比 `vcnst_*`；`vcnst_verdict=1`。
- VCN Phase 1h Infuse 对照（vcn-p1h，`5c3f4a3`，验收 `docs/local/vcn-p1h-acceptance.md`）：
  打开 Infuse 前后 VCN 全部寄存器仍 `0xFFFFFFFF`（对照 0x242 正常，samples 560→584）；
  静态：`vcnfw_hits=1` 是 boot 期 VCN 引擎 SW init 的 `cosReadFirmware` 调用，不是
  PSP 接受证据；Infuse 未形成硬件解码请求，不是有效懒上电测试。下一步建议先做
  静态的 PSP NP fw 列表确认（A），再做 MM_INDEX 只读交叉验证（B）。用户已移除探针
  token 并重启。
- VCN Phase 1i 静态分析（vcn-p1i，`d28174a`，验收 `docs/local/vcn-p1i-acceptance.md`）：
  `psp_np_fw_load` 的条目列表含 VCN（id 14/42），由 `_ipi_vcn_sw_init_instance` 注册、
  `engine_3_0_set_fw_entry_info` 存指针；boot 期 `vcnfw_hits=1` 经 PSP cmd 6 提交（倾向高）；
  PSP 是否接受仍未知。下一步建议 `vcn-p1j`：只读查询 `psp_get_firmware_load_status`
  （0xc2bcb84）查 id 14，不写 mailbox。
- VCN Phase 1j（vcn-p1j，提交 `9076087`，验收 `docs/local/vcn-p1j-acceptance.md`）：
  `-rbgpupspstat`（opt-in、默认关）只读 PSP 结构字段（`psp+0xb58+0x64*(id-1)`、
  完成槽、`psp+0x2c08` 列表），捕获自既有 PSP hook 的 `rdi`；新键 `pspstat_*` /
  `pspstat_vcn1_*`；`pspstat_loaded=1` 且 `entry_ok=1` 才算 PSP 已加载。hosttest 全过、
  9 项 break-it、构建 UUID `2CA302B6-EC41-3189-911F-A358AA5891E0`。**实机读数待用户采集**。
- VCN Phase 1k 首个 pspstat boot（vcn-p1k，`6cdad80`，验收 `docs/local/vcn-p1k-acceptance.md`）：
  读数矛盾——`pspstat_count=0`、`entry_ok=0`、`verdict=4`，但 `pspstat_status=0`
  （只可能来自成功响应）；`psp_np_fw_load_calls=1 ret=0`。列表非临时、count=0 时 load 直接
  返回，故最可能是采样对象/生命周期问题。**PSP 接受状态仍 UNKNOWN**。下一步建议
  `vcn-p1l`：在 `psp_np_fw_load` 入口/出口快照列表（只读）。
- VCN Phase 1l（vcn-p1l，提交 `84e7956`，验收 `docs/local/vcn-p1l-acceptance.md`）：
  `hooked_psp_np_fw_load` 入口/出口只读快照 `pspnp_in_*/out_*`（count、id 14/42 的
  ok/size/status），仅 `-rbgpupspstat` 门控；hosttest 全过、break-it 2 项、构建 UUID
  `579DB68F-C281-3259-82B3-BFBF55E42043`。**实机读数待用户采集**。
- VCN Phase 1m pspnp 读数判读（vcn-p1m，`67b9742`，验收 `docs/local/vcn-p1m-acceptance.md`）：
  `pspnp_in_count=0`、`pspstat_status=0`；`_psp_np_fw_init` 从未执行（否则状态应为 2），
  `_psp_np_fw_load` 列表空早退、未提交 cmd 6 → 本 boot 未通过该路径提交 VCN 固件。
  实测 `psp_hw_sub_calls=1 sub_ret=0` 与 `in_status14=0` 冲突 → 仪器疑点（偏移/对象/时机）；
  `psp_hw_init_ret=0x280001` 待解释。下一步建议 `vcn-p1n`：只读 hook `_psp_np_fw_init`
  记录入参与时序。
- VCN Phase 1n（vcn-p1n，提交 `5be3fae`，验收 `docs/local/vcn-p1n-acceptance.md`）：
  只读 hook `_psp_np_fw_init`（rdi=psp, rsi=entries, edx=count），新键 `pspinit_*`
  （calls/arg_count/post_count/post_ok14/post_status14/same_obj/verdict）；`0x280001`/
  `0x200001` 解释为 IPI 包装 bool true + 高位残留（非错误）。hosttest 全过、break-it 2 项、
  构建 UUID `74F859AC-639B-33C3-AABB-F7345A78B517`。**实机读数待用户采集**。
- VCN Phase 1o 根因修正（vcn-p1o，`af96558`，验收 `docs/local/vcn-p1o-acceptance.md`）：
  **重大更正**——此前 `build/re/hwlibs.dis` 来自未加载的 `AMDRadeonX6000HWLibs`，本机实际
  加载且插件目标为 `AMDRadeonX6800HWLibs`；PSP 对象偏移整体 −0x50（count 0x3450、列表
  0x2bb8、状态 0xb08、槽 0x2ad8）。p1k/p1m/p1n 的“空列表/init 未跑/status=0 未初始化”
  结论**撤回**；`pspinit` 已证原函数以 count=16 成功执行。PSP 是否接受仍 UNKNOWN。
  下一步 `vcn-p1p`：把 `rb_pspstat.h` 常量改为 X6800 偏移并重测。
- VCN Phase 1p 修正（vcn-p1p，提交 `381fcfb`，验收 `docs/local/vcn-p1p-acceptance.md`）：
  `rb_pspstat.h` 全部改为 X6800 偏移（COUNT 0x3450、LIST 0x2bb8、REC 0xb08、SLOT 0x2ad8、
  flags 0x3454、SPAN 0x3454），加旧偏移对照键 `pspstat_old_*`；hosttest 56 条全过、
  break-it 11 FAIL、构建 UUID `466C88CF-157F-31F3-B6A9-37C8BBE0E239`。
- **VCN Phase 1 最终验收通过**（`docs/local/vcn-p1-final-acceptance.md`，签 Particle-1，
  2026-12-31；检查 `vcn-p1q` `72966ef`）：实机 `pspstat_loaded=1`、`status=0`、
  `entry_ok=1`、`entry_size=574800`、`pspnp_out_status14=0` → **PSP 已接受并加载
  注入的 VCN0 固件**；旧偏移对照键全 0；显示合同未回退。未证：VCN 上电/解码/编码
  （Phase 2/3）。下一步：X6800 静态复核、只读触发解码会话看 VCN 上电、opt-in 试关 2cc stub、
  重试 `-rbgpuhevc` HEVC 会话。
- VCN Phase 2a 静态复核（vcn-p2a，`99d23fd`，验收 `docs/local/vcn-p2a-acceptance.md`）：
  重生成 `build/re/hwlibs-x6800.dis`（X6800 UUID C3C1D191…），重核地址（`getFirmware`
  0x125b3260、`_psp_np_fw_init` 0x125a5c0c、`engine_3_0_set_fw_entry_info` 0x125827ec、
  engine_impl 字段 −0x50）；主 kext VCN 路径与 2cc 目标（0xbe4ae62）不变。撤回 X6000
  旧地址/偏移结论（p1h/p1i/p1j；p1k/p1m/p1n 已撤回）。下一步：只读触发 H.264 解码会话
  观察 VCN 上电；2cc opt-in 设计（`-rbgpuvcn2ccreal`）待批准；`-rbgpuhevc` 重试。
- 此前图形加速/显示修复状态不变：
- 显示分支构建 HEAD：`10150e3`；最近构建 UUID：
  `512E6678-CEB5-3DD4-AB6A-72BA7381530B`（用户已安装，运行在 1440x900）。
- 可用分辨率：
  - 1280x800（原生 HiDPI 逻辑）
  - 1440x900（默认 B3 档，`ActiveIdx=0`）
  - 1600x1000（默认 B3 档，`ActiveIdx=1`）
  - 1920x1200 / 2048x1280 仍禁用（DSCL ratio 门拒绝，未支持）
- B3 必需 boot token：`-rbgpufbtiming -rbgpufbscaledtiming -rbgpufbscaler
  -rbgpufbscaledwrite`。`-rbgpufb1440diag` 已移除且不再需要
  （`b3Diag1440 = scaledWriteArmed`）。
- 1440 成功合同（不得破坏）：`getPixelInformation().bytesPerRow = 11776`
  （512B 对齐）实现 WindowServer Display Pipe 事务通过；HUBP pitch 使用实际
  flip 面宽度 2879（2880 档）/ 3199（3200 档），`FlipPitchBad=0`。
- 三项原始问题状态（均已收尾）：
  - 切换分辨率瞬时花屏：已由延迟 B3 写修复并默认开启，4 次切换实机无花屏；
  - 关机阶段切回 1280x800：统一日志确认由 WindowServer/CoreDisplay 主动请求
    原生尺寸模式（`0x67`），非驱动 `stop()` 自发恢复；
  - 开机锁屏 1280x800 花屏：deferred 默认开启后用户目视确认不再花屏（3bnd-jd）。
- 开机最高亮度：3bnd-jj 已确认固件初始 `Level0=65536` 且启动后客户端写入
  65536（HistFirst 8 条）；驱动无初始化写 max 路径；用户态开机后降一次亮度即可。
  与 3bnd-ji C4b 同类但未证实同源。见
  `docs/local/hidpi-b3-boot-brightness-runtime-report.md`。
- 切换后菜单栏亮度显示：3bnd-jh 那次切换时 9 条写回全为 19778（异常在
  CoreBrightness UI 缓存侧）；3bnd-ji 热键实验确认本次切换后 CoreBrightness
  写 24576（100%）且热键从 1.0 起步（C4b），驱动实际收到 100% 写入并忠实执行；
  两次差异的前置条件未明。开机最高亮度指向固件初始满量程和/或 CoreBrightness
  默认 1.0，驱动无初始化写 max 路径。详见
  `docs/local/hidpi-b3-switch-brightness-sync-runtime2-report.md`。
- 切换“先暗再亮”过渡：尚未实现；3bnd-jf 只读实验显示 `RBFBGammaCalls`
  全程 0（gamma 路径无调用），背光参数仅在切换后同值（24576）重写，未见调暗
  fade；如需可见过渡需批准 HUBP0 blank（`HUBP_BLANK_EN` opt-in + fail-safe
  unblank，扩展写集），不依赖睡眠。详见 `docs/local/hidpi-b3-mode-fade-runtime-report.md`。
- 诊断构建（3bnd-ip + 3bnd-ir）：UUID
  `FF1C397F-A255-3667-AF2B-9D17CEF8A45B`，用户已安装并完成第一轮采集。
  - 切换花屏：4 次切换写入/稳态均正确，`FlipsDelta=0`，`FramesDelta=2–4`；
    报告 `docs/local/hidpi-b3-switch-glitch-runtime-report.md`。
  - 关机回退：第一次采集未覆盖关机窗口；第二次（3bnd-jc）统一日志确认关机时
    WindowServer/CoreDisplay 主动请求 `0xc8→0x67`（0x67=103 原生 2560x1600
    derived 模式），属合成器关机请求路径而非驱动 `stop()` 自发恢复；驱动计数器
    在关机窗口未被轮询捕获，deferred restore 是否提交未证实。详见
    `docs/local/hidpi-b3-shutdown-native-runtime2-report.md`。
  - 开机锁屏：已分析（3bnd-iu）：先 `mode 0x64` native（113 次 flip）后 `0xc8`
    1440（间隔 0.82s）；首次 apply 成功、`FlipsDelta=0`、`FramesDelta=2`；
    花屏候选 A/B 窗口尚不能区分；报告
    `docs/local/hidpi-b3-boot-lockscreen-native-runtime-report.md`。deferred 默认
    开启后用户目视确认开机不再花屏（3bnd-jd），见
    `docs/local/hidpi-b3-boot-lockscreen-native-runtime2-report.md`。
- 切换过渡修复（3bnd-iv 实现，3bnd-ja 已默认开启）：UUID
  `5C1A480E-86EA-3D64-BAA4-16D063CD4185`。用户已安装并加 `-rbgpufb3defer`
  实测：4 次切换均无花屏（3bnd-iw 已验收）：`3DeferArmed=Yes`、`Prepares=5`、
  `Commits=4`、`Restores=1`、`Aborts=0`、`Pending=0`，当前 1440 pitch 合同正确。
  该原型不产生变暗/淡入淡出，仅消除几何/内容错配窗口；仍为 opt-in，暂不默认化。
  已知诊断缺口：`RBFBScaled*` 在延迟提交后陈旧（见 3bnd-iw 报告）。
  逐次快照已核对（3bnd-ix，`/tmp/rb-defer-*.txt`）：1600/1440 稳态 `Bad=0`，
  1440→1280 restore 后 `FlipPitchBad=1`（过渡一次性、稳态不增长），最终 1440
  `Bad=0`；3 APPLY + 1 RESTORE 计数精确对应，无 abort/pending。
- 最新诊断发布修复（3bnd-iy）：UUID `B7661C3D-C877-3105-9676-6CC13F964903`，
  在 `b3DeferCommitWithFlip()` 所有退出路径补 `b3Publish()` 刷新
  `RBFBScaled*`/`RBFBCap*`。用户已安装并复测（3bnd-iz 已验收）：4 次切换均无
  花屏，发布值即时对应档位（1600 Yes/1、1440 Yes/0、1280 No/0、1440 Yes/0），
  `Aborts=0/Pending=0/Why=0`；1280 的 `Bad=1` 为既有 restore 过渡计数，切回
  1440 后归零。
- `-rbgpufb3defer` 已提升为默认开启（3bnd-ja，基线 `f6fc704`）：UUID
  `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`；负 token `-rbgpunofb3defer` 可关闭。
  用户已移除正 token 并实机复测通过（3bnd-jb 已验收）：重启后
  `RBFB3DeferArmed=Yes`，4 次切换无花屏、发布值/稳态/计数均正确，全程
  `Aborts/Pending/Why=0`。

## 4. 文档索引

| 文档 | 说明 |
|---|---|
| `README.md` | 本目录说明：机器、分支流程、索引、变更、证据边界、验证命令与禁止项 |
| `3bnd-hn-wujie14-680m-acceptance.md` | 3bnd-hn 硬件光标/ATY VRAM 重叠修复与 `rbgpuvblhz` 解析修复验收报告 |
| `3bnd-hn-dmub-boot-line-proposal.md` | 启动约 1 秒横向亮线（DMCUB 9 MiB 位于启动画面内）评估：cosmetic，当前不修 |
| `edid-panel-size-2.0.1-plan.md` | 2.0.1 EDID 物理面板尺寸修复方案（14 寸误报 42 寸） |
| `edid-panel-size-2.0.1-acceptance.md` | 2.0.1 EDID 面板尺寸修复方案验收报告 |
| `edid-panel-size-2.0.1-runtime-report.md` | 2.0.1 EDID 面板尺寸修复运行时验证报告（用户实测 + 构建静态检查） |
| `hidpi-b1-report.md` / `hidpi-b1-acceptance.md` | B1 detailed timing 方案与验收 |
| `hidpi-b2-report.md` / `hidpi-b2-acceptance.md` | B2 `validateDetailedTiming` 方案与验收 |
| `hidpi-b3-report.md` / `hidpi-b3-acceptance.md` | B3 scaled mode 主线方案与验收 |
| `hidpi-b3-1600x1000-success-runtime-report.md` / `-acceptance.md` | 1600x1000 实机成功记录 |
| `hidpi-b3-1440-failure-analysis.md` | 1440 早期失败原因分析（PitchBad=23 等） |
| `hidpi-b3-1440-stride-align-report.md` / `hidpi-b3-1440-stride-result-report.md` | 1440 512B 对齐 stride 实验记录 |
| `hidpi-b3-flip-aligned-result-report.md` | 对齐 stride 下 flip pitch 探针结果 |
| `hidpi-b3-actual-pitch-success-report.md` / `-acceptance.md` | 3bnd-in 对齐 bytesPerRow + 实际 pitch 1440 成功实机报告与验收 |
| `hidpi-b3-1440-promotion-report.md` / `-acceptance.md` | 3bnd-io 1440 提升为默认 B3 档报告与验收 |
| `hidpi-b3-1440-default-runtime-report.md` / `-acceptance.md` | 1440 默认档运行时验收（UUID `512E6678…`） |
| `hidpi-b3-switch-glitch-diagnosis-report.md` / `-acceptance.md` | 3bnd-ip 切换瞬态花屏静态诊断、只读切换记录与用户采集方案（UUID `37015963…`，待实机采集） |
| `hidpi-b3-shutdown-native-diagnosis-report.md` / `-acceptance.md` | 3bnd-iq 关机阶段回退 1280x800 静态诊断与采集步骤（无代码改动，待实机采集） |
| `hidpi-b3-boot-lockscreen-native-diagnosis-report.md` / `-acceptance.md` | 3bnd-ir 开机锁屏先 1280x800 后切 1440 静态诊断、`RBFBFirstScaled*` 快照与采集步骤（UUID `FF1C397F…`，待实机采集） |
| `hidpi-b3-switch-glitch-runtime-report.md` / `-acceptance.md` | 3bnd-is 切换花屏实机数据（4 次切换）运行时分析与验收 |
| `hidpi-b3-shutdown-native-runtime-report.md` / `-acceptance.md` | 3bnd-it 关机回退运行时分析：采集未覆盖关机窗口、证据不足需用 LaunchDaemon 重采 |
| `hidpi-b3-shutdown-native-runtime2-report.md` / `-acceptance.md` | 3bnd-jc 关机回退二次采集：WindowServer 主动请求 `0x67` 原生模式；轮询未捕获驱动计数 |
| `hidpi-b3-boot-lockscreen-native-runtime-report.md` / `-acceptance.md` | 3bnd-iu 开机锁屏 native→1440 运行时分析：native 0x64 在 33.300、1440 0xc8 在 34.121，FlipsBefore=113、FlipsDelta=0、FramesDelta=2 |
| `hidpi-b3-boot-lockscreen-native-runtime2-report.md` / `-acceptance.md` | 3bnd-jd 开机锁屏花屏收尾：deferred 默认开启后用户目视确认不再花屏 |
| `hidpi-b3-mode-fade-analysis-report.md` / `-acceptance.md` | 3bnd-je 切换“先暗再亮”过渡方案分析：gamma/背光/blank 候选与只读实验 |
| `hidpi-b3-mode-fade-runtime-report.md` / `-acceptance.md` | 3bnd-jf 变暗过渡只读实验分析：gamma 无调用、背光同值重写、无 fade 请求 |
| `hidpi-b3-switch-brightness-sync-diagnosis-report.md` / `-acceptance.md` | 3bnd-jg 切换后菜单栏亮度 100% 异常诊断与只读采集方案 |
| `hidpi-b3-switch-brightness-sync-runtime-report.md` / `-acceptance.md` | 3bnd-jh 切换后亮度不同步运行时分析：驱动/字典均 30%，异常在 CoreBrightness 缓存 |
| `hidpi-b3-switch-brightness-sync-runtime2-report.md` / `-acceptance.md` | 3bnd-ji 热键实验与开机最高亮度分析：本次切换 100% 写入（C4b），开机待只读采集 |
| `hidpi-b3-boot-brightness-runtime-report.md` / `-acceptance.md` | 3bnd-jj 开机最高亮度分析：固件 `Level0=65536` + 客户端写 65536；驱动无初始化写 max |
| `hidpi-b3-switch-fade-fix-report.md` / `-acceptance.md` | 3bnd-iv 切换过渡最小修复原型：opt-in `-rbgpufb3defer` 延迟 B3 写到首个 amtr flip（UUID `5C1A480E…`，待实机验证） |
| `hidpi-b3-switch-defer-runtime-report.md` / `-acceptance.md` | 3bnd-iw `-rbgpufb3defer` 实机验证：4 次切换无花屏、计数对应、诊断发布缺口 |
| `hidpi-b3-switch-defer-snapshots-report.md` / `-acceptance.md` | 3bnd-ix `/tmp/rb-defer-*.txt` 逐次快照分析：逐次稳态、`Bad=1` 过渡计数与发布陈旧确认 |
| `hidpi-b3-defer-publish-fix-report.md` / `-acceptance.md` | 3bnd-iy 诊断发布缺口修复：`b3DeferCommitWithFlip()` 全退出路径 `b3Publish()`（UUID `B7661C3D…`，待实机复测） |
| `hidpi-b3-defer-publish-runtime-report.md` / `-acceptance.md` | 3bnd-iz 发布修复实机复测：4 次切换发布值即时正确、无花屏、计数对应 |
| `hidpi-b3-defer-default-report.md` / `-acceptance.md` | 3bnd-ja 将 `-rbgpufb3defer` 提升为默认开启（UUID `8942657C…`，负 token `-rbgpunofb3defer`，待实机复测） |
| `hidpi-b3-defer-default-runtime-report.md` / `-acceptance.md` | 3bnd-jb 默认开启实机复测：无正 token 下 `Armed=Yes`，4 次切换无花屏、发布值与计数正确 |
| `upstream-issue-scaled-hidpi.md` | 英文上游 issue 草稿：scaled HiDPI PoC 结果、测量、限制与视频占位 |
| `vcn-plan.md` | VCN 硬件编解码研究总计划（Phase 0–5、决策门、子代理规范） |
| `vcn-p0-hardware-report.md` | vcn-p0 Phase 0 只读研究：VCN 3.1.1、固件路径、寄存器表、Apple 符号、决策门（推荐路线 A） |
| `vcn-p0-acceptance.md` | vcn-p0 Phase 0 验收报告（通过，签 Particle-1，2026-12-30） |
| `vcn-p1-report.md` | vcn-p1 Phase 1 执行报告：固件切片、hook 依据、`-rbgpuvcnfw` 注入实现 |
| `vcn-p1-acceptance.md` | vcn-p1 Phase 1 静态验收（通过）+ 实机验证步骤（待用户执行） |
| `vcn-p1c-boot-check-report.md` | vcn-p1c 首 boot 只读检查报告：注入路径实机命中、硬件加载未证 |
| `vcn-p1c-acceptance.md` | vcn-p1c 检查报告验收（通过，签 Particle-1，2026-12-30） |
| `vcn-p1d-report.md` | vcn-p1d 只读 VCN 状态探针报告（`-rbgpuvcnstat`，基址证据、判读表） |
| `vcn-p1d-acceptance.md` | vcn-p1d 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1e-boot-check-report.md` | vcn-p1e 首探针 boot 检查：全 1 读数含义与候选排序 |
| `vcn-p1e-acceptance.md` | vcn-p1e 检查验收（通过，签 Particle-1，2026-12-30） |
| `vcn-p1f-report.md` | vcn-p1f 同采样阳性对照与 VCN base[0] 读数报告 |
| `vcn-p1f-acceptance.md` | vcn-p1f 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1g-boot-check-report.md` | vcn-p1g 对照 boot 检查：阳性对照 0x242，VCN 两 base 全 1 |
| `vcn-p1g-acceptance.md` | vcn-p1g 检查验收（通过，签 Particle-1，2026-12-30） |
| `vcn-p1h-boot-check-report.md` | vcn-p1h Infuse 对照检查 + Apple 固件消费/上电路径静态追踪 |
| `vcn-p1h-acceptance.md` | vcn-p1h 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p1i-report.md` | vcn-p1i PSP 固件列表/加载路径静态分析 |
| `vcn-p1i-acceptance.md` | vcn-p1i 静态分析验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p1j-report.md` | vcn-p1j 只读 PSP 固件加载状态探针报告 |
| `vcn-p1j-acceptance.md` | vcn-p1j 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1k-boot-check-report.md` | vcn-p1k 首 pspstat boot 检查：矛盾读数与下一步方案 |
| `vcn-p1k-acceptance.md` | vcn-p1k 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p1l-report.md` | vcn-p1l `psp_np_fw_load` 入口/出口只读快照报告 |
| `vcn-p1l-acceptance.md` | vcn-p1l 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1m-boot-check-report.md` | vcn-p1m pspnp 读数判读：列表空、init 未跑、仪器疑点 |
| `vcn-p1m-acceptance.md` | vcn-p1m 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p1n-report.md` | vcn-p1n 只读 `_psp_np_fw_init` hook 报告 |
| `vcn-p1n-acceptance.md` | vcn-p1n 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1o-boot-check-report.md` | vcn-p1o 根因报告：X6000/X6800 取错 kext，偏移 −0x50 |
| `vcn-p1o-acceptance.md` | vcn-p1o 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p1p-report.md` | vcn-p1p X6800 偏移修正报告 |
| `vcn-p1p-acceptance.md` | vcn-p1p 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p1q-boot-check-report.md` | vcn-p1q 实机 PSP 读数判读：Phase 1 验收建议 |
| `vcn-p1-final-acceptance.md` | **VCN Phase 1 最终验收（通过，签 Particle-1，2026-12-31）** |
| `vcn-p2a-x6800-recheck-report.md` | vcn-p2a X6800 静态复核报告与 Phase 2/3 设计建议 |
| `vcn-p2a-acceptance.md` | vcn-p2a 静态复核验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2b-va-driver-report.md` | vcn-p2b VA 驱动匹配与 VT 解码 no 的原因调查 |
| `vcn-p2b-acceptance.md` | vcn-p2b 调查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2c-report.md` | vcn-p2c `-rbgpuvahw` 视频属性发布报告 |
| `vcn-p2c-acceptance.md` | vcn-p2c 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p2d-boot-check-report.md` | vcn-p2d vahw 实机检查：vtcaps H.264/HEVC YES |
| `vcn-p2d-acceptance.md` | vcn-p2d 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2e-report.md` | vcn-p2e `vtdec` 硬件解码探针工具报告 |
| `vcn-p2e-acceptance.md` | vcn-p2e 静态验收（通过）+ 实机采集步骤（待用户） |
| `vcn-p2f-boot-check-report.md` | vcn-p2f 解码失败检查：AppleGVA AVD 列表为空 |
| `vcn-p2f-acceptance.md` | vcn-p2f 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2g-avd-list-report.md` | vcn-p2g AVD 列表空根因：GVA board-id 门 |
| `vcn-p2g-acceptance.md` | vcn-p2g 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2h-boot-check-report.md` | vcn-p2h force 实验：绕过 board-id 门，VA2 err=5 |
| `vcn-p2h-acceptance.md` | vcn-p2h 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2i-va2-identify-report.md` | vcn-p2i VA2 identify 白名单/err=5 静态分析 |
| `vcn-p2i-acceptance.md` | vcn-p2i 分析验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2j-va2-shim-report.md` | vcn-p2j 影子 VA2 shim 报告（identify patch） |
| `vcn-p2j-acceptance.md` | vcn-p2j 静态验收（通过）+ 实机步骤（待用户） |
| `vcn-p2k-boot-check-report.md` | vcn-p2k shim 实机检查：白名单绕过、stream resolution 失败 |
| `vcn-p2k-acceptance.md` | vcn-p2k 检查验收（通过，签 Particle-1，2026-12-31） |
| `vcn-p2l-shim-classes-report.md` | vcn-p2l shim class 变体报告 |
| `vcn-p2l-acceptance.md` | vcn-p2l 静态验收（通过）+ 用户逐类测试步骤 |
| `subagent-report-template.md` | 子代理执行报告模板 |

## 5. 变更列表

| 提交 | 范围 | 代码/测试 | 文档 |
|---|---|---|---|
| `c223d6f` | 3bnd-hn：硬件光标/ATY VRAM 碰撞修复；`rbgpuvblhz` 数值解析修复 | `src/common/rb_cursor.h`、`src/fbkext/RBAMDFramebuffer.cpp`、`src/plugin/kern_start.cpp`、`tools/hosttest/cursor_test.c`、`docs/JOURNAL.md` | `3bnd-hn-wujie14-680m-acceptance.md` |
| `d75cf18` | 3bnd-ho：从 DDC EDID 缓存发布面板物理尺寸 | `src/common/rb_panel.h`、`src/common/rb_defaults.h`、`src/fbkext/RBAMDFramebuffer.cpp/.hpp`、`tools/hosttest/panel_test.c`、`tools/hosttest/defaults_test.c`、`tools/hosttest/hosttest.c`、`Makefile`、`docs/JOURNAL.md` | `edid-panel-size-2.0.1-*.md` |
| `8c81b96` | 3bnd-il：1440 512B 对齐 stride | `src/fbkext/RBAMDFramebuffer.cpp` 等 | `hidpi-b3-1440-stride-*.md` |
| `d2bbc9c` | 3bnd-im：scaled flip pitch 期望值按对齐 stride 比较 | `src/fbkext/RBAMDFramebufferVBL.cpp` 等 | `hidpi-b3-flip-*.md` |
| `ca1a1f9` | 3bnd-in：保留 512B 对齐 bytesPerRow，HUBP pitch 改用实际 2880 | `src/common/rb_dscl_regs.h`、`src/fbkext/RBAMDFramebuffer.cpp`、`tools/hosttest/b3_test.c`、`docs/JOURNAL.md` | `hidpi-b3-actual-pitch-*.md` |
| `c369143` | 3bnd-io：将 1440x900 提升为默认 B3 档 | `src/fbkext/RBAMDFramebuffer.cpp`、`docs/JOURNAL.md` | `hidpi-b3-1440-promotion-*.md` |
| `10150e3` | 1440 默认档运行时检查与验收文档 | 无代码 | `hidpi-b3-1440-default-runtime-*.md` |
| `f3ba1c4` | 3bnd-ip：只读切换记录 `rb_b3_switch_record` / `RBFBSwitch*` 与 `RBFBSnapHubpPitch`（诊断花屏） | `src/common/rb_b3.h`、`src/fbkext/RBAMDFramebuffer.{hpp,cpp}`、`src/fbkext/RBAMDFramebufferB3.cpp`、`src/fbkext/RBAMDFramebufferVBL.cpp`、`tools/hosttest/b3_test.c`、`docs/JOURNAL.md` | `hidpi-b3-switch-glitch-diagnosis-*.md` |
| `5743e0c` | 3bnd-iq：关机阶段回退 1280x800 静态诊断（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-shutdown-native-diagnosis-*.md` |
| `ec5cde3` | 3bnd-ir：保留本次 boot 首个 B3 缩放请求 `RBFBFirstScaled*`（只读） | `src/common/rb_b3.h`、`src/fbkext/RBAMDFramebuffer.hpp`、`src/fbkext/RBAMDFramebufferB3.cpp`、`src/fbkext/RBAMDFramebufferVBL.cpp`、`tools/hosttest/b3_test.c`、`docs/JOURNAL.md` | `hidpi-b3-boot-lockscreen-native-diagnosis-*.md` |
| `cfbf555` | 3bnd-is：切换花屏实机数据运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-glitch-runtime-*.md` |
| `ec0636b` | 3bnd-it：关机回退运行时分析（覆盖不足，结论为证据不足；无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-shutdown-native-runtime-*.md` |
| `a6e2ec2` | 3bnd-iu：开机锁屏 native→1440 运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-boot-lockscreen-native-runtime-*.md` |
| `5bc184b` | 3bnd-iv：opt-in `-rbgpufb3defer` 延迟 B3 写至首个 `amtr` flip；新增 `RBFB3Defer*` | `src/common/rb_b3.h`、`src/fbkext/RBAMDFramebuffer.{hpp,cpp}`、`RBAMDFramebufferB3.cpp`、`RBAMDFramebufferHUBP.cpp`、`RBAMDFramebufferVBL.cpp`、`tools/hosttest/b3_test.c`、`defaults_test.c`、`docs/JOURNAL.md` | `hidpi-b3-switch-fade-fix-*.md` |
| `5856aec` | 3bnd-iw：`-rbgpufb3defer` 实机验证运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-defer-runtime-*.md` |
| `54b939d` | 3bnd-ix：deferred B3 逐次切换快照分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-defer-snapshots-*.md` |
| `e5fd5e6` | 3bnd-iy：`b3DeferCommitWithFlip()` 全退出路径补 `b3Publish()` | `src/fbkext/RBAMDFramebufferB3.cpp`、`docs/JOURNAL.md` | `hidpi-b3-defer-publish-fix-*.md` |
| `8d1c14e` | 3bnd-iz：发布修复实机复测运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-defer-publish-runtime-*.md` |
| `ba5b2a1` | 3bnd-ja：`-rbgpufb3defer` 提升为默认开启，负 token `-rbgpunofb3defer` | `src/common/rb_defaults.h`、`src/fbkext/RBAMDFramebuffer.{cpp,hpp}`、`tools/hosttest/defaults_test.c`、`docs/JOURNAL.md` | `hidpi-b3-defer-default-*.md` |
| `090b66a` | 3bnd-jb：默认开启实机复测运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-defer-default-runtime-*.md` |
| `e9c56b6` | 3bnd-jc：关机回退二次采集运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-shutdown-native-runtime2-*.md` |
| `e6bb12e` | 3bnd-jd：开机锁屏花屏收尾运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-boot-lockscreen-native-runtime2-*.md` |
| `908e923` | 3bnd-je：切换“先暗再亮”过渡方案分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-mode-fade-analysis-*.md` |
| `a1764a3` | 3bnd-jf：变暗过渡只读实验运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-mode-fade-runtime-*.md` |
| `d8a0031` | 3bnd-jg：切换后菜单栏亮度 100% 异常诊断（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-brightness-sync-diagnosis-*.md` |
| `f0165c3` | 3bnd-jh：切换后亮度不同步运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-brightness-sync-runtime-*.md` |
| `dbedd9a` | 3bnd-ji：亮度热键实验与开机最高亮度分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-switch-brightness-sync-runtime2-*.md` |
| `49320e4` | 3bnd-jj：开机最高亮度运行时分析（无源码改动） | `docs/JOURNAL.md` | `hidpi-b3-boot-brightness-runtime-*.md` |
| `9b59265` | vcn-p0：Phase 0 VCN 只读研究（无源码改动、无硬件写） | `docs/JOURNAL.md` | `vcn-p0-hardware-report.md` |
| `1f974f5` | vcn-p1：VCN 3.1 固件 prep + opt-in `-rbgpuvcnfw` 目录注入 | `src/common/rb_vcn_fw.h`、`src/plugin/kern_start.cpp`、`tools/vcn_fw_gen.py`、`tools/hosttest/vcn_fw_test.c`、`tools/hosttest/hosttest.c`、`Makefile`、`docs/JOURNAL.md` | `vcn-p1-report.md`、`vcn-p1-acceptance.md` |
| `8c30539` | vcn-p1c：首 boot 只读检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p1c-boot-check-report.md` |
| `5039c11` | vcn-p1d：只读 VCN 状态探针 `-rbgpuvcnstat` | `src/common/rb_vcn_stat.h`、`rb_discovery.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/vcn_stat_test.c`、`hosttest.c`、`Makefile`、`docs/JOURNAL.md` | `vcn-p1d-report.md`、`vcn-p1d-acceptance.md` |
| `29488db` | vcn-p1e：首探针 boot 只读检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p1e-boot-check-report.md` |
| `480c1e3` | vcn-p1f：`-rbgpuvcnstat` 加同采样阳性对照与 VCN base[0] 读数 | `src/common/rb_vcn_stat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/vcn_stat_test.c`、`hosttest.c`、`docs/JOURNAL.md` | `vcn-p1f-report.md`、`vcn-p1f-acceptance.md` |
| `51417c3` | vcn-p1g：对照 boot 只读检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p1g-boot-check-report.md` |
| `5c3f4a3` | vcn-p1h：Infuse 对照与固件/上电路径静态追踪（无源码改动） | `docs/JOURNAL.md` | `vcn-p1h-boot-check-report.md` |
| `d28174a` | vcn-p1i：PSP 固件列表静态分析（无源码改动） | `docs/JOURNAL.md` | `vcn-p1i-report.md` |
| `9076087` | vcn-p1j：只读 `-rbgpupspstat` PSP 固件加载状态探针 | `src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/pspstat_test.c`、`hosttest.c`、`Makefile`、`docs/JOURNAL.md` | `vcn-p1j-report.md`、`vcn-p1j-acceptance.md` |
| `6cdad80` | vcn-p1k：首 pspstat boot 检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p1k-boot-check-report.md` |
| `84e7956` | vcn-p1l：`psp_np_fw_load` 入口/出口只读快照 `pspnp_*` | `src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md` | `vcn-p1l-report.md`、`vcn-p1l-acceptance.md` |
| `67b9742` | vcn-p1m：pspnp 读数判读（无源码改动） | `docs/JOURNAL.md` | `vcn-p1m-boot-check-report.md` |
| `5be3fae` | vcn-p1n：只读 `_psp_np_fw_init` hook + `pspinit_*` | `src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md` | `vcn-p1n-report.md`、`vcn-p1n-acceptance.md` |
| `af96558` | vcn-p1o：X6000/X6800 错 kext 根因检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p1o-boot-check-report.md` |
| `381fcfb` | vcn-p1p：rb_pspstat.h 改用 X6800 偏移 + 旧偏移对照键 | `src/common/rb_pspstat.h`、`src/plugin/kern_start.cpp`、`tools/hosttest/pspstat_test.c`、`docs/JOURNAL.md` | `vcn-p1p-report.md`、`vcn-p1p-acceptance.md` |
| `72966ef` | vcn-p1q：实机 PSP 加载读数判读（无源码改动） | `docs/JOURNAL.md` | `vcn-p1q-boot-check-report.md` |
| `99d23fd` | vcn-p2a：X6800 静态复核（无源码改动） | `docs/JOURNAL.md` | `vcn-p2a-x6800-recheck-report.md` |
| `32b92b4` | vcn-p2b：VA 驱动匹配静态调查（无源码改动） | `docs/JOURNAL.md` | `vcn-p2b-va-driver-report.md` |
| `3919308` | vcn-p2c：opt-in `-rbgpuvahw` 官方 Navi21 视频属性发布 | `src/common/rb_vahw.h`、`src/plugin/RembrandtGPUPeer.cpp/.hpp`、`tools/hosttest/vahw_test.c`、`hosttest.c`、`docs/JOURNAL.md` | `vcn-p2c-report.md`、`vcn-p2c-acceptance.md` |
| `0574308` | vcn-p2d：vahw 实机读数检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p2d-boot-check-report.md` |
| `df6d576` | vcn-p2e：`tools/vtdec.m` 硬件解码探针工具 + Makefile target | `tools/vtdec.m`、`Makefile`、`docs/JOURNAL.md` | `vcn-p2e-report.md`、`vcn-p2e-acceptance.md` |
| `e529130` | vcn-p2f：解码失败检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p2f-boot-check-report.md` |
| `0852bda` | vcn-p2g：GVA AVD 列表 board-id 门分析（无源码改动） | `docs/JOURNAL.md` | `vcn-p2g-avd-list-report.md` |
| `3549f6b` | vcn-p2h：force 实验检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p2h-boot-check-report.md` |
| `5d86951` | vcn-p2i：VA2 identify 白名单分析（无源码改动） | `docs/JOURNAL.md` | `vcn-p2i-va2-identify-report.md` |
| `db9bd10` | vcn-p2j：`tools/vashim` 影子 VA2 shim（identify patch） | `tools/vashim/*`、`Makefile`、`docs/JOURNAL.md` | `vcn-p2j-va2-shim-report.md`、`vcn-p2j-acceptance.md` |
| `03a1ab2` | vcn-p2k：shim 实机检查（无源码改动） | `docs/JOURNAL.md` | `vcn-p2k-boot-check-report.md` |
| `1841bef` | vcn-p2l：`tools/vashim` class 变体构建 | `tools/vashim/Makefile`、`shim.c`、`vashim_test.c` | `vcn-p2l-shim-classes-report.md`、`vcn-p2l-acceptance.md` |

## 6. 证据边界

- **用户实测**：安装 kext、重启、ioreg / 系统设置 / `CGDisplayScreenSize()` /
  分辨率切换与视觉观察均由用户在实机读取；如 `RBFBPanelSizeW=300`、
  `RBFBPanelSizeH=190`、`RBFBPanelSizeWhy=0`、`RBFBAmtrFlipPitchBad=0`、
  `RBFBAmtrSetsSinceApply>0`。
- **助手构建/静态检查**：`make hosttest`、break-it、`make fbkext`、UUID 核对、
  源码行号核对由助手在仓库内完成，不代表实机运行。
- 当前仅 WUJIE 14 单机验证；其他面板/EDID 缺失与关闭开关的回退路径仅由
  hosttest 覆盖，未做第二台机器运行时验证。
- 面板尺寸修复只改 `IODisplayModeInformation.imageWidth/imageHeight` 元数据，
  无硬件寄存器写入；HiDPI detailed-timing/scaler 属于独立工作。
- 硬件写集仅限已验证的 HUBP0/DPP0 DSCL 与既有 OTG master lock；不写 OTG
  时钟/光栅、PHY、DP link、背光、电压。
- 1920x1200 / 2048x1280 未支持，不得宣称可用。
- DMCUB 启动亮线仅记录评估，未修复，属 cosmetic。

## 7. 验证命令

构建与静态（助手/本地可运行，不需要 sudo）：

```sh
make hosttest
make fbkext
dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
```

安装（仅用户执行）：

```sh
sudo tools/fbinstall.sh
```

重启后运行时检查（仅用户执行）：

```sh
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBAty|RBFBPanelSize|RBFBCurState|RBFBScaled|RBFBAmtrFlipPitch|RBFBModeReq|RBFBCapPlanHubpPitch|RBFBSwitch|RBFBSnapHubpPitch|RBFBFirstScaled|RBFB3Defer'
kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc --show-kext-uuids | grep -i RBAMDFramebuffer
swift -e 'import CoreGraphics; print(CGDisplayScreenSize(CGMainDisplayID()))'
```

期望关键读数（1440 档）：`RBFBScaledActive=Yes`、`RBFBScaledActiveIdx=0`、
`RBFBCapPlanHubpPitch=2879`、`RBFBAmtrFlipPitch=2880`、
`RBFBAmtrFlipPitchExp=2880`、`RBFBAmtrFlipPitchBad=0`、
`RBFBAmtrSetsSinceApply>0`、`RBFBScaledWriteOk=1`、`RBFBReadbackOk=1`、
`RBFBPreinstallTiers=4`、`RBFBPreinstallWhy0/1=0`、`RBFBPreinstallWhy2/3=4`；
`RBFBPanelSizeW=300`、`RBFBPanelSizeH=190`、`RBFBPanelSizeWhy=0`；
AuxKC 内的 UUID 应等于新构建的 fbkext UUID。

## 8. 不要做

- 不要把 `kBOE_EDID` 或任何面板 EDID 常量硬编码进 kext；尺寸只能来自 DDC/EDID
  运行时缓存。
- 不要把面板尺寸元数据与 HiDPI、scaler、detailed timing 混在同一改动里。
- 不要推送本地提交，也不要修改 `main`；`main` 只跟随 `origin/main`。
- 不要为启动约 1 秒的 cosmetic 亮线随意移动 DMCUB 区域。
- 不要再依赖已不需要的 boot-arg 规避项（`rbgpufbatymb`、`-rbgpunofbcursor`、
  `-rbgpufb1440diag`）。
- 不要修改 1440 成功合同：512B 对齐 bytesPerRow + 实际宽度的 HUBP pitch。
- 不要声称 1920x1200 / 2048x1280 可用；不要把“写成功/读回一致”当作视觉正确。
