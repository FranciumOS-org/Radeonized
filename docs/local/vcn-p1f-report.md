# VCN Phase 1f 同采样阳性对照与 base[0] 对照报告（vcn-p1f）

> 只读研究/实现。分支 `wujie14-680m`，基线 HEAD `98f262a`（`git status`/`git log`
> 确认）。本报告区分“子代理构建/静态证据”与“用户实机观测”：本阶段**没有新的实机
> 读数**，未写任何硬件寄存器（只读路径本身仅 `g_hw.rreg` 读，无 `wreg`），未 sudo、
> 未装/卸 kext、未改 boot-args、未重启、未 push、未改 `main`。

## 1. 任务与阶段

- 阶段：VCN Phase 1f（在 `-rbgpuvcnstat` 同一次采样中加入已知良好寄存器阳性对照和
  VCN base[0] 对照，用于区分“VCN 块 power-gate/未初始化”与“访问路径/基址错误”）
- 基线提交：`98f262a`（`docs(local): vcn-p1e boot check report and acceptance`）
- 分支：`wujie14-680m`
- 对应方案/文档：`docs/local/vcn-plan.md`、`docs/local/vcn-p1d-report.md`、
  `docs/local/vcn-p1d-acceptance.md`、`docs/local/vcn-p1e-boot-check-report.md`、
  `docs/local/vcn-p1e-acceptance.md`、`docs/JOURNAL.md`（`vcn-p0`/`vcn-p1`/`vcn-p1b`/
  `vcn-p1c`/`vcn-p1d`/`vcn-p1e` 条目）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_vcn_stat.h` | 新增 base[0]、GC 阳性对照地址常量、`rb_vcn_stat_b0_dw()`、`rb_vcn_stat_ctl_gbaddr_dw()`、`rb_vcn_stat_ctl_alive()`、`rb_vcn_stat_verdict_ctl()` 与 `RB_VCN_STAT_V_CTL_DEAD=6` | 否（纯常量/纯函数） |
| `src/plugin/kern_start.cpp` | `rbgpu_vcnstat_sample()` 同采样读取 GC `GB_ADDR_CONFIG`、VCN base[0] `mmUVD_STATUS`/`mmUVD_POWER_STATUS`，发布 `vcnst_ctl_gbaddr`、`vcnst_b0_status`、`vcnst_b0_power`，verdict 改用带对照的函数 | 只读；无写 |
| `tools/hosttest/vcn_stat_test.c` | 新增对照地址、base[0] 地址、对照失效 verdict 等用例 | 否 |
| `tools/hosttest/hosttest.c` | 真实 discovery 表断言新增 `base[0]==0x7800` | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p1f` 条目（单独提交） | 否 |
| `docs/local/vcn-p1f-report.md` | 本报告（不提交） | 否 |

明确未做：未改默认行为（仍只由 `-rbgpuvcnstat` 开启，未加 `rb_defaults.h`）；未改
2cc stub、`-rbgpuhevc`、显示路径、1440 合同；未新增任何 VCN 写路径或 MMIO 映射；
未提交 `docs/local` 报告、`third_party/`、`build*/`、`tools/modeset.m`、`.vscode/`、
`tools/__pycache__/`、`tools/re/__pycache__/`。

## 3. 实现说明

### 3.1 同采样阳性对照：GC `GB_ADDR_CONFIG`

- **地址来源（不猜）**：
  - GC segment 0 在项目里经 `g_hw.rreg` 的写法是 `(0x1260u + reg) * 4`，见
    `src/plugin/kern_start.cpp:28539-28543`、`:28776`、`:23366`；同文件
    `:26911-26929` 记录 2ky 对 `GB_ADDR_CONFIG` 的定义与读法：**dword `0x13de`，
    BASE_IDX 0**，历史实机读数 **`0x242`**（`docs/JOURNAL.md:16374-16405`，
    `rbgpu-ring ... gbac=242`；字段解码 NUM_PIPES=2→4、NUM_PKRS=2→4、
    NUM_SHADER_ENGINES=0→1）。
  - 绝对 dword = `0x1260 + 0x13de = 0x263e`，BAR5 字节偏移 = `0x263e * 4 = 0x98f8`。
    常量定义在 `src/common/rb_vcn_stat.h:57-60`，读语句在
    `src/plugin/kern_start.cpp:12402`（与既有 GC 读路径同形，`rreg` 内部再 `/4`）。
  - 既有 2ky 代码通过 Apple 编码 id `0x13DE0000000B` 读同一寄存器
    (`src/plugin/kern_start.cpp:26929,29229,29243-29247`)；本探针改用同一
    `g_hw.rreg` 的 `(seg0 + dword) * 4` 直读，地址语义与 2dl 四次确认的
    `seg0=0x1260` 一致。
