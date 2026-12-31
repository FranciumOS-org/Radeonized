# VCN Phase 2e 报告：只读 VideoToolbox 硬件解码探针 `vtdec`（vcn-p2e）

> 分支 `wujie14-680m`，基线 HEAD `a5df322007d16ec9a42800685d8688c0d7855a30`（`git rev-parse HEAD` 确认）；工作区另有用户文件 `tools/modeset.m`（已修改）、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入提交。
> 本任务为**只读 userspace 工具实现 + 构建验证 + 当前 boot 试跑**；未改 `src/` 插件逻辑，未写任何硬件寄存器/mailbox，未 sudo、未安装/卸 kext、未改 boot-args、未重启、未 push、未改 main；未读 NootedRed/NootRX。无新的 VCN 实机读数（VCN 上电观测需用户按 §5 执行）。
> 提交范围：仅 `tools/vtdec.m`、`Makefile`、`docs/JOURNAL.md`；本报告与 `docs/local` 不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2e（只读 VideoToolbox 硬件解码探针，用于验证 `-rbgpuvahw` 之后真实解码，并配合 `-rbgpuvcnstat` 观察 VCN 上电）
- 基线提交：`a5df322`
- 分支：`wujie14-680m`
- 对应文档：`docs/RULES.md`、`docs/local/vcn-plan.md`、`docs/local/vcn-p2c-report.md`、`docs/local/vcn-p2d-acceptance.md`、`docs/local/vcn-p2d-boot-check-report.md`、`docs/local/vcn-p1d-report.md`（§5）；参考 `tools/vtcaps.m` 与 `Makefile` 的 `vtcaps` target（`:864`）。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `tools/vtdec.m` | 新增：只读 VideoToolbox 硬件解码探针（合成码流 → 硬件要求解码 session → 帧校验） | 否（仅 VideoToolbox API；不直接映射/读写任何寄存器） |
| `Makefile` | 新增 `vtdec` target → `build/out/vtdec`（紧随 `vtcaps` 之后） | 否 |
| `docs/JOURNAL.md` | 追加 `vcn-p2e` 条目（仅提交该文件） | 否 |
| `docs/local/vcn-p2e-report.md` | 本报告（不提交） | 否 |

明确未做：未改 `src/` 插件/kext/fbkext 逻辑；未新增/修改 token；未安装/卸载 kext；未改 boot-args；未重启；未写 VCN 寄存器/mailbox；未改显示路径；未提交 `build/`、`docs/local`、用户文件。

## 3. 实现说明

### 3.1 工具设计

`tools/vtdec.m`（`clang -O2 -Wall -Wextra -fobjc-arc`，链接 Foundation / VideoToolbox / CoreMedia / CoreVideo / CoreFoundation）：

1. **合成码流来源（方案 a）**：使用**软件** `VTCompressionSession` 编码合成帧。编码 session 的 specification 显式设 `kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder = false`，不要求硬件编码；默认 320×240、3 帧、每帧关键帧（`MaxKeyFrameInterval=1`、禁止重排）。每帧为 NV12（`420v`）渐变（亮度 40..190，逐帧偏移 14，色度中性 128），由 `CVPixelBufferCreate` + `CVPixelBufferIOSurfacePropertiesKey` 分配。**不读取外部 `.h264`/`.hevc` 文件**（工具无 `--file` 选项）。
2. **硬件要求解码 session**：从编码得到的 `CMSampleBuffer` 取 `CMVideoFormatDescription`，用 `kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder = true` 调用 `VTDecompressionSessionCreate`。**不写任何寄存器**，不直接打开 VCN；只走公开 VideoToolbox API。
3. **投递与统计**：对每个编码 sample 调用 `VTDecompressionSessionDecodeFrame`，随后 `VTDecompressionSessionWaitForAsynchronousFrames`。解码回调中：
   - 计帧数；
   - 取每帧宽高、像素格式 fourcc；
   - 计算亮度均值（平面 YUV 取 plane 0；非平面按 32 位像素 RGB 近似）；
   - 累加 `pixel checksum`（所有解码帧亮度字节/近似值之和，`uint64` 十六进制）。
4. **对照源**：编码前从源 CVPixelBuffer 计算源亮度均值；结束时比较
   - 解码帧数 == 编码帧数；
   - 每帧宽高 == 源（320×240）；
   - 解码亮度均值与源亮度均值差 ≤ 6.0（有损编码容差）；
   - 回调无错误、submit/wait 返回 0。
5. **CLI**：`--codec h264|hevc|both`（默认 both）、`--size W H`（默认 320×240）、`--frames N`（默认 3）。退出码 0 仅当全部通过。

