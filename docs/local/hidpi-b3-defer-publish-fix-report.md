# 子代理执行报告 — 3bnd-iy：deferred B3 诊断发布缺口修复

## 1. 任务与阶段

- 阶段：3bnd-iy（阶段 3 B3：`-rbgpufb3defer` 延迟提交后诊断发布缺口最小修复）
- 基线提交：`29ac101`
- 分支：`wujie14-680m`
- 对应方案/依据文档：
  `docs/local/hidpi-b3-switch-defer-snapshots-report.md`（3bnd-ix，确认发布缺口）；
  对照：`docs/local/hidpi-b3-switch-defer-runtime-report.md`（3bnd-iw）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebufferB3.cpp` | `b3DeferCommitWithFlip()` 各退出路径在更新内存状态后调用 `b3Publish()` | 否（仅 `setProperty`） |
| `docs/JOURNAL.md` | 追加 `## 3bnd-iy (2026-12-29): ...` 条目 | 否 |

- 本报告 `docs/local/hidpi-b3-defer-publish-fix-report.md` 按约定不提交。
- 未改动默认路径、1440/1600/1280 行为、`RBFBSwitch*` 语义、`RBFB3Defer*`
  键语义、`docs/local/README.md`；未新增诊断键（未加 `RBFB3DeferPublished`）。
- 未提交用户未提交文件：`tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。

## 3. 实现说明

- 在 `b3DeferCommitWithFlip()` 的以下每个状态更新退出路径之后补调用
  `b3Publish()`（`src/fbkext/RBAMDFramebufferB3.cpp`）：
  1. `b3LockWords()` 失败（`rb_b3_defer_done(...,0,LOCK_STATE)` 后）；
  2. `b3Acquire()` 失败（`rb_b3_defer_done(...,0,acq)` 后）；
  3. `program_done` 失败（`rb_b3_defer_done(...,0,WRITE)` 后）；
  4. `b3Release()` 或 `wrote` 失败（`rb_b3_defer_done(...,0,WRITE)` 后）；
  5. 读回失败（`scaledWhy`/`b3Cap`/`rb_b3_defer_done` 更新后）；
  6. APPLY 成功与 RESTORE 成功（`scaledActive`/`scaledActiveSlot`/
     `scaledWriteOk`/`scaledReadbackOk`/`scaledRestores`/`scaledWhy`/`b3Cap`
     与 `rb_b3_defer_done` 更新后，函数末尾统一调用）。
- 未改动提前返回路径（未进入 deferred 状态、未修改 B3 内存状态）：
  `!b3DeferArmed`/`pending==NONE`/`!blReady`/`!blRegs`、`!hubpProgramWillWrite()`、
  `rb_b3_defer_take()==NONE`；这些路径只调用 `hubpProgram()` 或直接返回。
- 发布内容：`b3Publish()` 仅调用 `setProperty`（及键名 `snprintf`）将当前
  内存值写入 IORegistry：
  `RBFBScaled*`（Active/ActiveIdx/Writes/WriteOk/ReadbackOk/Restores/Why 等）、
  `RBFBCap*`、`RBFB3Defer*`、`RBFBSnapHubpPitch`、`RBFBPreinstall*` 等。
  因此延迟提交后 `RBFBScaled*`/`RBFBCap*` 立即反映最新内存状态（不再落后一次）。
- `b3Publish()` 在 `amtr` 路径的安全性（静态核对）：
  - 函数体无 `IOLog`、无硬件寄存器读写、无 `IODelay`/等待循环；
  - 只读当前内存字段并 `setProperty`，与 VBL/`setDisplayMode` 路径已使用的
    发布方式一致；不引入新硬件写、不阻塞；
  - `b3DeferCommitWithFlip()` 本身已在同一线程读取 `scaledSnap` 并写
    `b3Cap`，本修复只增加同一退出上下文内的属性发布，未引入新的锁或新的
    跨线程数据结构访问；未对 `scaledSnap`/`b3Cap` 做额外并发假设。
- `RBFBSwitch*` 仍由 `setDisplayMode` 同步窗口记录、VBL 从 `switchRec` 发布，
  未改其语义（延迟提交后仍为旧窗口是预期）。
- `RBFB3Defer*` 键语义未改（VBL 周期发布，`b3Publish()` 内容未增删键）。
- 未改硬件写集：仍仅 HUBP0/DPP0 DSCL + OTG master lock；未触碰 OTG 时钟/
  光栅、PHY、DP link、背光、电压、gamma LUT；未新增日志。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`） |