- **发布键**：`vcnst_ctl_gbaddr`（`kern_start.cpp:12415`）。
- **期望值**：`0x242`（`RB_VCN_STAT_CTL_GBADDR_EXPECTED`）。若读到 `0xFFFFFFFF`，
  `rb_vcn_stat_ctl_alive()` 为 0，`rb_vcn_stat_verdict_ctl()` 返回
  `RB_VCN_STAT_V_CTL_DEAD=6`，**不得据此判 VCN**：这只说明同一采样的读通道/阳性
  对照失效，VCN 读数不再携带含义。`vcnst_ctl_gbaddr` 发布原值，报告和判读表要求先
  核对它（期望 `0x242`）再读 VCN 键。
- 同 boot 旧的 MMHUB 阳性对照 `fb_base_reg`/`fb_top_reg`/`fb_off_reg`/`fb_regs_sane`
  保持原样（`kern_start.cpp:722-749`），不删除；GC 对照是**同一采样内**的新增证据。

### 3.2 VCN base[0] 对照

- **地址来源**：本机 discovery 表（`tests/data/rembrandt-680m-tufa15.bin`，
  `build/out/rbdump`）为 `UVD/VCN 12 0 3.1.1.0 bases 0x7800 0x7e00 0x2403000`，
  `base[0]=0x7800`（`docs/local/vcn-p1e-boot-check-report.md:84-90`；
  `tools/hosttest/hosttest.c:735-737` 现已同时断言 `base[0]` 与 `base[1]`）。
  寄存器偏移：`mmUVD_POWER_STATUS 0x0004`（`_BASE_IDX 1`，
  `build/re/linux-ref/vcn_3_0_0_offset.h:667-668`）、`mmUVD_STATUS 0x0080`
  （`_BASE_IDX 1`，同文件 `:797-798`）。
- **地址**：按 base[0] 计算的 dword 为 `0x7800 + 0x0080 = 0x7880` 和
  `0x7800 + 0x0004 = 0x7804`，字节偏移 `0x1e200` 和 `0x1e010`
  （`rb_vcn_stat.h:164-172`；`kern_start.cpp:12403-12404` 读取，`:12416-12417` 发布）。
  注意：这两个寄存器在 Linux 是 `_BASE_IDX 1`；这里用 base[0] 读是**对照探针**，
  不是 Linux 正确地址，只用于判断“块在另一个段是否应答”。
- **发布键**：`vcnst_b0_status`、`vcnst_b0_power`。
- **如何区分**：
  - 阳性对照 `vcnst_ctl_gbaddr` 正常（非 `0xFFFFFFFF`，期望 `0x242`）且
    base[1] 的 VCN 六寄存器仍全 `0xFFFFFFFF` 时：
    - base[0] 两个寄存器只要出现**非全 1**（尤其可解码的非全 1 值）→ base[1] 选择/
      别名可疑（“base[1] 选错/块从另一个段应答”），先重审 base 选择与发现表；
    - base[0] 也全 `0xFFFFFFFF` → 两个候选 base 都不应答，**base 不是原因**，指向
      “整块无应答”（power-gate/未初始化，或访问路径/固件原因）。
  - 若 `vcnst_ctl_gbaddr==0xFFFFFFFF`（`vcnst_verdict==6`）→ 对照失效，以上两者
    都不能判，先查读通道/窗口/采样器。
  - base[0] 的读数不是成功判据：即使非全 1，也只说明该段有响应，不能代替
    Linux `base[1]` 的 `vcnst_verdict=4` 判据。

### 3.3 纯函数与 verdict

- `rb_vcn_stat_verdict_ctl(raw, ctl_gbaddr)`（`rb_vcn_stat.h:205-210`）：对照
  `ctl_gbaddr != 0xffffffff` 时委托原 `rb_vcn_stat_verdict(raw)`；否则返回
  `RB_VCN_STAT_V_CTL_DEAD=6`。原 `rb_vcn_stat_verdict()` 保留不变，兼容 p1d 用例。
- 更新后的 verdict 表：0=NONE（未采样），1=UNREADABLE（status 或 power 全 1，
  且对照有效），2=OFF（status==power==0），3=BUSY，4=VCPU_IDLE
  （`(status & 7)==0x2`），5=OTHER，**6=CTL_DEAD（阳性对照全 1，VCN 读数无效）**。
