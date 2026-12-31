# VCN Phase 2k 检查报告：shim 越过 identify 白名单，失败推进到 AppleGVA 的 stream resolution 属性设置（vcn-p2k）

> 分支 `wujie14-680m`，HEAD `14c170f`（`git rev-parse --short HEAD` 确认）；工作区另有用户既有改动
> `tools/modeset.m`（已修改）、`.vscode/`、`tools/__pycache__/`、`tools/re/__pycache__/`，未纳入。
> 本任务为**只读分析**：未改源码/测试/Makefile，未 sudo，未安装/卸载 kext，未改 boot-args，未重启，
> 未 push，未改 main；未运行 `vtdec`；未读 NootedRed/NootRX；未做任何 GPU/PSP/VCN 寄存器或 mailbox 写。
> 提交范围：仅 `docs/JOURNAL.md` 追加 `vcn-p2k` 条目；本报告与 `docs/local` 不提交。

## 1. 任务与阶段

- 阶段：VCN Phase 2k（vcn-p2j 影子 VA2 shim 实机结果只读分析）
- 基线提交：`14c170f`
- 分支：`wujie14-680m`
- 背景文档：`docs/RULES.md`、`docs/local/vcn-p2i-va2-identify-report.md`、
  `docs/local/vcn-p2j-va2-shim-report.md`、`docs/local/vcn-p2j-acceptance.md`、
  `docs/local/vcn-p2h-boot-check-report.md`；`docs/JOURNAL.md` 的 `vcn-p2h`/`vcn-p2i`/`vcn-p2j` 条目。
- 实机配置（用户提供）：本 boot 带 `-rbgpuvcnfw -rbgpuvahw -rbgpuvcnstat`，插件 5194557F…；
  用户将 `build/vashim/AMDRadeonVADriver2.bundle` 复制到 `/Library/GPUBundles/`，设置 force defaults，
  运行 `vtdec`；测试后已删除 defaults 并移除该 bundle。
- 回答的问题：shim/patch 是否生效并越过 identify 白名单；HEVC `Couldn't set the stream resolution`
  与 H.264 `GVAVideoDecoder err=-12900` 的新失败点和层；是否 class 10 能力表不匹配 / 其他 device-id
  检查 / VCN 未初始化；下一步方案与排序。

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `docs/local/vcn-p2k-boot-check-report.md` | 新建本报告（不提交） | 否（只读分析） |
| `docs/JOURNAL.md` | 追加 `vcn-p2k` 条目（仅提交该文件） | 否 |

明确未做：未改源码/测试/Makefile；未改 boot-args；未安装/卸载 kext；未 sudo；未重启；未 push；
未运行 `vtdec`；未做任何 GPU/PSP/VCN 寄存器或 mailbox 写；未读 NootedRed/NootRX。

## 3. 结论（基于用户日志与本机静态）

### 3.1 shim/patch 生效、越过了 identify 白名单

用户日志逐字：

```text
vashim: loaded pid=41199
vashim: real VA2 handle=0x6851fa988 create=0x7ffb29b409e0 destroy=0x7ffb29b9d16c
vashim: patched=1 base=0x7ffb29b40000 site=0x7ffb29b40df2 0fb705cbabea32 -> b8ff7300009090 (forced device-id 0x73ff, class 10)
GVA info: AVDGetGPUAccelerators, force AMD for flow_id 2
vashim: forwarding AVD_CreateAVDAccelerator
(vtdec H.264 decode session err -12913; frames 0)
... GVAVideoDecoder signalled err=-12900 at <>:1128
... GVA info: force AMD for flow_id 14
vashim: forwarding AVD_CreateAVDAccelerator
[HEVC] GVA ERROR: Couldn't set the stream resolution
[HEVC] GVA info: Successfully disposed ... physical accelerator
(vtdec HEVC decode session err -12907; frames 0)
```

判读：

1. **shim 加载与 patch 都成功**：`vashim: loaded` / `patched=1`，base/site 与 p2j 一致
   （site = image+0xdf2 = identify+0x5a，原 7 字节读回替换成功）；`forwarding AVD_CreateAVDAccelerator`
   出现在两个 flow（2/14），说明影子 bundle 确实被 AppleGVA 选中并调用了导出函数。
