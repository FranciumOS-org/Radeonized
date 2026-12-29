# 子代理执行报告 — 3bnd-ja：延迟 B3 写 `-rbgpufb3defer` 提升为默认开启

## 1. 任务与阶段

- 阶段：3bnd-ja（阶段 3 B3：将已验证的延迟 B3 写 token `-rbgpufb3defer`
  提升为默认开启，保留派生负 token 关闭）
- 基线提交：`f6fc704`
- 分支：`wujie14-680m`
- 对应方案/依据文档：
  `docs/local/hidpi-b3-defer-publish-fix-report.md`（3bnd-iy）、
  `docs/local/hidpi-b3-defer-publish-runtime-report.md`（3bnd-iz，4 次切换实测）

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_defaults.h` | `rb_default_on_tokens[]` 加入 `-rbgpufb3defer`（表项 60→61）及分组注释 | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | 更新 `b3DeferArmed` 注释为默认开启；`argOn("-rbgpufb3defer")` 与门控表达式不变 | 否 |
| `src/fbkext/RBAMDFramebuffer.hpp` | 更新 `b3DeferArmed` 字段注释 | 否 |
| `tools/hosttest/defaults_test.c` | 表计数 60→61；`-rbgpufb3defer` 断言由 opt-in 改为默认开启；断言派生负 token `-rbgpunofb3defer`；保留并扩展前缀冲突检查 | 否 |
| `docs/JOURNAL.md` | 追加 `## 3bnd-ja (2026-12-29): ...` 条目 | 否 |

- 本报告 `docs/local/hidpi-b3-defer-default-report.md` 按约定不提交。
- 未改动 `docs/local/README.md`；未提交用户未提交文件
  `tools/modeset.m`、`.vscode/`、`tools/re/__pycache__/`。
- 未改默认路径以外的行为、B3 档位 opt-in token 集、硬件写集与诊断键。

## 3. 实现说明

- 默认表：在 `rb_default_on_tokens[]` 中新增 `-rbgpufb3defer`，并附注释说明
  依据（3bnd-iy/iz 4 次切换无目视花屏，发布值/`pitch` 已同步）及失败模式
  （回到延迟前的 `setDisplayMode` 写路径）。
- 负 token：按 `rb_off_token()` 规则派生为 `-rbgpunofb3defer`，与现有
  default/known token 无相等或前缀冲突（hosttest 循环与专项断言均通过）。
- `argOn()` 对 default-on 表自动处理：无 boot-args 时默认返回 ON；
  `-rbgpunofb3defer` 返回 OFF；`-rbgpustock` / `-rbgpuoff` / 未测量 OS
  返回 OFF。正 token `-rbgpufb3defer` 仍可冗余存在，不改变结果。
- 门控保持原样：`b3DeferArmed = scaledWriteArmed && amtrArmed &&
  argOn("-rbgpufb3defer")`，并受 `hubpArmed` 等既有路径约束；B3 档位仍需
  既有 4 个 opt-in token，`-rbgpufbscaledwrite` 仍未默认化。
