# 子代理执行报告 — B3 scaled mode 逻辑尺寸与 HiDPI 标志修复

> 说明：子代理因上游免费模型限流未能启动，本任务按同一清单由总指挥代行完成。
> 未修改硬件写路径；未安装/加载 kext；未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（1600×1000 scaled 模式逻辑尺寸/光标映射修复）
- 基线提交：`b70a368`
- 分支：`wujie14-680m`
- 对应分析：`docs/local/hidpi-b3-cursor-mismatch-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/fbkext/RBAMDFramebuffer.cpp` | scaled 模式的 `getInformationForDisplayMode` 与 `validateDetailedTiming` 全描述路径：nominal 改为 `scaled_w/2`、`scaled_h/2`，scaled 模式始终置 `kDisplayModeValidForHiResFlag` | 否（仅元数据） |
| `docs/JOURNAL.md` | 3bnd-hy 条目 | 否 |

## 3. 实现说明

- 根因（依据分析报告）：scaled slot 的 getter 之前把 `nominalWidth/Height`
  报成 backing 尺寸（3200×2000），且因 `-rbgpufbhidpi` 未开，flags 不含
  `kDisplayModeValidForHiResFlag`。CoreGraphics 虽能显示 1600×1000，但窗口/
  光标逻辑范围仍按旧 1280×800 工作区表现。
- 改动：`getInformationForDisplayMode()` 对 scaled slot 返回逻辑 nominal
  `scaled_w/2 × scaled_h/2`（1440×900、1600×1000）并置 HiRes 位；
  `validateDetailedTiming()` 的 `IOFBDisplayModeDescription.info` 路径同步。
  `getPixelInformation()` 仍返回 backing 3200×2000（和 mode IDs、timing
  的 scaled 尺寸不变）。
- 未改：光标坐标缩放（3bnd-hx 已回退）、B3 写路径、默认 token、native 模式。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | `hosttest: all passed` |
| fbkext 构建 | `make fbkext` | 成功；UUID `52DB1F70-3A63-3E89-B4DB-B8C4B326FF8B` |
| 未做 | 实机安装/重启/模式切换 | 未验证 |

## 5. 实机/用户验证

- 本次未安装；用户需要安装新 UUID 并在系统设置选择 1600×1000。
- 预期：`NSScreen`/窗口可最大化到完整 1600×1000；Dock 位于屏幕底部；
  光标可移动到右下角且点击命中一致；`RBFBCurState` 无拒绝；
  `RBFBScaledActive=Yes`、`RBFBScaledWriteOk=1`、`RBFBReadbackOk=1`。
- 未知：在逻辑尺寸正确后，IOGraphics 送来的 cursor 坐标空间仍需实机确认；
  如光标仍然只覆盖部分区域，应回到诊断 raw x/y 而不是再次盲目乘缩放。

## 6. 结论

**待实机验证。** 这轮只修正了 scaled mode 的逻辑 nominal / HiRes 元数据，
未改变缩放硬件写路径和光标坐标公式；不宣称光标 bug 已修复。

## 7. 子代理结论

- 是否达成目标：实现完成，hosttest/fbkext 通过；实机结果待用户验证。
- 执行代行签名/日期：总指挥 2026-12-26