2. **`AVD_api.Create failed err=5` 消失**：日志中没有该行。按 AppleGVA 静态，`AVD_CreateAVDAccelerator`
   返回 0 才走 `testl %eax,%eax; je 0x7ffa0c5ec931` 成功分支；p2i 已证明 err=5 只能由 identify
   返回 11 的路径产生。现在没有 err=5，且 HEVC 打印 `Successfully disposed ... physical accelerator`
   （物理 accelerator 已创建后释放），说明 **identify 返回 class 10、`initDriverCapability` 返回 0，
   `AVD_CreateAVDAccelerator` 成功返回 0**。
3. **走到哪一步**：VA2 成功路径（`0x7ffb10b00cad`–`0x7ffb10b00d76`）在 `rbx` 上填好 AVD 方法表
   （偏移 `0x8..0x80`，含 `0x7ffb10b05e32`、`0x7ffb10b0535e` 等），然后 `0x7ffb10b00d73`
   `xorl %r12d,%r12d` 返回 0。因此已经过 `identify` + `initDriverCapability` 的用户态加速器创建；
   **但 VA2 的 Create 本身不建立 VCN 上下文**（p2i 已核查）；本 boot 没有 `CreateVcnContext`/`Vcn2` 日志，
   VCN 寄存器仍全 `0xFFFFFFFF`、`vcnst_verdict=1`、`samples=5145`、`ctl_gbaddr=0x242`，
   证明失败点仍在 VCN 之前，VCN 没有被上电/触达。

### 3.2 新失败点：HEVC `Couldn't set the stream resolution`

静态定位（本机 AppleGVA `__TEXT` base `0x7ffa0c5c9000`）：

- 错误串 `"[HEVC] GVA ERROR: Couldn't set the stream resolution \n"` 在
  `0x7ffa0c6aeaf3`（`0x7ffa0c6aeb05` 起是正文）；唯一 RIP-relative 引用在
  **`0x7ffa0c6714fe`**（`lea 0x3d5ee(%rip),%rsi`），位于 AppleGVA 函数
  **`0x7ffa0c6710a9`** 内。VP9 有平行分支（串 `0x7ffa0c6ae257`，引用 `0x7ffa0c66fa3d`）。
- 该函数在 `0x7ffa0c6714d3`–`0x7ffa0c6714f1` 做：
  `movq (%r12),%rdi; xor esi; mov $1,%edx; mov $0x11,%ecx; lea -0x88(%rbp),%r8;
  callq *0xb0(%r14); testl %eax,%eax; je ...`。即对一个 GVA 解码器对象调用属性设置
  （属性 ID **0x11**）；返回非 0 时打印上面的字符串，然后
  `0x7ffa0c67151f: movl $0xffffcd95,%r12d` = **-12907**（`kVTCouldNotCreateInstanceErr`）。
- `0x7ffa0c6710a9` 还在 `0x7ffa0c6711f1` 从 `0x20(%rbx)` 读 class 并与 `0xa` / `0x8` 比较，
  写入 `0x24(%rbx)`：class 10 → 2、class 8 → 1、其他 → 0。这是 AppleGVA 自己按 class
  改变后续解码器行为的分支，说明 class 选择不仅影响 VA2，也影响 GVA 侧路径。
- 因此 HEVC 的 -12907 不是 VCN 错误，也不是 VA2 Create 失败；是 **VA2 加速器已成功创建后，
  AppleGVA 设置 stream resolution（属性 0x11）时，该 GVA 对象/回调返回非 0，AppleGVA 放弃并
  返回 -12907**。`Successfully disposed ... physical accelerator` 与“Create 成功、随后属性失败”
  完全一致。

### 3.3 新失败点：H.264 `GVAVideoDecoder signalled err=-12900`

- 日志中 `GVAVideoDecoder signalled err=-12900 at <>:1128` 由 **VideoToolbox 的 GVAVideoDecoder
  包装层**抛出（`GVAVideoDecoder` 串在 `0x7ff8158b119d` 等，VideoToolbox `__TEXT` base
  `0x7ff81525e000`；日志子系统 `com.apple.coremedia`），`-12900 = kVTPropertyNotSupportedErr`
  （`VTErrors.h:29`）。