- 探针仍只在 `-rbgpuvcnstat` 且非 stock 时启用；窗口检查复用 `dw_max`（VCN 最大
  dword 0x7f56 覆盖 0x263e 与 0x7880），不新增写路径、不新增映射。

## 4. 构建与静态验证（子代理执行，非实机）

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `env -u DYLD_INSERT_LIBRARIES make hosttest` | 通过：`hosttest: all passed`；`vcn_stat` 新增 12 条用例全 ok（共 33 条 ok），无 FAIL/error |
| 真实表校验 | 同上 | 通过：真实 discovery 表断言 VCN `base[0]=0x7800`、`base[1]=0x7e00`、`rb_disc_reg(status)=0x7e80` |
| break-it 1 | 把 `rb_vcn_stat_ctl_alive()` 改为恒返回 1 | 真实 FAIL：`FAIL vcn_stat: control alive unless all ones`、`FAIL vcn_stat: all-ones positive control is CTL_DEAD, not UNREADABLE`、`FAIL vcn_stat: dead control wins even with null raw`；无 `error:`；恢复后通过 |
| break-it 2 | 把 `RB_VCN_STAT_BASE0_DW` 由 `0x7800` 改 `0x7e00` | 真实 FAIL：`FAIL vcn_stat: GC GB_ADDR_CONFIG control is seg0 0x1260 + dword 0x13de`、`FAIL vcn_stat: base[0] UVD_STATUS resolves to dword 0x7880`、`FAIL vcn_stat: base[0] UVD_POWER_STATUS resolves to dword 0x7804`；无 `error:`；恢复后通过 |
| plugin 构建 | `env -u DYLD_INSERT_LIBRARIES make plugin` | 成功（仅既有 `-Wsign-conversion`/`-Wshadow` 警告，无新增 error） |
| 产物 UUID | `dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU` | `562A15E7-75BC-30A2-81CC-335ED89A0229 (x86_64)` |
| 产物 SHA-256 | `shasum -a 256 ...` | `b156922bc21f5840518853cf16cc59946974aebfd720a45f09c65430289ac816` |
| 依赖检查 | `kmutil libraries -p build/out/RembrandtGPU.kext \| grep -c SystemKernelExtensions.kc` | **0** |
| plist 检查 | `grep -c IOGraphicsFamily src/plugin/Info.plist` | **0** |

## 5. 实机/用户验证（由用户执行，子代理未执行）

> 本阶段没有实机读数。以下步骤需用户在自己的工作树执行；助手不执行 sudo、不装/卸
> kext、不改 boot-args、不重启。安装前先确认基线已重新构建（UUID 应为
> `562A15E7-75BC-30A2-81CC-335ED89A0229`）。

### 5.1 安装与武装 token

```sh
env -u DYLD_INSERT_LIBRARIES make hosttest
env -u DYLD_INSERT_LIBRARIES make plugin
dwarfdump --uuid build/out/RembrandtGPU.kext/Contents/MacOS/RembrandtGPU
kmutil libraries -p build/out/RembrandtGPU.kext | grep -c SystemKernelExtensions.kc  # 期望 0
grep -c IOGraphicsFamily src/plugin/Info.plist                                      # 期望 0
sudo tools/efi.sh install
sudo tools/efi.sh bootarg add -rbgpuvcnstat
# 保留 -rbgpuvcnfw（若之前已 add，无需重复；不要移除它，否则固件注入不发生）
# 重启
```

重启后先确认本次 boot 与 token：

```sh
sysctl -n kern.boottime
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnfw'
nvram boot-args | tr ' ' '\n' | grep -x -- '-rbgpuvcnstat'
nvram rbgpu-boot; nvram rbgpu-safe
kmutil showloaded | grep -i com.rembrandtgpu
```

### 5.2 只读采集

