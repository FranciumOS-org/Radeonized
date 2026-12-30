# VCN Phase 1e 实机 boot 检查报告（vcn-p1e）

> 只读分析。分支 `wujie14-680m`，基线 HEAD `e640b23`（`git log --oneline -5` 确认）。
> 本报告区分“用户回报原始输出”（任务给定，逐字）与“同一 boot 子代理只读复核”
> （`ioreg`/`nvram`/`kmutil showloaded`，2026-12-30 22:32–22:38 CST；`kern.boottime`
> 为 Wed Dec 30 22:28:38 2026）。子代理没有 sudo、没有安装/卸载 kext、没有改
> boot-args、没有重启、没有 push、没有改源码。

## 1. 任务与阶段

- 阶段：VCN Phase 1e（`-rbgpuvcnstat` 第一次实机 boot 读数核对：全 1 读数的含义）
- 基线提交：`e640b23`（`docs(local): vcn-p1d report and static acceptance`）
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p1d-report.md`、
  `docs/local/vcn-p1d-acceptance.md`、`docs/local/vcn-p1c-boot-check-report.md`、
  `docs/JOURNAL.md`（`vcn-p0`/`vcn-p1`/`vcn-p1b`/`vcn-p1c`/`vcn-p1d` 条目）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p1e-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p1e` 条目（单独提交） | 否 |

明确未做：未改 `src/`、`tools/`、`Makefile`；未提交 `docs/local` 报告、
`tools/modeset.m`、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`；
未做任何硬件写；未执行 `tools/load.sh`、`efi.sh` 等用户命令。

## 3. 分析

### 3.1 本次 boot 身份与探针存活（同 boot 复核）

- `sysctl -n kern.boottime`：`{ sec = 1798640918, usec = 208329 } Wed Dec 30 22:28:38 2026`
- `nvram boot-args` 含 `-rbgpuvcnfw -rbgpuvcnstat`；`rbgpu-boot=1`、`rbgpu-safe=0`。
- `kmutil showloaded | grep -i rembrandt`：
  `com.rembrandtgpu.plugin (2.0.1) 8888C201-320D-3D17-B2A5-CB273C9557AF`（与 p1d 构建
  UUID 一致）、`com.rembrandtgpu.fb (2.0.1) 8942657C-6EAB-3B5D-A7FA-9BAB940EF613`。
- `ioreg -rl -c RembrandtGPUPeer` 的 `RBGPUDiag`：
  `vcnst_on=1`、`vcnst_wait=0`、`vcnst_refusal=0`、`vcnst_base=32256`（0x7e00）、
  `vcnst_verdict=1`；`vcnst_samples` 单调增加（用户：36 → 54；同 boot 复核：
  130 → 153 → 163 → 182 → 297）。采样器活着，读数不是陈旧快照。
- 六个 VCN 寄存器全为 `4294967295`（0xFFFFFFFF）：
  `vcnst_status`、`vcnst_power`、`vcnst_vcpucntl`、`vcnst_mastint`、
  `vcnst_softrst`、`vcnst_addrconfig`。
- 同一 boot 显示合同未回退：`RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、
  `RBFBReadbackOk=1`。

### 3.2 访问路径与同 boot 阳性对照

`smu13HwRreg(ctx, byte_off)` 的语义是 `byte_off / 4` 转成 dword 索引，然后调用
CGS 读访问器（`cgs+0x40`，`flags=0`；`src/plugin/kern_start.cpp:587-596`）。
探针在 `rbgpu_vcnstat_sample()`（`src/plugin/kern_start.cpp:12366-12417`）里传入
`(RB_VCN_STAT_BASE1_DW + reg) * 4`（`:12392-12397`），所以 dword 索引就是
`0x7e00 + reg`，**没有二次乘 4**；该表达式与同一文件里 MMHUB 的阳性对照路径
（`kFbLocBase * 4`、`kFbLocTop * 4`、`kFbOffset * 4`，`:722-745`）形状完全一致。

同一 boot 的实际阳性对照（经同一个 `g_hw.rreg` / `smu13HwRreg` 读）：

```
"fb_base_reg"=62464   (0x0000F400)
"fb_top_reg"=62591    (0x0000F4FF)
"fb_off_reg"=928      (0x000003A0)
"fb_regs_sane"=1
"gc_fb_base"=62464
"gc_fb_top"=62591
"gc_fb_off"=928
```

