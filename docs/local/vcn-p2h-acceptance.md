# VCN Phase 2h 检查验收报告（vcn-p2h）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `bb148fd`，检查提交 `3549f6b`。
> 日期：2026-12-31。结论：**检查报告验收通过；force 已生效并绕过 board-id 门，新失败点在 VA2 `AVD_CreateAVDAccelerator` err=5。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`3549f6b` 仅 `docs/JOURNAL.md` |
| 只读日志/静态分析 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 关键证据核对（用户回报 + 报告）

- 用户回报：force 键写入后 `vtdec` H.264 `-12913`、HEVC 从 1→7，仍 0 帧；VCN 全 1、`verdict=1`、`samples` 递增；用户已删除两 key。
- 报告日志（22:06 VTDecoderXPCService）：
  - `GVA info: AVDGetGPUAccelerators, force AMD for flow_id 2` / `14` → **force 生效**；
  - `GVA error: AVD_api.Create failed err=5`（两路）→ `Error creating the physical accelerator`；
  - decoder XPC 路径已无 `Error loading GPU renderer`（旧错误只余 vtdec 另一入口一条）。
- HEVC 1→7 = 已从 virtual accelerator 推进到 physical accelerator；H.264 -12913 为同一 `AVD_api.Create err=5` 的外层映射。
- VA2 静态：`AVD_CreateAVDAccelerator` 在 identify/能力初始化失败路径返回 5；`VAAcceleratorInfo::identify` 默认 11、支持区间不含 Rembrandt `0x1681`（待确认具体子分支）。

## 3. 下一步（报告排序）

1. 只读确认 VA2 `identify` 的输入设备 ID 与 err=5 精确子分支（0x1681 拒绝 vs `initDriverCapability`）。
2. 必要时保留 force 键做 `log stream` + 存活期 `vmmap` 补 VA2 证据。
3. 不再补 `IOGVA*` 或改 board-id。
4. 若确认 VA2 不支持 Rembrandt → 需批准新代码（VA2 支持表/identify hook 或替代 VA 后端）。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