### 3.2 输出判读表

| 输出/字段 | 判读 |
|---|---|
| `encode session err: N` / `verdict: ENCODE_SESSION_FAILED` | 连软件编码 session 都没创建成功（与本任务硬件解码无关，先修环境） |
| `encode: err N, frames M` | 软件编码结果；`err != 0` 或 `frames 0` 时不会进入解码 |
| `decode session err (hardware-required): N` | 硬件要求解码 session 创建失败：如 `-12913`=`kVTVideoDecoderNotAvailableNowErr`、`-12908`=`kVTCouldNotFindVideoDecoderErr`、`-12903`=`kVTInvalidSessionErr`；这是 **session 创建失败**，不是解码成功 |
| `frames decoded: 0 / N` + `verdict: NO_FRAMES` | session 创建成功（err 0）但无解码输出 —— **未解码** |
| `frames decoded: N / N` 且 `decoded luma mean` 与 `source` 相差 ≤6 且尺寸匹配 + `verdict: OK` | 有帧输出且与源一致；配合 `-rbgpuvcnstat` 才能称“硬件解码成功” |
| `verdict: MISMATCH` | 有帧但帧数/尺寸/亮度不一致，不能宣称成功 |
| 输出中的 `pixel checksum: 0x...` | 解码亮度累计校验和；`0x0` 伴随 0 帧表示没有输出，不得当作成功 |

**关键原则**：`decode session err 0` 只叫“session 创建成功”；只有 `frames decoded > 0` 且校验一致才叫解码成功；`vtdec` 本身不读 VCN 寄存器，`vcnst_*` 由插件采样键提供。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| 分支/基线 | `git rev-parse HEAD` / `git branch --show-current` | `a5df322007d16ec9a42800685d8688c0d7855a30` / `wujie14-680m` |
| 工具构建 | `env -u DYLD_INSERT_LIBRARIES make vtdec` | 成功；产物 `build/out/vtdec`（`-Wall -Wextra` 无告警） |
| Makefile target | `make vtdec` → `$(OUT)/vtdec` | 新增于 `vtcaps` 之后，遵守既有 target 写法 |
| 当前 boot 试跑（**无** `-rbgpuvcnstat`） | `env -u DYLD_INSERT_LIBRARIES ./build/out/vtdec` | 执行正常，退出码 1；H.264：软件编码 3 帧成功，**decode session err `-12913`**，`frames decoded: 0 / 3`，`pixel checksum: 0x0`，`verdict: SESSION_FAILED`；HEVC：软件编码 3 帧成功，**decode session err `1`**，`frames decoded: 0 / 3`，`pixel checksum: 0x0`，`verdict: SESSION_FAILED` |
| 硬件访问 | 工具源码审计 | 仅 `VTCompressionSessionCreate`/`VTDecompressionSessionCreate`/`DecodeFrame` 等 VideoToolbox API；无 MMIO/寄存器/mailbox 调用，无 `sudo` |

当前 boot 试跑记录（原样输出摘要）：

```text
vtdec: H.264 320x240, 3 synthetic frame(s) via software encode
  encode: err 0, frames 3
  encoded stream: 320x240 codec 'avc1'
  decode session err (hardware-required): -12913
  source: 3 frame(s), luma mean 128.28
  frames decoded: 0 / 3
  pixel checksum: 0x0
  verdict: SESSION_FAILED (err -12913)

vtdec: HEVC 320x240, 3 synthetic frame(s) via software encode
  encode: err 0, frames 3
  encoded stream: 320x240 codec 'hvc1'
  decode session err (hardware-required): 1
  source: 3 frame(s), luma mean 128.28
  frames decoded: 0 / 3
  pixel checksum: 0x0
  verdict: SESSION_FAILED (err 1)
```

**试跑风险评估与结论**：工具只创建 userspace VideoToolbox session；未观测到任何解码输出、未写寄存器。当前 boot 未开 `-rbgpuvcnstat`，因此不能观测 VCN 是否被尝试上电。该试跑证明：工具可执行、软件编码可用、硬件要求解码 session 在当前 boot 以 `-12913`（H.264）和 `1`（HEVC）被拒绝，输出如实报告失败；**不证明硬件解码**。试跑未引起可见系统异常。

## 5. 实机/用户验证

用户步骤（需要用户执行，助手不执行）：

