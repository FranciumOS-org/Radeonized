# 子代理执行报告 — 1440×900 提升为默认 B3 档位 & “显示所有分辨率”核查

## 1. 任务与阶段

- 阶段：B3 1440 正式提升 + 系统设置 show all resolutions 核查
- 基线：`wujie14-680m` @ `b9df329`
- 实现提交：`c369143`
- 对应用户观测：show all 后出现 2560×1600、2880×1800、3200×2000

## 2. “显示所有分辨率”为什么多出三个

这是正常现象：

- 当前驱动同时向 CoreGraphics 提供逻辑模式（1280×800 / 1440×900 /
  1600×1000）以及它们对应的 backing/pixel 模式；
- 对 1440×900 scaled 档，`getInformationForDisplayMode()` 的
  nominal/backing 与 `getPixelInformation()` 的 2880×1800 让系统在“显示所有
  分辨率”中列出 2880×1800；1600 档对应 3200×2000；2560×1600 是 native
  2560×1600 的 pixel 模式；
- 默认列表只暴露逻辑模式（1280/1440/1600），开启 show all 后才出现这些
  backing/pixel 条目。它们是驱动当前元数据的正常产物，不是新的缩放档，
  也不是错误；不建议手动选择这些 raw pixel 条目（未作为正式用户档验证）。

## 3. 1440 档提升

- `b3Diag1440` 现在由 `scaledWriteArmed` 直接置位（不再要求
  `-rbgpufb1440diag`），因此 1440×900 作为正常 B3 tier 与 1600×1000 一起
  出现在默认列表；`-rbgpufb1440diag` 变为无效的旧 token。
- 仍要求原有四个 opt-in B3 token（timing / scaledtiming / scaler /
  scaledwrite），且继续使用已验证的：
  - `bytesPerRow=11776`（512B 对齐，保证 Display Pipe 事务通过）
  - HUBP pitch=2879（匹配实际 2880 flip pitch）
  - DPP viewport 2880×1800、ratio 9:8
- `make hosttest` 全通过；`make fbkext` 成功 UUID
  `512E6678-CEB5-3DD4-AB6A-72BA7381530B`；尚未安装/重启。

## 4. 验证建议

1. 安装新 UUID 并重启（无需 `-rbgpufb1440diag`）；
2. 系统设置默认列表应显示 1280×800、1440×900、1600×1000；
3. 依次在 1600↔1440 切换多次，确认：
   - 1440：`CapPlanHubpPitch=2879`、`FlipPitch=2880`、`Bad=0`、`SetsSinceApply>0`
   - 1600：`CapPlanHubpPitch=3199`、`FlipPitch=3200`、`Bad=0`
   - 每次切换后桌面/鼠标正常；
4. 可继续做冷启动、睡眠/唤醒和长时间使用验证；
5. show all 的 2560/2880/3200 条目可忽略，勿选为日常分辨率。

## 5. 边界

- 仅将已完成实机验证的 1440 提升为默认；1920×1200/2048×1280 仍未启用。
- 未改 1600 路径与硬件写集；未安装。
