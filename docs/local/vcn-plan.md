# VCN 硬件编解码研究总计划（wujie14-680m）

> 总指挥：Particle-1（总指挥）。分支：`wujie14-680m`。基线提交：`dfc3b40`。
> 本计划只在本地区分支生效，不推远端、不改 `main`。

## 0. 目标与铁律

- 目标：Rembrandt 680M（1002:1681 rev 0x06）VCN 硬件编解码可用；先 H.264 解码，
  再 HEVC；最终 VideoToolbox/Safari/播放器/会议软件识别并调用硬件解码/编码。
- 铁律：
  - 所有新硬件写必须 opt-in boot token、默认关闭、记录回滚路径；默认状态保持
    显示/图形加速可用（1440 合同、1280/1440/1600 档不得回退）。
  - 阶段门：上一阶段验收通过才进入下一阶段；“编译通过/写成功”不是硬件成功。
  - 禁止 sudo、安装/加载 kext、改 boot-args、重启、push、改 main；用户执行实机步骤。
  - 不提交用户未提交文件：`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。
  - 睡眠/唤醒不支持，VCN 方案不得依赖睡眠。

## 1. 已知基线（待 Phase 0 复核，不当作结论）

- Apple `AMDRadeonX6000` 中 `AMDVCN3HWEngine` 2 个实例、`AMDVCN2DecChannel` 2、
  `AMDVCN2EncChannel` 3、`AMDVCN2EncRing` 2 等（3ftp-b/3gva 记载）。
- 历史日志：`HWLibs: Firmware ativvaxy_vcn3_1.dat not found in directory, for deviceId 0x1681`。
- `AMDVCN2EncChannel::allocateMemoryResources` 曾被 stub 为 true（2cc）。
- `VTCopyVideoEncoderList` 15 个 encoder 均无 `IsHardwareAccelerated`；
  hardware-required `VTCompressionSessionCreate` 返回 -12908。
- AppleGVA machine gate（board-id 命中 `hwe`/`facetimeLPEnc`）通过；
  `configureDevice` 中 `MM_EnableHEVCDecode`/`MM_EnableHEVCEncode` 两个属性未发布
  是当时的候选缺口（3gva）。
- sibling 660m-Metal 据称 VCN 3.1 decode 可用、encode 不可用（仅线索）。

## 2. 阶段计划

### Phase 0 — 硬件架构研究与决策门（只读）

- 进入条件：README 基线确认；分支/HEAD 记录（`dfc3b40`）。
- 必做：
  1. 确认 VCN IP 版本（3.1.x 具体型号）—— 用 Linux amdgpu 源、驱动字符串、
     Apple kext 符号/寄存器表交叉确认，不接受日志单句结论。
  2. 整理 VCN 寄存器映射表（与 `src/common/rb_regs.h` 风格一致：每个偏移注明
     Linux 来源文件/宏）、firmware 文件要求、ring/fence/中断、命令处理机制。
  3. Linux amdgpu 对应代码位置清单（`amdgpu_vcn.*`、`vcn_v3_0.*`、PSP/TOC、
     firmware 名 `amdgpu/...`），以及本芯片实际走哪条（VCN 3.1 vs 3.0 版本宏）。
  4. Apple 驱动视频引擎符号：`AMDVCN3HWEngine`、`AMDVCN2DecChannel`、
     `AMDVCN2EncChannel`、`AMDVCN2EncRing`、`AMDVCN3Unified*`，以及固件加载
     路径（HWLibs / `ativvaxy_vcn3_1.dat` 查找来源）。
  5. **决策门**：评估”让 Apple 现有 AMDRadeonX6000 VCN 栈工作“的可行性：
     - `ativvaxy_vcn3_1.dat` 是什么（Linux 哪个 firmware 文件、如何打包/命名）；
     - Apple 的固件加载路径（HWLibs 查哪个目录、缺失是否 fatal、能否由项目侧补齐）；
     - 若能补齐：Phase 1 改为”验证 Apple 栈不再报缺固件”，Phase 2/3 变为验证
       Apple 已有 decode/encode 路径（可大幅缩短）；
     - 若不可行：给出自写 VCN 栈的证据化理由（工作量、风险、寄存器白名单需求）。
  6. 未知清单与风险表。
- 禁止：任何源码改动、任何硬件写、安装/加载、重启。
- 交付物：
  - `docs/local/vcn-p0-hardware-report.md`（IP 版本、寄存器映射表、Linux 参考位置、
    Apple 符号、固件路径分析、决策门结论与推荐路线、未知清单）。
  - `docs/JOURNAL.md` 追加 `vcn-p0` 条目（子代理提交）。
  - 子代理不提交 `docs/local` 报告（总指挥审阅后提交）。
- 验收标准：上述各节都有证据（文件:行号 / 符号+地址 / 命令输出），决策门有明确
  结论与两路线对比；没有越界写；`make hosttest` 仍通过（无代码改动时只需确认基线）。

### Phase 1 — 固件加载（待 Phase 0 决策门后细化）

- 进入条件：Phase 0 验收通过，且决策门选定路线。
- 内容：按选定路线准备/补齐固件（注明来源、许可、校验），证明固件进入硬件
  （只读寄存器状态/ioreg/日志），如需要最小写入必须列出寄存器白名单、来源证据、
  读写验证与回滚设计并获用户批准。
- 验收：固件已加载的硬件证据；如走 Apple 栈：不再出现 firmware 缺失日志；
  hosttest/break-it/构建 UUID。

### Phase 2 — 底层命令队列（仅自写 VCN 路径）

- 进入条件：Phase 1 验收通过且路线为自写栈。
- 内容：VCN ring、DMA、内存映射、中断/fence；最小任务提交与完成回执。
- 验收：最小任务完成回执可读、不影响显示/图形加速。

### Phase 3 — 独立视频解码

- 进入条件：Phase 2 验收通过（或 Phase 0 选择 Apple 栈时的验证路线）。
- 内容：先 H.264 再 HEVC；独立测试程序输出帧与参考对比；硬件提交/完成证据。
- 验收：硬件实际执行（非软件回退）、输出帧正确。

### Phase 4 — 接入 macOS

- 进入条件：Phase 3 验收通过。
- 内容：优先让 Apple VCN/VideoToolbox/AppleGVA 路径识别并选中硬件解码器；
  必要时修复 `configureDevice` 的属性发布缺口（需 Phase 0 证据支撑）。
- 验收：系统信息/日志/VideoToolbox 显示硬件解码被选中，播放器实际硬件解码。

### Phase 5 — 硬件编码与完整验证

- 进入条件：Phase 4 验收通过。
- 内容：H.264/HEVC 编码；VideoToolbox、Safari、常见播放器、会议软件逐项验证。
- 验收：编码输出正确且硬件执行；软件列表逐项实测。

## 3. 文档与流程

- 子代理报告：`docs/local/vcn-<tag>-report.md`，按
  `docs/local/subagent-report-template.md`；区分构建/静态证据与用户实机观测。
- 验收：`docs/local/vcn-<phase>-acceptance.md`，含核对表、结论与签名。
- 每步更新 `docs/local/README.md` 索引、当前状态、变更列表。
- 子代理 tag：`vcn-p0`、`vcn-p0a`…`vcn-p1`…；不复用旧 `3bnd-*`。
- 子代理中断/限流：等待约 100 秒后以同一 `task_id` 续跑同一会话。