```sh
# 1) 全部 vcnst_* 键（数字在 ioreg 中是十进制；可 printf '0x%x\n' 转十六进制）
ioreg -rl -c RembrandtGPUPeer | \
  grep -aoE '"(vcnst_[a-z0-9]+|vcnfw_[a-z]+|armed|arm_why)" ?= ?[0-9]+' | sort -u

# 2) 采样器存活：隔 4 秒再读，vcnst_samples 应增加约 +2
ioreg -rl -c RembrandtGPUPeer | \
  grep -aoE '"vcnst_(samples|status|power|vcpucntl|mastint|softrst|addrconfig|ctl_gbaddr|b0_status|b0_power|verdict|refusal|wait)" ?= ?[0-9]+'

# 3) 显示合同不回退
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

### 5.3 新键与判读表

| 键 | 期望/含义 |
|---|---|
| `vcnst_ctl_gbaddr` | 同采样 GC `GB_ADDR_CONFIG`，历史期望 **0x242**（595 十进制）。读到 `4294967295`（0xFFFFFFFF）即阳性对照失效，VCN 读数不可用于判定 |
| `vcnst_b0_status` | VCN base[0]=0x7800 的 `mmUVD_STATUS`（dword 0x7880）原始值；与 base[1] 的 `vcnst_status` 对照 |
| `vcnst_b0_power` | VCN base[0]=0x7800 的 `mmUVD_POWER_STATUS`（dword 0x7804）原始值 |
| `vcnst_verdict` | 0 NONE；1 UNREADABLE（对照有效且 VCN status/power 全 1）；2 OFF；3 BUSY；4 VCPU_IDLE；5 OTHER；**6 CTL_DEAD（对照全 1）** |
| `vcnst_refusal` | 0 正常；1 无 `g_hw.rreg`；2 地址越窗；3 timer 分配失败 |
| `vcnst_samples` | 应每 2 秒单调增加（rule 31） |

判读顺序：

1. 先看 `vcnst_ctl_gbaddr`：若为 `4294967295` 或 `vcnst_verdict==6` → **对照失效，
   停止判读 VCN**，先排查采样器/读通道/窗口。
2. 对照正常（`vcnst_ctl_gbaddr` 非全 1，最好等于 `0x242`）：
   - base[1] 六寄存器仍全 `0xFFFFFFFF`（`vcnst_verdict==1`），且
     `vcnst_b0_status`/`vcnst_b0_power` **也全 `0xFFFFFFFF`** → 两个候选 base 都无
     应答，base 选择不是原因；指向“整块 power-gate/未初始化/固件未使其上电”，
     访问器限制仍只能由后续直读交叉验证排除。
   - base[1] 全 1 但 `vcnst_b0_status` 或 `vcnst_b0_power` **非全 1** → base[1] 选择/
     别名可疑，重审 base 选择与发现表（注意 base[0] 读的是 Linux `_BASE_IDX 1`
     寄存器，仅作对照）。
   - `vcnst_verdict==4`（status bit1=1、bit2=0）→ 按 p1d 判据是硬件侧 VCPU 起动信号
     （仍不等于解码/视觉成功）。
3. `vcnst_b0_*` 不是成功判据，不能替代 Linux base[1] 的 `vcnst_verdict=4`。

### 5.4 回滚

```sh
sudo tools/efi.sh bootarg remove -rbgpuvcnstat
# 若不再需要固件注入，再移除 -rbgpuvcnfw；
# 重启
```

`-rbgpuvcnstat` 关闭时探针不采样、不安装 timer、不读硬件寄存器；移除 token 并重启
即可回滚，无需重建 kext。若 EFI 配置异常：`sudo tools/efi.sh restore` 或按既有
OpenCore 备份启动。

## 6. 风险与遗留

- **未闭合**：本阶段只有构建/静态证据，无实机读数；`vcnst_ctl_gbaddr` 与
  `vcnst_b0_*` 的真实值需用户按 §5 采集后回报。PSP 是否接受固件、VCN 是否已上电
  仍未证。
- 若实机对照正常而 VCN 仍全 1，下一步才考虑用既有 `RembrandtProbe`/MM_INDEX 只读
  路径对同一字节地址（如 0x1fa00）做直读交叉验证，以及触发一次用户级解码客户端
  观察是否离开全 1（均需另案批准）。
- **构建工作区**：用户未提交文件 `tools/modeset.m`、`.vscode/`、缓存目录未纳入
  本次提交。
- 需总指挥决定：是否以 p1f 实机结果（对照 + base[0] 对照）作为 Phase 1 硬件侧下一步
  的判断依据。

## 7. 子代理结论

- 是否达成阶段目标：是（同采样 GC `GB_ADDR_CONFIG` 阳性对照与 VCN base[0] 对照已
  实现；纯函数 verdict 新增 `CTL_DEAD=6`；hosttest 全过且 2 项 break-it 有真实 FAIL；
  plugin 构建 UUID `562A15E7-75BC-30A2-81CC-335ED89A0229`，依赖/plist 检查通过）。
- 是否可进入下一阶段：等待用户实机只读采集（§5）后再由总指挥判定；不把构建/静态
  证据写成实机结果。
- 子代理签名/日期：vcn-p1f，2026-12-30。
