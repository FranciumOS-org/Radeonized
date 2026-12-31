# VCN Phase 2f 检查验收报告（vcn-p2f）

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `60d5215`，检查提交 `e529130`。
> 日期：2026-12-31。结论：**检查报告验收通过；解码失败点在 AppleGVA `AVDCreateGPUAccelerators` 上层，VCN 未上电是其结果。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`e529130` 仅 `docs/JOURNAL.md` |
| 只读日志/系统查询 | 通过 |
| 未越界/未提交用户文件 | 通过 |

## 2. 证据核对

- 用户回报：`vtdec` H.264 `-12913`、HEVC `1`、0 帧；VCN 键全 0xFFFFFFFF（`verdict=1`）、
  `ctl_gbaddr=0x242`、`samples` 递增；显示合同正常。
- 报告：`-12913` = `kVTVideoDecoderNotAvailableNowErr`；内层 `GVAVideoDecoder signalled err=-12900`；
  HEVC 为同一上游 `GVA ERROR: Error creating the virtual accelerator`；日志中
  `AVDCreateGPUAccelerators: Error loading GPU renderer`（VTDecoderXPCService/vtdec/avconferenced 等）。
  全 boot 无 `LoadAllGPUAccelerators` 行。
- AppleGVA 静态：`0x7ffa0c5ed01c` 调 `0x7ffa0c5ecbac` 取 AVD 列表，空列表即报错（0x7ffa0c5ed07b → 0xa）。
- 官方 Navi21 无需 `IOGVADeviceNodeName/IOGVACaps/IOGVAEngine`；live 节点已含解码所需 GVA 键；
  2cc stub 只影响编码通道，不是当前解码障碍。

## 3. 下一步（报告建议）

1. （最先，只读、无需重启）深挖 AppleGVA AVD 列表为何为空：谁填充 `0x7ffa43422140`、
   `0x7ffa0c5ecbac` 的过滤条件；在 `vtdec` 期间用 `log stream` 观察。
2. 继续 VA2/GVA 失败路径静态分析。
3. 不凭猜测补 `IOGVA*` 键；2cc 留待解码通过之后。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