| break-it | 临时破坏 `rb_b3_defer_begin_apply()` 的 `slot/count` 守卫（改为过宽条件），使其可编译但状态守卫失效 | 出现真实 FAIL：`FAIL b3:698: !rb_b3_defer_begin_apply(&d, 4u, 4u)`、`hosttest: 1 FAILED`；恢复源码后 `make hosttest` 再次通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `B7661C3D-C877-3105-9676-6CC13F964903`（x86_64） |
| 静态合同核对 | 源码检查 | 未改 `rb_dscl_words_build`/`getPixelInformation`/默认路径；1440 pitch=2879、1600=3199、`bytesPerRow=11776` 逻辑未变 |
| diff 核对 | `git diff` | 仅 `RBAMDFramebufferB3.cpp` 增加 6 处 `b3Publish()` 调用与 1 段说明注释 |

## 5. 实机/用户验证

- **本次没有用户实机观测数据**。以下为待用户执行的验证步骤与判读表，
  不得视为已实测结果。

### 5.1 安装确认（仅用户执行）

1. 确认构建产物 UUID 为 `B7661C3D-C877-3105-9676-6CC13F964903`：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
2. 安装并重启（保持 boot-args 中的 `-rbgpufb3defer`）：
   ```sh
   sudo tools/fbinstall.sh
   ```
3. 重启后确认 AuxKC 内 UUID 与 `rbgpu-boot` 递增：
   ```sh
   kmutil inspect -B /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
     --show-kext-uuids | grep -i RBAMDFramebuffer
   ```

### 5.2 切换采集与判读

依次做 1440x900 → 1600x1000 → 1440x900 → 1280x800 → 1440x900，
每次切换后等待约 10 秒采集：

```sh
ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-defer-pub-after.txt
grep -E 'RBFB(Scaled|CapPlanHubpPitch|SnapHubpPitch|3Defer|AmtrFlipPitch)' /tmp/rb-defer-pub-after.txt
```

判读表（期望值，待用户实测）：

| 项目 | 期望（每次切换后立即反映） | 说明 |
|---|---|---|
| `RBFBScaledActive` / `RBFBScaledActiveIdx` | 切到 1440：`Yes`/`0`；切到 1600：`Yes`/`1`；切到 1280：`No`/`0` | 不再落后一次；需结合 CG 分辨率判读 |
| `RBFBScaledWrites` / `RBFBScaledWriteOk` | 每次 APPLY/RESTORE 递增，且与 `RBFB3DeferPrepares/Commits/Restores` 一致 | RESTORE 计入 Writes 与 Restores |
| `RBFBReadbackOk` | 与 `RBFBScaledWriteOk` 一致 | 键名非 `RBFBScaledReadbackOk` |
| `RBFBCapPlanHubpPitch` | 1440：`2879`；1600：`3199`；1280：`2559` | 与当前 capture 同步，不再落后一次 |
| `RBFB3DeferAborts` / `RBFB3DeferPending` | `0` / `0` | 每次切换后均应回到 0 |
| pitch 合同 | 1440：`RBFBAmtrFlipPitch/Exp=2880/2880`；1600：`3200/3200`；1280：`2560/2560` | 1440 `bytesPerRow=11776` 合同不变 |
| `RBFBSwitch*` | 仍为 `setDisplayMode` 同步窗口记录（`FlipsDelta/FramesDelta=0`） | 本次不改，旧窗口为预期 |

### 5.3 回滚

移除 opt-in token 并重启回到既有行为：

```sh
sudo tools/efi.sh bootarg remove -rbgpufb3defer
```

不要 `kmutil unload` framebuffer（会 panic，规则 2sq）。

## 6. 风险与遗留

- 未闭合问题：
  1. 本修复仅补诊断发布；延迟提交的真实硬件效果、睡眠/唤醒、无 flip、
     长时稳定性仍待用户实机复测；
  2. `RBFBScaledActiveIdx=0` 在 `Active=No` 时仍可能被误读，需按判读表结合
     `Active`/`Exp`/CG 判读；
  3. 1280 restore 过渡的 `FlipPitchBad=1` 历史计数不属本次修复，仍存在。
- 回滚路径：代码回退为移除新增 `b3Publish()` 调用；用户侧移除
  `-rbgpufb3defer` 并重启。
- 需要总指挥决定的事项：验收本诊断发布补丁并安排用户装新 UUID 复测；是否
  继续要求睡眠/唤醒、无 flip、长时与录屏证据后再决定默认化。

## 7. 子代理结论

- 是否达成阶段目标：是（完成 `b3DeferCommitWithFlip()` 全退出路径的
  `b3Publish()` 最小修复，未改硬件写集与既有语义）。
- 是否可进入下一阶段：待用户安装 UUID
  `B7661C3D-C877-3105-9676-6CC13F964903` 并按 5.2 复测确认发布值即时刷新。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
