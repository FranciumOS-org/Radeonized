# VCN Phase 1g 检查验收报告（vcn-p1g）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `d531ad6`，检查提交 `51417c3`。
> 日期：2026-12-30。结论：**检查报告验收通过；整块 VCN 无应答，PSP 接受与否仍未证。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`51417c3` 仅 `docs/JOURNAL.md` |
| 未越界/未提交用户文件 | 通过 |
| 未做硬件写/未 sudo/未重启 | 通过 |

## 2. 总指挥复核（同 boot）

| 读数 | 值 | 判读 |
|---|---|---|
| `vcnst_ctl_gbaddr` | 578 = 0x242 | 同采样 GC `GB_ADDR_CONFIG` 阳性对照，正常 |
| `vcnst_b0_status` / `vcnst_b0_power` | 0xFFFFFFFF / 0xFFFFFFFF | VCN base[0]=0x7800 也全 1 |
| `vcnst_status/power/vcpucntl/mastint/softrst/addrconfig` | 全 0xFFFFFFFF | VCN base[1]=0x7e00 全 1 |
| `vcnst_samples`、`verdict`、`refusal`、`base`、`wait` | 递增、1、0、32256、0 | 采样器正常，地址窗无拒绝 |
| 注入路径 | `vcnfw_on=1 hooked=1 hits=1 refusal=0 size=574800` | 目录注入成立 |
| 显示合同 | `RBFBScaledActive=Yes`、`RBFBAmtrFlipPitchBad=0`、`RBFBReadbackOk=1` | 未回退 |

## 3. 结论核对

- 阳性对照通过 + base[0]/base[1] 均全 1：**排除**通用读通道/地址窗/地址算术/仅 base[1] 选错；
  指向 VCN 整块无应答（未上电/未初始化最可能）。
- 仍不能证明或否定 PSP 接受了 `ativvaxy_vcn3_1.dat`；`vcnfw_hits=1` 仅证目录查询命中。
- 报告边界正确，未越界。

## 4. 结论与下一步建议

- **检查报告验收通过**。Phase 1 硬件侧仍未证；阶段门不放开。
- 当前 boot 可保持（只读、refusal=0、显示合同正常），无需立即回滚。
- 下一步（只读，无需新代码）：在保持采样器运行下做一次用户级 VideoToolbox/播放器解码尝试，
  前后对比 `vcnst_*`（判据：VCN 键离开全 1 且 `vcnst_ctl_gbaddr` 仍 0x242）；
  若仍全 1，不能据此判 PSP 拒绝。
- 另可派子代理做**静态**分析：Apple 何时/是否调用 VCN `initHardware`、是否需 decode 客户端或
  `-rbgpuhevc` 才会上电；以及 PSP 只读状态路线（需批准、严禁 mailbox 写）。

## 5. 签名

签名：Particle-1（总指挥） 日期：2026-12-30
