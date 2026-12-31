# VCN Phase 2i 验收报告（vcn-p2i）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `171d0f0`，检查提交 `5d86951`。
> 日期：2026-12-31。结论：**静态分析验收通过；VA2 identify 硬编码 AMD ID 白名单不含 0x1681（identify=11 → err=5）。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码/系统改动 | 通过：`5d86951` 仅 `docs/JOURNAL.md` |
| 只读静态 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 关键结论核对

- `AVD_CreateAVDAccelerator`（0x7ffb10b009e0）→ `identify`（0x7ffb10b00d98）：
  `IOConnectCallMethod(sel 0x100)` 输出 +4 的 u16 设备 ID，按硬编码 AMD PCI ID 掩码分派；
  未命中返回 11；调用方 0x7ffb10b00b9a 将 11/12 送清理路径，0x7ffb10b00b43 返回 5。
- 支持集为 AMD ID 子集（约 0x66a0–0x73ff，类 5/10 等），`0x1681` 不在其中 → identify=11 → err=5。
- 其他排除：GVA 参数/config 校验通过；`initDriverCapability` 失败返回 1（修正 p2h）；VA2 内无
  IORegistry/SWIP/VCN 上电门；无签名/entitlement；AppleGVA 先搜 `/Library/GPUBundles/` 再搜
  `/System/Library/Extensions/`；`VTDecoderXPCService` 有 `disable-library-validation`。
- 不是硬件死路，是 Apple VA2 白名单。

## 3. 下一步（报告排序，需用户批准后实施）

1. 进程内 hook `identify` 将 0x1681 映射到 class 10（一次性验证白名单之后是否可行；需注入）。
2. 有效则 `/Library/GPUBundles/` 影子 VA2（从 cache 重建可加载 dylib）。
3. 仍不行则改用自定义 VCN 前端（有 `AMDAccelVCNContext` 符号）。
4. 绝不改系统 cache/SIP。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