这与项目已记录的 carve-out 高 24 位（0xF4_0000_0000..0xF4_FFFF_FFFF）以及
`fb_regs_sane=1` 一致；同一通道在**同一次 boot**里能返回合理的非全 1 读数。
（`fb_base_reg` 的目标 dword 为 `0x1a000 + 0x8ec = 0x1a8ec`，高于 VCN 地址，
同样落在 `window_limit=524288` 的 512 KiB window 内。）

0xFFFFFFFF 不是该 CGS 访问器专用的错误码：它是原始 dword 读的回读值。项目自身
先例（`docs/JOURNAL.md:1480-1514`，2dk）记录：“未解码地址（byte/dword 混淆）
返回 0xffffffff，且该 boot 已证明其无害”；`docs/JOURNAL.md:10366-10383` 也记录
同一访问器读不存在的 hub 1 时全 1、读 hub 0 正常。`rb_vcn_stat_verdict()` 把
status 或 power 为 0xFFFFFFFF 判为 `RB_VCN_STAT_V_UNREADABLE=1`
（`src/common/rb_vcn_stat.h:103,154-170`）。因此本 boot 的全 1 表示“被读的块没有
应答”，而不是访问器抛出了错误。

### 3.3 基址与偏移核对

- 本机 discovery 表（`tests/data/rembrandt-680m-tufa15.bin`，`build/out/rbdump` 输出）：

  ```text
  UVD/VCN      12    0  3.1.1.0     0x7800 0x7e00 0x2403000
  ```

  VCN 实例基址为 `base[0]=0x7800`、**`base[1]=0x7e00`**、`base[2]=0x2403000`（dword）。
- 六个目标寄存器在 `build/re/linux-ref/vcn_3_0_0_offset.h` 中全部是 `_BASE_IDX 1`：
  `mmUVD_POWER_STATUS` 0x0004 / :667-668、`mmUVD_GFX10_ADDR_CONFIG` 0x004a / :759-760、
  `mmUVD_STATUS` 0x0080 / :797-798、`mmUVD_SOFT_RESET` 0x0084 / :805-806、
  `mmUVD_MASTINT_EN` 0x00a1 / :863-864、`mmUVD_VCPU_CNTL` 0x0156 / :1105-1106。
- Linux `SOC15_REG_OFFSET(VCN, 0, reg)` 的语义是 base[base_idx] + reg；本仓库
  `rb_disc_reg()` 正是 `ip->base[base_idx] + reg`（`src/common/rb_discovery.c:283-293`），
  p1d 已有 hosttest 断言 `base[1]==0x7e00`、`rb_disc_reg(mmUVD_STATUS)==0x7e80`。
- 探针的字节地址为 `(0x7e00+reg)*4`：0x1f810（POWER_STATUS）、0x1f928（ADDR_CONFIG）、
  0x1fa00（STATUS）、0x1fa10（SOFT_RESET）、0x1fa84（MASTINT_EN）、0x1fd58
  （VCPU_CNTL），全部在 512 KiB BAR5 内；`g_hw.mmio_len=524288`，`vcnst_refusal=0`，
  地址窗检查已通过。

### 3.4 全 1 的候选解释（按可能性排序）

