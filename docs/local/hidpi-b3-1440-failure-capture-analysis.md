# 子代理分析报告 — 1440×900 失败现场快照分析

> 说明：子代理因上游免费模型限流未能启动，本分析由总指挥按同一清单代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 现场数据（选择 1440×900 花屏时采集）

关键 ioreg 读数：

```text
RBFBScaledWriteArmed     = Yes
RBFBScaledActive         = Yes
RBFBScaledActiveIdx      = 0        # slot 0 = 2880x1800 (1440x900)
RBFBScaledWrites         = 2
RBFBScaledWriteOk        = 2
RBFBReadbackOk           = 2
RBFBScaledWhy            = 0
RBFBScaledRollbacks      = 0
RBFBScaledRollbackFails  = 0
RBFBScaledRestores       = 1
RBFBScaledCount          = 2
RBFBScaledId0            = 200
RBFBScaledId1            = 201
RBFBCurRaw               = raw=1982,1038 scaled=1 active=2880x1800 scan=2560x1600
RBFBCurPipe0             = pos=00160016 ...   (last cursor position stale/extreme)
RBFBModeSwitches         = 2
RBFBModeApplies          = 2
RBFBModeCur              = 100
```

用户补充：花屏后用上下箭头选择回 1600×1000，出现画面但画面冻结、
无鼠标光标、触摸板无响应；需要重启恢复。

## 2. 事实判定

1. **写入/读回路径判定为成功**：`RBFBScaledWriteOk=2`、
   `RBFBReadbackOk=2`、`RBFBScaledWhy=0`、`RBFBScaledRollbackFails=0`，
   且 1440 档 active（`ScaledActiveIdx=0`）。因此本次花屏不是
   `b3ApplySlot` 的写失败或读回失败，也不是回滚失败导致的状态残留。
2. **1440 档的 HUBP/DPP 寄存器值与读回值一致，但显示内容仍然错误**；
   说明当前 `rb_b3_readback_ok` 只能验证“写的字读回了”，不能验证这些
   设定对该分辨率在视觉上正确。旧分支把 H2880 花屏根因也记为 UNKNOWN，
   目前没有新证据把它定位到单个寄存器。
3. `RBFBScaledRestores=1` 说明尝试切回时确实调用了 restore；但用户看到
   画面冻结/无光标，说明从 1440 失败态恢复至 1600 并未成功恢复
   WindowServer/显示管线。这是第二个需要处理的问题：**1440 失败后
   切换回 1600 的安全性不足**。

## 3. 可能原因（按证据强弱）

1. **DSCL 参数对该比例的输出语义不匹配**：系数表 `_116` 覆盖
   `1.0 <= ratio < 4/3`，旧分支证明 2880 的 plan/words 公式与当前一致；
   但“公式一致”并不等于 Rembrandt 680M 上的该比例能正确输出。
   `WriteOk/ReadbackOk=1` 与花屏共存说明需要检查写入的**实际编码值**
   （尤其 `h_init/v_init/v_init_bot/ratio` 及 DSCL 系数 bank）。
2. **HUBP 表面配置/tiling**：`getPixelInformation` 对 1440 返回 2880×1800
   backing、bytesPerRow 11520；如果 WindowServer/IOSurface 的 tiling 或
   HUBP surface config 与 1600 档的假设不同，可能只影响 1440。
3. **切换/恢复流程**：`ScaledRestores=1` 后仍冻结，说明成功切回 1600
   还依赖额外的模式/时序状态恢复，当前恢复路径不足以保证可逆。

## 4. 结论与建议

- **1440×900 的写入/读回不是失败点**：B3 写路径报告成功、读回一致、
  无 rollback fail；但视觉花屏仍存在，根因尚未定位。
- **不建议当前开放 1440 档**：花屏后切回 1600 出现冻结/无输入，安全
  回滚不够可靠；应将 1440 重新禁用，先保留已验证的 1600×1000。
- 下一步建议（优先级）：
  1. 立即重新禁用 2880×1800 tier，避免日常误选；
  2. 在禁用前/后增加更细的诊断：保存 1440 档的完整 `rb_dscl_words`
     与 HUBP surface config/tiling 字段（切到 1440 后立即 via SSH 采集）；
  3. 对照 1600 档的相同字段（DSCL ratio/init、HUBP pitch/viewport、
     surface config/tiling），找出唯一差异；
  4. 单独改进从失败状态恢复到 native 的流程（必要时强制重新初始化
     OTG/DPP，而不是仅写回快照）。

## 5. 未知

- 当前没有 HUBP surface config / tiling / ADDR_CONFIG 的现场值；
- 未验证 DPP DSCL 系数 bank 的实际读取内容；
- 1440 失败后的恢复冻结是驱动恢复不足还是 WindowServer 状态未复位，
  尚未分离。