- **与之前差别**：p2h 时同样有 `-12900`，但其前一行是 `AVD_api.Create failed err=5`，即
  accelerator 创建失败；本次 `err=5` 消失、`vashim: forwarding AVD_CreateAVDAccelerator` 后
  AVD Create 成功，`-12900` 现在发生于 **AVD 创建之后的新阶段**（同 HEVC 一样，是后续属性/会话
  设置被拒），外层 `VT-DS -12913` 仍是 VT 对 decoder 创建失败的归一化映射。
- AppleGVA 文本里没有 `-12900` 立即数；该错误由 VideoToolbox/GVA 包装层对下层回调结果的
  映射产生。当前证据只能定位到这一层，不能静态钉死到某个 GVA 属性 ID（H.264 没有 HEVC 的
  `[HEVC]` 错误串）；但“Create 已成功 + 随后属性拒绝”与 HEVC 的机制同型。**不能把 -12900 再
  归因于 identify/AVD Create。**

### 3.4 假设排序（按证据强度）

1. **class 10 的 VA2 能力表/家族表与 Rembrandt VCN 3.1.2 不匹配（最可能）**：
   - `getExtraIdInfo`（`0x7ffb10b01694`）按 `edi`（class）做 0..10 的跳转表
     （`0x7ffb10b016c9` `cmpl $0xa,%edi; ja default`），class 10 是独立分支；class 10 对应
     Navi 23 代（VCN 3.0），不是 Rembrandt 的 VCN 3.1.2。`identify`/`initDriverCapability` 能过，
     只说明 class 10 被接受；后续属性/解码时钟/引擎能力是否匹配未验证。
   - AppleGVA 自己在 `0x7ffa0c6711f1` 按 class 10 vs 8 vs 其他设置不同 flag，说明换 class
     会改变实际解码器路径，class 10 不一定是最合适的选择。
2. **VCN 尚未初始化/上电（直接原因与 1 相关，但不是独立证据）**：
   - VCN 仍全 `0xFFFFFFFF`；VA2 Create 成功路径不建立 VCN 上下文；HEVC 的失败发生在属性设置，
     还没到 `CreateVcnContext`。因此不能说是“VCN 硬件拒绝”，但能确定后续若要解码必须先建立
     VCN 上下文；如果 class 10 能力表让 GVA 认为不需要/不支持该属性，就会停在这里。
3. **VA2 依据全局 device-id 0x1681 再检查（基本排除）**：
   - 全 VA2 文本只有 **1** 个 RIP-relative 引用指向全局 device-id 字段 `0x7ffb439ab9c4`：
     `0x7ffb10b00df2`（即被 shim patch 的那条 `movzwl`）；另两处引用的是结构体基址
     `0x7ffb439ab9c0`（`0x7ffb10b00dbc` identify 输出指针、`0x7ffb10b016bf` getExtraIdInfo），
     不是 +4 的 device-id。因此没有“另一处按 0x1681 分支”的直接静态证据；若有，也只会是
     全局结构里的其他字段（非 device-id）。

## 4. 证据汇总