| 候选 | 评估 | 依据 |
|---|---|---|
| **(a) VCN 块在采样时仍被 power-gate/clock-gate/未初始化** | **最可能**：同一访问器、同一 boot 对 MMHUB 返回 0x62464/0x62591；VCN 六个独立寄存器持续全 1；Apple 的 VCN 引擎对象存在但 VIDEO 端尚无任何提交/客户端（历史 `contextVideoCount 0`），块未上电时读回 0xFFFFFFFF 与项目先例一致 | `kern_start.cpp:587-596, 722-749, 12392-12397`；`JOURNAL.md:1480-1514, 10366-10383, 73529, 73558` |
| **(e) 固件未被 PSP 接受/未真正加载，导致块保持未上电** | 与 (a) 的读数不可区分；本 boot 没有任何 PSP 响应/加载状态读数；`vcnfw_hits=1` 只证明目录查询返回了对象，不证明 PSP 接受 | `kern_start.cpp:20859-20875`；`vcn-p1c` 报告 §3.4 |
| **(c) CGS 访问器对 VCN 这类块有额外限制/返回全 1** | 无直接证据；该访问器是裸 dword 索引读，MMHUB 同 boot 阳性对照正常，窗口内；但仍需用 MM_INDEX/BAR5 直读交叉验证才能完全排除 | `kern_start.cpp:587-596`；`JOURNAL.md:10366-10383` |
| **(b) VCN base 用错（0x7e00 应为 0x7800 等）** | **排除（按源码）**：六个寄存器全 `_BASE_IDX 1`，discovery `base[1]=0x7e00`，`rb_disc_reg` 语义一致；可在下一步用 base[0] 读作旁证 | `vcn_3_0_0_offset.h` 上述行；`rb_discovery.c:283-293`；`rbdump` |
| **(d) 探针把偏移乘了两次 4** | **排除**：传参是 `(0x7e00+reg)*4`，访问器内 `/4`；同形状的 MMHUB 阳性对照返回正确值 | `kern_start.cpp:587-596, 743-745, 12392-12397` |

### 3.5 旁证：Apple 是否在 boot 初始化 VCN；`vcnfw_hits=1` 是谁查的

- **引擎对象存在**：本 boot `IOKitDiagnostics` 的 `Classes` 映射：
  `AMDRadeonX6000_AMDVCN3HWEngine=2`、`AMDVCN2DecChannel=2`、`AMDVCN2EncChannel=3`、
  `AMDVCN2EncRing=2`、`AMDVCN2EncLLQ* =2/2`、`AMDVCN3Unified*=0`，与 3ftp-b 基线一致。
  JOURNAL 3ftp-b 记录 `AMDNavi21Hardware::allocateHWEngines` 分配 2 个
  `AMDVCN3HWEngine`（无 capability 门），`AMDHardware::initializeHWEngines` 会遍历
  slot 调用 `vt[0x118]`（`JOURNAL.md:73538-73542`）。
- 静态查看（本机 25G429 `build/re/AMDRadeonX6000`）：`AMDVCN3HWEngine::initHardware`
  @ `0xbe4a976` 不直接读写 VCN 寄存器，而是把请求转给 `this+0x250` 的 helper 的
  `vt[0x118]`；`AMDVCN3HWEngine::init` @ `0xbe4a65a` 也把 `esi=0xc`（12 = VCN HWIP）
  传给 helper 的 `vt[0x58]`。**对象被构造/初始化不等于寄存器块已上电**；本 boot 全 1
  读数说明采样时刻 VCN 寄存器块没有应答。
- **`vcnfw_hits=1` 的含义**：hook 在 `AMDFirmwareDirectory::getFirmware`
  （`kern_start.cpp:20859-20875`），只有 `name=="ativvaxy_vcn3_1.dat"` 且成功返回
  自建 `AMDFirmware` 对象时才 `rbgpu_diag_inc("vcnfw_hits")`。本 boot 该值为 1 且
  整个 boot 保持 1，说明 Apple 的固件目录路径在 boot 早期请求过一次该名字
  （HWLibs 固件加载/引擎初始化链路，`AmdTtlServices::getFirmware` →
  `AMDFirmwareDirectory::getFirmware`），注入路径工作；它不说明 PSP 是否接受，也
  不说明采样时刻 VCN 仍上电。`RBGPULog` 512 行环已被覆盖（本 boot grep `vcnfw` 无
  命中），无法从日志恢复精确时间。
- **历史 JOURNAL**：未找到“VCN 未上电/未使用”的专门记录（grep 无命中）；与 VCN
  有关的历史记录是固件缺失日志（`JOURNAL.md:12956-12957`）以及 3gva 的
  “`Commands Submitted 0` / `contextVideoCount 0`”（`JOURNAL.md:73529,73558`），
  后者支持“VCN 还没有被任何视频客户端启动”的旁证。

## 4. 构建与静态验证

- 本任务无源码改动，无需 break-it / 重新构建。
- 复核基线：`env -u DYLD_INSERT_LIBRARIES make hosttest` → `hosttest: all passed`
  （未改动的基线）。
- 复核 discovery：`build/out/rbdump tests/data/rembrandt-680m-tufa15.bin` 输出 VCN
  3.1.1 与 `base[1]=0x7e00`。

