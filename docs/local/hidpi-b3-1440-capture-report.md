# 子代理执行报告 — 1440×900 失败现场采集准备

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 本次只恢复 tier 以便采集失败现场；未安装/加载 kext、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（1440×900 花屏诊断准备）
- 基线：`wujie14-680m` @ `34e7f96`（1440 禁用后）
- 恢复提交：`90f69ac`
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-fix-report.md`

## 2. 改动说明

- `git revert 83e2081`（3bnd-ic）已重新恢复：
  - `rb_b3_tiers` 包含 2880×1800 与 3200×2000；
  - `rb_dscl_plan_build()` 恢复 `_116` 比例范围（不再限定精确 5:4）；
  - hosttest 恢复 2880×1800 accepted 的断言。
- 这是纯粹为了**重现旧花屏并采集现场计数**，并非宣布 1440 已修复。
- 未新增硬件写路径、未改 boot-args、未安装/加载 kext。

## 3. 构建/测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `FBCA0B74-254D-3163-95E7-762F3E59050C` |
| 提交 | `90f69ac` | 3bnd-ie |

## 4. 用户采集步骤（关键）

安装新 UUID 并重启，在 1600×1000 模式下点击 1440×900。**屏幕花屏后，先不要切回 1600**，立即通过 SSH 执行并保存：

```bash
ioreg -rl -c RBAMDFramebuffer > /tmp/fb-1440.txt
grep -E 'RBFBScaled|RBFBReadback|RBFBCur|RBFBHubp|RBFBMode|RBFBTiming' /tmp/fb-1440.txt
swift -e 'import CoreGraphics; if let m=CGDisplayCopyDisplayMode(CGMainDisplayID()) { print("\(m.width)x\(m.height) pixel \(m.pixelWidth)x\(m.pixelHeight)") }'
```

需回报的关键字段：

```text
RBFBScaledActive
RBFBScaledActiveIdx
RBFBScaledWrites / RBFBScaledWriteOk
RBFBReadbackOk
RBFBScaledWhy
RBFBScaledRollbacks / RBFBScaledRollbackFails
RBFBScaledId0 / RBFBScaledId1
RBFBHubpActiveW / RBFBHubpPitch
RBFBTimingH / RBFBTimingV
```

采完后再切回 1600×1000。如果 1440 花屏导致 UI 无法操作，可通过重启回到 native；不要在未保存 ioreg 前反复切换。

## 5. 分析与判定边界

- 若 1440 时 `RBFBScaledWhy=0`、`WriteOk/ReadbackOk=1`、`ActiveIdx=0`，说明写入和读回都被判定成功，花屏属于写入语义/系数/表面配置问题；
- 若 `WriteOk`/`ReadbackOk` 失败，则根据 `Why` 区分 plan/锁/写/回滚阶段；
- 目前不宣称任何根因结论，等待现场快照。

## 6. 结论

1440×900 已恢复用于诊断采集，`make hosttest`/`make fbkext` 通过；待用户保存
花屏现场 ioreg 后再决定下一步修复。
