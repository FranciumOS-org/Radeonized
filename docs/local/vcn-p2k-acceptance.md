# VCN Phase 2k 检查验收报告（vcn-p2k）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `14c170f`，检查提交 `03a1ab2`。
> 日期：2026-12-31。结论：**检查报告验收通过；“VA2 identify 白名单可绕过”已实机证实；新失败点在 AVD 创建后的流属性设置。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`03a1ab2` 仅 `docs/JOURNAL.md` |
| 只读分析 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 关键证据核对

- 用户回报日志：`vashim: loaded`、`patched=1`、两次 `forwarding AVD_CreateAVDAccelerator`；
  `AVD_api.Create failed err=5` 消失 → identify 白名单已绕过，AVD Create 成功、`initDriverCapability` 通过。
- 新失败：HEVC `Couldn't set the stream resolution` → err -12907（AppleGVAHEVCDecoder 设属性 0x11 失败）；
  H.264 `GVAVideoDecoder signalled err=-12900` 为 Create 成功后的 VT 层属性/会话拒绝。
- VCN 仍全 0xFFFFFFFF、`verdict=1`、`samples=5145`、`ctl_gbaddr=0x242`。
- 最可能原因：class 10（Navi 23 / VCN 3.0）能力表与 Rembrandt VCN 3.1.2 不匹配；device-id 二次检查基本排除。
- 用户已删除 defaults 并移除影子 bundle（已按回滚步骤完成）。

## 3. 下一步（报告排序）

1. shim 改试其他 class：class 8（0x73bf）→ class 9（0x73df）→ 旧 class 5/7/6；判据是
   `Couldn't set the stream resolution` 是否消失、`vtdec` err 是否变化；
2. 若仍失败：包装/记录 AVD 方法表回调，定位属性 0x11 的 VA2 函数与返回码；
3. 未到 `CreateVcnContext` 前不动 VCN。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