```sh
sudo tools/efi.sh install        # 插件无改动，可跳过，如果已装 5194557F 也可以
sudo tools/efi.sh bootarg add -rbgpuvcnstat   # 保留 -rbgpuvcnfw -rbgpuvahw
# 重启，等 10 秒
./build/out/vtdec
sleep 2
ioreg -rc RembrandtGPUPeer | grep -aoE '"(vcnst_[a-z0-9_]+)" ?= ?[0-9]+' | sort -u
ioreg -l -w0 -c RBAMDFramebuffer | grep -E 'RBFBScaledActive|RBFBAmtrFlipPitchBad|RBFBReadbackOk'
```

判读：

| 观测 | 期望/判读 |
|---|---|
| `vcnst_verdict` | 从本 boot 的 1/2 变为 4（VCPU idle）或 3/5 = 引擎有活动迹象；仍为 1/2 或 `vcnst_samples` 不增长 = 未上电/未触发 |
| `vcnst_status` / `vcnst_power` / `vcnst_vcpucntl` | 离开全 `0xFFFFFFFF`（如 `vcnst_status & 0x7 == 0x2`、`vcpucntl CLK_EN=1/BLK_RST=0`）= VCN 上电证据；全 1 = 不可读/未上电 |
| `vcnst_ctl_gbaddr` | 对照 0x242（与 GC `GB_ADDR_CONFIG` 一致为旁证，不是成功判据） |
| `vtdec` 输出 | 只有 `frames decoded: N / N` 且 `verdict: OK`（尺寸、亮度一致）才叫“解码成功”；`SESSION_FAILED`/`NO_FRAMES` 如实上报失败 |
| 组合判读 | `vtdec` 输出帧 + 校验一致 **且** `vcnst_verdict` 离开 1/2（4 或 3/5）才叫“硬件解码成功”；**单有 session 创建成功不算** |
| `RBFBScaledActive` / `RBFBAmtrFlipPitchBad` / `RBFBReadbackOk` | 与基线一致（1440 合同不回退） |
| 回滚 | `sudo tools/efi.sh bootarg remove -rbgpuvcnstat` 后重启；`-rbgpuvahw` 按需保留/移除 |

**未验证项**：本任务没有用户实机读数；`-rbgpuvcnstat` 开启后的 `vtdec` 实际解码结果、VCN 上电读数均待用户执行 §5 后回报。当前 boot 的 `-12913`/`1` 是在未开 VCN 采样器配置下的 session 拒绝，不能外推为下一 boot 的结论。

## 6. 风险与遗留

- **未闭合 1**：当前 boot 硬件要求解码 session 创建即失败（H.264 `-12913`，HEVC `1`）。这是用户态工具观测；是否因 VCN 未上电/VA 驱动内部拒绝、是否开启 `-rbgpuvcnstat` 的 boot 表现不同，仍需用户一次 opt-in boot。
- **未闭合 2**：HEVC 返回 `1`（`kCVReturnInvalidArgument` 或 VT 通用参数错误）与 H.264 的 `-12913` 不同，需在 `-rbgpuvcnstat` boot 中记录原始输出和 `vcnst_*` 读数后再分析，不把它当作“HEVC 解码器不存在”的定论。
- **未闭合 3**：`vtdec` 不直接验证 VT 选择的是硬件解码器还是软件回退（spec 要求 hardware，但最终由 VT/GVA 决定）；硬件执行证据需配合 `-rbgpuvcnstat` 的 VCN 状态变化或后续更直接证据。
- **未闭合 4**：未实现 `--file`（外部 `.h264`/`.hevc`）路径；当前只用合成软件编码码流。若用户有特定码流，需另加。
- 回滚路径：本任务无 kernel/boot-arg 改动；下个 boot 若开启 `-rbgpuvcnstat`，移除该 token 重启即可。工具文件可留在源码树，不影响默认行为。
- 需要总指挥决定：是否安排用户执行 §5 的 `-rbgpuvcnstat` boot 并回传 `vtdec` 与 `vcnst_*` 读数。

## 7. 子代理结论

- 已实现只读 `tools/vtdec.m`（软件编码合成帧 → 硬件要求 `VTDecompressionSession` → 帧数/尺寸/亮度/校验和输出与判定），新增 `Makefile` target `vtdec`，构建成功并产出 `build/out/vtdec`。
- 当前 boot 试跑：工具正常执行并如实报告 `decode session err` 与 `verdict: SESSION_FAILED`（H.264 `-12913`，HEVC `1`，均 0 帧）；未写硬件寄存器、未改动插件/内核逻辑。
- 是否达成阶段目标：是（工具/构建/静态与最小实跑验证完成）；实际硬件解码与 VCN 上电证据待用户按 §5 执行。
- 是否可进入下一阶段：等待用户 `-rbgpuvcnstat` boot 读数后由总指挥判定。
- 子代理签名/日期：vcn-p2e，2026-12-31
