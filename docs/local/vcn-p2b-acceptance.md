# VCN Phase 2b 验收报告（vcn-p2b）— 静态调查通过

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`，基线 `de6f894`，提交 `32b92b4`。
> 日期：2026-12-31。结论：**调查验收通过；VT 仍 no 的直接原因是加速器节点缺少视频属性，而非 VA 驱动按 PCI 匹配失败。**

## 1. 范围核对

| 项 | 结果 |
|---|---|
| 无源码改动 | 通过：`32b92b4` 仅 `docs/JOURNAL.md` |
| 只读系统查询 | 通过（plist/缓存/日志只读） |
| 未越界/未提交用户文件 | 通过 |

## 2. 调查结论核对

- `AMDRadeonVADriver(2).bundle` 是用户态 `BNDL`，Info.plist 无 IOKit 匹配；绑定在加速器 personality 的
  `IODVDBundleName=AMDRadeonVADriver2` 上；官方 Navi21 personality `IOPCIMatch` 不含 0x1681；
  当前 accelerator 节点由 Radeonized 插件 personality 实例化（`src/plugin/Info.plist`，含 0x16811002），
  但缺 `IODVDBundleName`/`IOGVACodec`/`IOGVAHEVCDecode/Encode` 等视频属性。
- `VTIsHardwareDecodeSupported` no 的排序：1) 加速器节点缺 `IOGVAHEVCDecode/IOGVAHEVCEncode/IOGVACodec/`
  `IODVDBundleName`（`-rbgpuhevc` 补 HEVC 能力已证 HEVC 会变 YES）；2) 缺 `IODVDBundleName` → VA 驱动未被选择；
  3) H.264 无 GVA AVC 插件，AVD 只匹配 AppleAVD（不适用）；4) 固件已加载，引擎上电是后续障碍。
- 建议：新增默认关闭的 `-rbgpuvahw`（需 `-rbgpuvcnfw`），在 `configureDevice`（0xbdc3e56）后补官方 Navi21
  视频属性到 accelerator 节点并记录 was/set/readback，一次 opt-in boot 读取 ioreg 与 `vtcaps`。

## 3. 下一步

- 实现 `vcn-p2c`：`-rbgpuvahw` opt-in 视频属性注入（默认关、只改节点属性、不写硬件寄存器），
  hosttest/break-it/构建后由用户实机验证 `vtcaps` 与 ioreg。
- 编码（2cc）与 HEVC 会话待此之后。

## 4. 签名

签名：Particle-1（总指挥） 日期：2026-12-31