| 检查 | 结果 |
|---|---|
| 基线/分支 | `14c170f` / `wujie14-680m`（`git rev-parse --short HEAD`） |
| shim 生效 | `vashim: loaded`、`patched=1 ... 0fb705cbabea32 -> b8ff7300009090`；两次 `forwarding AVD_CreateAVDAccelerator`（flow 2/14） |
| err=5 消失 | 本次日志无 `AVD_api.Create failed err=5`；HEVC 有 `Successfully disposed ... physical accelerator`；VA2 成功返回路径 `0x7ffb10b00cad..0xd76` 返回 0 |
| VA2 成功路径 | AVD 方法表写入 `rbx+0x8..0x80`；`0x7ffb10b00d73` 清零 r12d；`initDriverCapability` `0x7ffb10b00c71` 返回 0 |
| HEVC 失败点 | GVA 函数 `0x7ffa0c6710a9`；错误串 `0x7ffa0c6aeaf3` 被 `0x7ffa0c6714fe` 引用；属性调用 `0x7ffa0c6714ea callq *0xb0(%r14)`，ID=0x11；失败后 `0x7ffa0c67151f mov $0xffffcd95` = -12907 |
| HEVC 类分支 | AppleGVA `0x7ffa0c6711f1` 读 `0x20(%rbx)`；class 10→`0x24`=2，class 8→1，其他→0 |
| H.264 失败层 | `GVAVideoDecoder` 串 `0x7ff8158b119d`（VideoToolbox base `0x7ff81525e000`）；-12900=`kVTPropertyNotSupportedErr`；发生在 Create 成功之后 |
| class 表 | `identify` 白名单（p2i 重推）：c0 `0x67c0-0x67c2,0x67c4,0x67c7-0x67ca,0x67cc,0x67cf-0x67d0,0x67df`；c1 `0x67e0-0x67e1,0x67e3,0x67e7-0x67e9,0x67eb,0x67ef,0x67ff`；c2 `0x6860-0x6864,0x6867-0x686e,0x687f`；c3 `0x69a0-0x69a3,0x69af`；c4 `0x66a0-0x66a3,0x66a7,0x66af`；c5 `0x7310,0x7312,0x7318-0x731b,0x731f`；c6 `0x7360`；c7 `0x7340-0x7341,0x7343,0x7347`；c8 `0x73a0,0x73a2-0x73a3,0x73ab,0x73bf`；c9 `0x73c0-0x73c1,0x73c3,0x73df`；c10 `0x73e0-0x73e1,0x73e3,0x73ff` |
| VA2 全局 id 引用 | 仅 `0x7ffb10b00df2` 引 `0x7ffb439ab9c4`；`0x7ffb10b00dbc` / `0x7ffb10b016bf` 引结构体基址 `0x7ffb439ab9c0` |
| VCN 状态 | 全 `0xFFFFFFFF`；`vcnst_verdict=1`、`samples=5145`、`ctl_gbaddr=0x242`；无 `CreateVcnContext`/`Vcn2` 日志 |

## 5. 下一步方案（设计，按风险）

1. **低风险：换 class 做 A/B（只改 shim 的 7 字节立即数，不碰系统）**
   - 现状 class 10（`0x73ff`）在 AppleGVA 中触发 class 10 专属分支（`0x24=2`）。先试
     **class 8（`0x73bf`）**：AppleGVA 对它走 `0x24=1` 的另一条路径，且同属 Navi 2x/VCN 3.x
     家族；再试 class 9（`0x73df`）。每次只换 `kIdentNew` 立即数，保持 guard 与回滚不变。
   - 若需覆盖旧家族，可再试 class 5（`0x731f`）、class 7（`0x7347`）、class 6（`0x7360`）；
     它们对应的 ID 区间与 class 10 的差别见上表。class 5/6/7 属更老家族，优先级低于 8/9。
   - 判读：仍看 `AVD_api.Create failed err=5` 是否消失、`Couldn't set the stream resolution`/
     `-12900` 是否变化、VCN 是否离开全 1。无论成功失败都只改进程内 7 字节，回滚同 p2j。
2. **若 class 8/9 也不通：定位 AVD 方法表中的属性失败**
   - 证据：Create 成功、AVD 方法表已建（`0x7ffb10b00cc4..0x7ffb10b00d65` 的 16 个回调）；
     HEVC 在 GVA 属性 0x11 失败，-12900 亦在 Create 之后。
   - 新代码（用户态 shim 内）：在转发 `AVD_CreateAVDAccelerator` 后，用 `mprotect` 包裹/替换
     返回 AVD 对象方法表中的相关回调（或在 shim 记录每个回调的入参属性 ID/返回值），抓出
     0x11 对应哪个 VA2 函数、为何返回非 0。这需要新的实验阶段和单独回滚。
   - 若证明是 class 表字段缺失（例如 class 10 的 `getExtraIdInfo` 输出说某能力为 0），再决定
     是映射到有该能力的 class，还是对 VA2 能力字段做定点补丁；不要在未读到返回值前写值。
