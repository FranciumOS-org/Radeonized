# VCN Phase 2e 验收报告（vcn-p2e）— 构建通过，实机待采集

> 总指挥：Particle-1（总指挥）。分支 `wujie14-680m`。基线 `a5df322`，提交 `df6d576`。
> 日期：2026-12-31。结论：**工具实现/构建验收通过**；实机带 `-rbgpuvcnstat` 的对照待采集。

## 1. 验收对象

- 报告：`docs/local/vcn-p2e-report.md`（不提交）
- 提交：`df6d576`（`tools/vtdec.m`、`Makefile`、`docs/JOURNAL.md`）

## 2. 范围与安全核对

| 检查项 | 结果 |
|---|---|
| 不动内核插件/无新 token | 通过：仅 userspace 工具 + Makefile target |
| 只读/不写寄存器 | 通过：仅 VideoToolbox session 创建与解码 |
| 码流来源 | 软件 `VTCompressionSession`（禁硬件）编码合成 NV12 帧 → 喂硬件要求解码 session |
| 判读 | `session err`、`frames decoded`、`pixel checksum`；结论 `OK/SESSION_FAILED/NO_FRAMES/MISMATCH`（`err 0` 只表示 session 创建成功） |
| 未提交用户文件/产物 | 通过 |

## 3. 构建与当 boot 试跑（子代理）

- `env -u DYLD_INSERT_LIBRARIES make vtdec` 成功，产物 `build/out/vtdec`（总指挥复核存在且最新）。
- 当前 boot（无 `-rbgpuvcnstat`）试跑：H.264 软件编码 3 帧成功，硬件要求解码 session `err -12913`
  （`kVTVideoDecoderNotAvailableNowErr`）、0 帧；HEVC 软件编码成功，解码 `err 1`、0 帧；
  均 `SESSION_FAILED`。**该结果只证明工具如实上报失败**，说明能力已宣告但硬件解码尚不可用。

## 4. 用户实机采集步骤（待执行）

```sh
sudo tools/efi.sh bootarg add -rbgpuvcnstat      # 保留 -rbgpuvcnfw -rbgpuvahw
# 重启，等 10 秒
ioreg -rc RembrandtGPUPeer | grep -aoE '"(vahw_[a-z0-9_]+|vcnst_[a-z0-9_]+)" ?= ?[0-9]+' | sort -u
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"vcnst_[a-z0-9_]+" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：`vtdec` 输出 `OK`（全部帧、尺寸/亮度一致）才叫硬件解码成功；同时 `vcnst_verdict` 离开
1/2（变为 4/3/5）且 `vcnst_status/power/vcpucntl` 离开全 1 = VCN 上电迹象；`ctl_gbaddr` 应保持 0x242。
若仍 `SESSION_FAILED`：记录 err 与 vcnst 快照，进入下一轮静态分析（VA 驱动/AVD probe）。

回滚：`sudo tools/efi.sh bootarg remove -rbgpuvcnstat` 后重启。

## 5. 结论

- **工具验收通过**；实机判定待用户 §4 读数。

签名：Particle-1（总指挥） 日期：2026-12-31（静态/构建部分）
