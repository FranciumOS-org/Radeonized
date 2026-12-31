# VCN Phase 2d 检查验收报告（vcn-p2d）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `a1d3ed2`，检查提交 `0574308`。
> 日期：2026-12-31。结论：**检查报告验收通过；“Apple 栈视频属性/能力已接通”成立；实际解码/编码/VCN 上电未证。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`0574308` 仅 `docs/JOURNAL.md` |
| 只读分析/系统查询 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 证据核对（用户回报 + 报告）

- `vahw_set=63=0x3f`（六个 setProperty 位全成功）、`vahw_dec/enc/readback_*=3`、`caps_*=2`、
  `was_*=0`；ioreg 中六个官方 Navi21 视频属性都在（`IODVDBundleName`、`IOGVACodec`、
  `IOGVAHEVCDecode/Encode`、两个 capabilities）。
- `vtcaps`：DECODE H.264 YES / HEVC YES（此前全 no）；LIST 18 encoders、3 hardware
  （Apple H.264 (HW)、Apple HEVC (HW)、Apple Muxed Alpha-Apple HEVC (HW)）；
  硬件要求 encode session H.264/HEVC `-12903`（kVTInvalidSessionErr）。
- VA 驱动：`vmmap` 显示 `VTEncoderXPCService`/`avconferenced` 映射了
  `AMDRadeonVADriver2`（日志 0 行不是证据）。
- VCN 上电未观测：本 boot 未带 `-rbgpuvcnstat`（`vcnst_on=0`）。
- 2cc stub 仍无条件返回 true；解码通道未被 stub；编码失败点在 `AVFQTXENC_CreateInstance`，
  2cc 只是嫌疑。

## 3. 下一步（报告建议，按风险）

1. **(A)** 新增只读 H.264/HEVC `VTDecompressionSession` 探针（hardware-required，检查帧输出）
   配合 `-rbgpuvcnstat` 观察 VCN 寄存器是否离开全 1（引擎上电）。需要小工具 + 一次重启。
2. **(B)** 解码明确后，实现 `-rbgpuvcn2ccreal` opt-in 真实 `allocateMemoryResources`，
   看 encode `-12903` 是否消失。
3. `-rbgpuvahw` 保持默认关闭，可随时移除 token 回滚。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