3. **全局 device-id 二次检查：当前无需动作**
   - 静态已确认只有 identify 一处读 `+4` 的 0x1681；若后续日志出现新的 device-id 依赖，再在
     `0x7ffb439ab9c4` 或其消费者处加 guard 后 patch（本任务未发现该位置）。
4. **VCN 上电/上下文：暂时不是第一个要改的点**
   - VCN 全 1 说明还没到 VCN；没有 `CreateVcnContext` 证据。只有当前两个属性/class 问题解决后，
     才需要看 `CreateVcnContext` 是否被调用、VCN 是否上电；不要在没有进入该路径前改 VCN 寄存器。

## 6. 结论

- **本 boot 证明了 VA2 的 identify 白名单是可绕过的**：影子 bundle + 进程内 7 字节 patch 成功
  （`patched=1`），`AVD_api.Create failed err=5` 消失，`AVD_CreateAVDAccelerator` 在 class 10 下
  成功（`initDriverCapability` 通过，physical accelerator 被创建并在 HEVC 失败后正常 dispose）。
- **新失败点不在 identify/VA2 Create，也不在 VCN 上电**：HEVC 是 AppleGVA
  `0x7ffa0c6710a9` 设置 stream resolution（属性 0x11）返回非 0，最终返回 -12907；
  H.264 的 `-12900` 是 VideoToolbox `GVAVideoDecoder` 在 AVD 创建成功之后的下一个属性/会话层
  拒绝。VCN 寄存器仍全为 `0xFFFFFFFF`（`verdict=1`、`samples=5145`），说明还没走到 VCN。
- **最可能原因**：class 10（Navi 23/VCN 3.0）能力/家族表与 Rembrandt VCN 3.1.2 不匹配；
  VA2 的全局 0x1681 二次检查在静态上基本排除；下一步先试 class 8/9，再按需对 AVD 方法表
  属性调用加日志/转发定位。

## 7. 证据清单

| 项 | 地址/文件 | 说明 |
|---|---|---|
| 基线 | `14c170f` | `git rev-parse --short HEAD` |
| shim 日志 | 用户实机 | `loaded pid=41199`、`patched=1 base=0x7ffb29b40000 site=0x7ffb29b40df2` |
| VA2 AVD create | `0x7ffb10b009e0` | 成功路径 `0x7ffb10b00cad..0xd76`，`0xd73` 清零返回值 0 |
| HEVC 错误串 | `0x7ffa0c6aeaf3` | `[HEVC] GVA ERROR: Couldn't set the stream resolution` |
| HEVC 引用/属性调用 | `0x7ffa0c6714fe` / `0x7ffa0c6714ea` | `callq *0xb0(%r14)`，属性 ID 0x11；失败返回 -12907（`0x7ffa0c67151f`） |
| GVA class 分支 | `0x7ffa0c6711f1` | class 10→2，class 8→1，其他→0（`0x24(%rbx)`） |
| H.264 层 | VideoToolbox `0x7ff81525e000`；`GVAVideoDecoder` `0x7ff8158b119d` | `-12900 = kVTPropertyNotSupportedErr`；在 Create 成功后 |
| 全局 device-id 引用 | `0x7ffb10b00df2`（`0x7ffb439ab9c4`） | VA2 中唯一一处 +4 device-id 引用 |
| 其他全局结构引用 | `0x7ffb10b00dbc`、`0x7ffb10b016bf` | 引 `0x7ffb439ab9c0` 基址，非 device-id |
| class 范围 | p2i §5 | 见 §4 class 表 |
| VCN 状态 | 用户 ioreg | 全 0xFFFFFFFF、`verdict=1`、`samples=5145`、`ctl_gbaddr=0x242` |

## 8. 子代理结论

- 达成阶段目标：已定位新失败点（AppleGVA stream resolution 属性设置 + VT `-12900`），并
  确认 shim 越过 identify 白名单、AVD Create 成功。
- 可进入下一阶段：可先做 class 8/9 的 shim 单参数 A/B；如需更深，需新代码/批准做 AVD 方法表
  属性日志/包装。
- 回滚路径：无源码/系统改动；shim 实验已由用户删除 bundle 与 defaults。
- 子代理：vcn-p2k，2026-12-31。