- 明确未做：未改任何寄存器写逻辑、未改默认路径（未启用 B3 写臂或延迟关闭
  时行为不变）、未新增诊断键、未改 boot-args、未安装/加载 kext、未重启。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`） |
| break-it | 临时从默认表移除 `-rbgpufb3defer` | 真实 FAIL：`FAIL the table holds ...` 与 `FAIL 3bnd-ja: -rbgpufb3defer is default-on and disarmed by -rbgpunofb3defer`，`hosttest: 2 FAILED`；恢复后 `make hosttest` 再次 `hosttest: all passed` |
| fbkext 构建 | `make fbkext` | 成功；新 UUID `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`（x86_64） |
| UUID 核对 | `dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer` | 输出 `UUID: 8942657C-6EAB-3B5D-A7FA-9BAB940EF613 (x86_64)` |
| 静态合同核对 | `git diff` / 源码检查 | 仅默认表、注释与测试改动；无新硬件写，逻辑表达式未变 |

## 5. 实机/用户验证

- **本次没有用户实机观测数据**。默认开启后的实机验证待用户按以下步骤执行，
  不得将以下期望值视为已实测。

### 5.1 安装与移除冗余 token（仅用户执行）

1. 确认构建 UUID 为 `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`：
   ```sh
   dwarfdump --uuid build/out/RBAMDFramebuffer.kext/Contents/MacOS/RBAMDFramebuffer
   ```
2. 安装：
   ```sh
   sudo tools/fbinstall.sh
   ```
3. 重启前从 boot-args 移除 `-rbgpufb3defer`（验证默认生效）：
   ```sh
   sudo tools/efi.sh bootarg remove -rbgpufb3defer
   ```
4. 重启，确认 `rbgpu-boot` 递增、AuxKC 内 UUID 为新值，且 boot-args 中不再
   存在 `-rbgpufb3defer`。

### 5.2 默认生效确认与切换采集

默认生效依据：`rb_default_on("-rbgpufb3defer")` 为真，`argOn()` 在无正
token、无负 token、非 stock/off/未测量 OS 时返回 true；正 token 缺失不改变
开启状态。重启后确认：

```sh
grep -o 'RBFB3DeferArmed=[^ ]*' <(ioreg -l -w0 -c RBAMDFramebuffer)
```

期望 `RBFB3DeferArmed=Yes`，且 `nvram boot-args` 中无 `-rbgpufb3defer`。
（若 B3 档位写臂 token 未同时开启，则 `RBFB3DeferArmed` 为 `No` 属预期，
需先确认既有 B3 token 配置。）

依次做 1440x900 → 1600x1000 → 1440x900 → 1280x800 → 1440x900，每次切换后
等待约 10 秒并采集：

```sh
ioreg -l -w0 -c RBAMDFramebuffer > /tmp/rb-defer-default-after.txt
grep -E 'RBFB(Scaled|CapPlanHubpPitch|SnapHubpPitch|3Defer|AmtrFlipPitch)' /tmp/rb-defer-default-after.txt
```

判读表（期望值，待用户实测）：

| 项目 | 期望 |
|---|---|
| boot-args | 不含 `-rbgpufb3defer` |
| `RBFB3DeferArmed` | `Yes`（B3 写臂满足时） |
| `RBFBScaledActive` / `ActiveIdx` | 1440：`Yes`/`0`；1600：`Yes`/`1`；1280：`No`/`0` |
| `RBFBScaledWrites` / `WriteOk` / `RBFBReadbackOk` | 每次 APPLY/RESTORE 递增并相互一致 |
| `RBFBCapPlanHubpPitch` | 1440：`2879`；1600：`3199`；1280：`2559` |
| `RBFB3DeferAborts` / `Pending` / `Why` | `0` / `0` / `0` |
| pitch 合同 | 1440：`2880/2880`；1600：`3200/3200`；1280：`2560/2560`，`Bad=0`（过渡计数除外） |
| 目视 | 4 次切换无花屏 |

### 5.3 回滚

- 仅关闭延迟写（保持当前构建）：
  ```sh
  sudo tools/efi.sh bootarg add -rbgpunofb3defer
  ```
  重启即回到延迟前路径。
- 或移除 B3 档位 token / 重装上一构建（UUID
  `B7661C3D-C877-3105-9676-6CC13F964903`）并重启。
- 不要 `kmutil unload` framebuffer（会 panic，规则 2sq）。

## 6. 风险与遗留

- 未闭合问题：
  1. 默认开启后的实机验证（含移除正 token）尚未执行，本次仅为构建/静态
     验证；
  2. 3bnd-iz 已列出的边界仍未验证：睡眠/唤醒、无 flip/pending 停滞、
     长时稳定性、逐帧/录屏证据；
  3. 1280 restore 过渡的 `FlipPitchBad=1` 历史计数不清零仍存在。
- 回滚路径：用户加 `-rbgpunofb3defer` 重启，或移除 B3 token/重装上一构建；
  源码层回退为从 `rb_default_on_tokens[]` 移除该 token 并恢复测试断言。
- 需要总指挥决定的事项：验收默认化改动并安排用户按 5.1/5.2 实机验证。

## 7. 子代理结论

- 是否达成阶段目标：是（完成默认表提升、负 token 确认、测试更新与构建
  静态验证；逻辑与硬件写集未变）。
- 是否可进入下一阶段：待用户安装 UUID
  `8942657C-6EAB-3B5D-A7FA-9BAB940EF613`，移除 boot-args 中正 token 后
  重启并完成 4 次切换验证。
- 子代理签名/日期：Particle-1（子代理），2026-12-29
