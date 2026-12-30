# VCN Phase 1e 检查验收报告（vcn-p1e）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `e640b23`。
> 验收对象：`docs/local/vcn-p1e-boot-check-report.md`（子代理 vcn-p1e，JOURNAL `29488db`）。
> 日期：2026-12-30。结论：**检查报告验收通过；本 boot 读数不构成 PSP 拒绝证据，Phase 1 硬件侧仍未证。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`29488db` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过：工作区仅用户原有未提交文件与未提交报告 |
| 未做硬件写/未 sudo/未重启 | 通过（只读分析报告） |

## 2. 总指挥独立复核（同一 boot）

| 读数 | 实测 |
|---|---|
| 已装载插件 | `8888C201-320D-3D17-B2A5-CB273C9557AF`（vcn-p1d） |
| 探针采样器 | `vcnst_on=1`、`vcnst_refusal=0`、`vcnst_wait=0`、`vcnst_base=32256`（0x7e00）、`vcnst_samples` 持续递增（用户 36→54；复核 466） |
| VCN 六寄存器 | 全部 `4294967295`（0xFFFFFFFF）；`vcnst_verdict=1`（UNREADABLE） |
| 同通道阳性对照 | `fb_base_reg=62464 (0xF400)`、`fb_top_reg=62591 (0xF4FF)`、`fb_off_reg=928`、`fb_regs_sane=1` —— 同一 `g_hw.rreg` 路径工作正常 |
| 注入路径 | `vcnfw_on=1`、`vcnfw_hooked=1`、`vcnfw_hits=1`、`vcnfw_refusal=0`、`vcnfw_size=574800` |
| 显示合同 | `RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1` |

## 3. 报告结论核对

- 访问路径核对正确（`smu13HwRreg` byte_off/4；无二次乘 4；偏移与 discovery base[1]=0x7e00 及 Linux `_BASE_IDX 1` 一致）——通过。
- 全 1 的候选排序：最可能 (a) VCN 块 power-gate/未初始化；(e) PSP 未接受固件与之不可区分；
  (c) 访问器限制未完全排除；(b)(d) 已按源码与阳性对照排除——合理，接受。
- `vcnfw_hits=1` 只证明固件目录查询命中一次，不等于 PSP 接受——与 vcn-p1c 一致，接受。
- 报告没有把全 1 写成“PSP 拒绝”，结论边界正确。

## 4. 结论与下一步

- **检查报告验收通过**；本 boot 证据：注入路径成立，VCN 寄存器块无应答（全 1），
  **不能判定为 PSP 拒绝**，也**不能判定为固件加载成功**。Phase 1 硬件侧仍未证，阶段门不放开。
- 下一步（需用户批准后派子代理 `vcn-p1f`，只读、默认行为不变）：
  1. 在同一采样内加同通道阳性对照（GC `GB_ADDR_CONFIG` 0x13de 期望 0x242，或复用本 boot
     的 `FB_LOCATION_BASE` 0xF400）并随 VCN 读数一起发布；
  2. 同采样读 VCN `base[0]=0x7800` 的 `UVD_STATUS`/`UVD_POWER_STATUS` 作 base 对照；
  3. 若仍有全 1，用既有 probe/MM_INDEX 只读路径对同一字节地址（0x1fa00）交叉验证；
  4. 以上确认通道正常后，再考虑在保持采样器运行下触发一次用户级解码客户端观察是否离开全 1
     （需另案批准，不写寄存器）。
- 当前 boot 可保留 `-rbgpuvcnstat -rbgpuvcnfw` 以便下一步；回滚为移除两个 token 后重启。

## 5. 签名

签名：Particle-1（总指挥） 日期：2026-12-30
