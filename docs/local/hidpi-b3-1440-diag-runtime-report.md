# 子代理执行报告 — 1440×900 诊断采集与失败后恢复现场检查

> 说明：子代理因上游免费模型限流未能启动，本报告由总指挥按同一清单代行完成。
> 只读检查：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3（3bnd-ig 诊断构建的 1440 花屏现场与切回 1600 状态检查）
- 加载 UUID：`52D64E5C-F186-3E2C-8440-21B11BF223E0`
- 条件：`-rbgpufb1440diag` 与四个 B3 token 全开；`RBFBScaledDiag1440=Yes`
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-diag-recovery-report.md`

## 2. 1440×900 花屏现场

```text
RBFBCapValid       = 1
RBFBCapIdx         = 0          # 2880x1800 slot
RBFBCapWhy         = 0
RBFBCapWriteOk     = 1
RBFBCapReadbackOk  = 1
RBFBScaledActiveIdx= 0
RBFBScaledActive   = Yes
RBFBScaledWrites   = 2
RBFBScaledWriteOk  = 2
RBFBReadbackOk     = 2
RBFBScaledRollbackFails = 0
RBFBScaledRestores = 1
```

计划值与实际回读（关键）：

```text
RBFBCapPlanHubpPitch = 2879   RBFBCapPitch = 2879
RBFBCapPlanHubpVpDim = 117967680  RBFBCapVpDim = 117967680
RBFBCapPlanHRatio    = 18874368  RBFBCapHRatio = 18874368
RBFBCapPlanVRatio    = 18874368  RBFBCapVRatio = 18874368
RBFBCapPlanHInit     = 51380224  RBFBCapHInit = 51380224
RBFBCapPlanVInit     = 42991616  RBFBCapVInit = 42991616
RBFBCapPlanVInitBot  = 61865984  RBFBCapVInitBot = 61865984
RBFBCapPlanTapCtl    = 12850     RBFBCapTapCtl = 12850
RBFBCapPlanRecoutSize= 104860160 RBFBCapRecoutSize = 104860160
RBFBCapPlanLbCtrl    = 16130     RBFBCapLbCtrl = 50544386 (hardware partition bits backfilled)
RBFBCapHubpSurfCfg   = 8
RBFBCapHubpAddrCfg   = 0
RBFBCapHubpTiling    = 128
```

## 3. 切回 1600×1000 后

```text
RBFBCapIdx              = 1          # 3200x2000 slot
RBFBCapValid            = 1
RBFBCapWhy              = 0
RBFBCapWriteOk          = 1
RBFBCapReadbackOk       = 1
RBFBCapPlanPitch        = 3199  / RBFBCapPitch = 3199
RBFBCapPlanHubpVpDim    = 131075200 / RBFBCapVpDim = 131075200
RBFBScaledActive        = Yes
RBFBScaledActiveIdx     = 1
RBFBScaledRestores      = 2
RBFBScaledRestoreRetries= 0
RBFBScaledRollbackFails = 0
RBFBScaledWhy           = 0
```

用户反馈：切回 1600×1000 后画面仍冻结、无光标，需重启。
诊断字段显示 B3 已经把 3200×2000 的 plan/words 写入并读回一致；
`RBFBScaledRestoreRetries=0` 说明并非恢复失败重试路径；驱动层报告
1600 scaled slot 处于 active。

## 4. 结论与解释

1. **1440 花屏的根因仍未定位**：现场 `RBFBCap*` 的计划字与回读字逐项一致，
   HUBP `SURFACE_CONFIG=8 / TILING=128 / ADDR_CFG=0` 与 1600 档相同；
   因此不是写入丢失、字面不一致或计划值错误，而更像 2880×1800 该发送模式在
   DSCL/HUBP 组合下的显示语义/时序/行距问题，需继续在旧分支 UNKNOWN 候选面上
   调查（不能通过改 nominal 或放松比例绕过）。
2. **切回 1600 的冻结不是驱动恢复函数返回失败**：`Restores=2`、
   `RestoreRetries=0`、`Why=0`，且 1600 plan 的 Cap 全部一致；说明
   `b3RestoreNative`/`b3ApplySlot` 在驱动层都完成了。冻结发生在
   WindowServer/合成器/显示状态层（在 1440 花屏后状态未复位），重启才恢复。
   在 1440 根因解决前，应继续禁用 1440，避免该不可逆的用户可见状态。
3. **安全状态**：用户已删除 `-rbgpufb1440diag` 并重启；默认仅保留 1600×1000
   档和已验证的四个 B3 token，不暴露 1440。

## 5. 建议下一步

- 保持 1440 禁用（当前默认状态）；
- 若后续继续研究 1440：需要抓取 WindowServer/IOSurface 的 2880×1800
  surface layout/stride/tiling 与 HUBP 实际 fetch 的对比，而不是继续改
  已一致的计划字；
- 对于切回冻结：在驱动已成功切回 1600 的前提下，应考虑引导用户重启或
  重新初始化显示栈；不要把“恢复重试”当作可修复该冻结的充分措施。