## 5. 实机/用户验证

- 用户回报（逐字，本 boot）：`vcnst_status/power/vcpucntl/mastint/softrst/addrconfig`
  全部 `4294967295`；`vcnst_samples` 36 → 54（sleep 4 后）；`vcnst_verdict=1`；
  `vcnfw_hits=1`、`vcnfw_hooked=1`、`vcnfw_refusal=0`、`vcnfw_size=574800`；
  `RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1`。
- 同 boot 子代理只读复核：`vcnst_samples` 130 → 153 → 163 → 182 → 297；
  `vcnst_refusal=0`、`vcnst_wait=0`、`vcnst_base=32256`、`vcnst_verdict=1`；
  `fb_base_reg=62464`、`fb_top_reg=62591`、`fb_off_reg=928`、`fb_regs_sane=1`；
  `vcnfw_hits=1`；VCN 引擎/通道计数与基线一致。**所有值一致，未出现采样器停摆或
  地址窗拒绝。**
- 未验证项：PSP 是否接受固件、VCN 在上电后是否能读到非全 1 的状态、解码/视觉输出。

## 6. 风险与遗留

- 当前无法用现有六个寄存器区分 (a) 电源门控 vs (e) 固件未导致块上电 vs (c) 访问器
  限制；因为它们都表现为同一个全 1 读回。
- **最小只读方案（建议下一步，不在本报告中改代码）**：
  1. 在 `rbgpu_vcnstat_sample()` 同一采样里加一个**已知良好寄存器**阳性对照：
     经同一个 `g_hw.rreg` 读 GC `GB_ADDR_CONFIG`（base[0]=0x1260，dword
     `0x13de`，历史值 `0x242`；或 MMHUB `FB_LOCATION_BASE`，本 boot 已读得
     `0xF400`）。若阳性对照正常而 VCN 仍全 1，则 (c)/(d) 在当时被排除，指向
     (a)/(e)。
  2. 同一采样里顺手读 VCN `base[0]=0x7800` 的 `mmUVD_STATUS`/`UVD_POWER_STATUS`
     （0x7880/0x7804 dword），与 base[1] 对照；若 base[0] 有值而 base[1] 全 1，
     才需重审 base 选择；若两者全 1，base 不是原因。
  3. 用既有只读 probe（`RembrandtProbe` 的 `k_rreg`/MM_INDEX 路径）或一个只读
     探针对同一字节地址（如 0x1fa00）做一次直读交叉验证；若直读非全 1 而 CGS
     全 1，问题在 (c) 访问器。
  4. 若上述都确认通道正常且仍全 1：保持采样器运行，尝试一次用户级视频解码/播放
     客户端（只读观察，不改 2cc/默认行为），看 `vcnst_*` 是否在某时刻变为非全 1；
     这才能测试“Apple 懒上电”。若始终全 1，才把 PSP/固件接受问题作为主嫌疑并
     设计 PSP 状态读路径。
- 回滚路径：`sudo tools/efi.sh bootarg remove -rbgpuvcnstat -rbgpuvcnfw`（如不再
  需要）后重启（用户执行）。
- 需总指挥决定：是否批准在 p1f 中只加只读阳性对照与 base[0] 读数（默认行为不变、
  需重新构建安装），以及是否先执行上面的第 3 项交叉验证。

## 7. 子代理结论

- **本 boot 不构成“PSP 拒绝/未接受固件”的证据。** 注入路径仍成立
  （`vcnfw_hits=1`、`vcnfw_refusal=0`、`vcnfw_size=574800`）。
- 六个 VCN 寄存器全 1 的正确解读是：**通过同一已验证可用的 CGS 读通道，按
  discovery `base[1]=0x7e00` 和 Linux `_BASE_IDX 1` 地址读到“该块无应答”**；
  最可能解释是 VCN 在采样时仍 power-gate/未初始化（(a)），(e) 固件未导致上电
  或 (c) 访问器限制尚不能完全排除；(b) 错 base 与 (d) 二次乘 4 已按源码/阳性对照
  排除。
- 是否可进入下一阶段：**Phase 1 硬件侧验收仍需 p1f 只读对照实验**；当前只能
  记录“注入路径成功、VCN 寄存器暂不可读”。
- 子代理签名/日期：vcn-p1e，2026-12-30。
