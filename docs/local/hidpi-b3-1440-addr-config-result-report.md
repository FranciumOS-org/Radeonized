# 子代理检查报告 — 1440×900 ADDR_CONFIG 实验现场结果

> 说明：子代理因上游免费模型限流未能启动，本报告由总指挥按同一清单代行完成。
> 只读检查：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 任务与阶段

- 阶段：B3 1440×900 HUBP `DCSURF_ADDR_CONFIG` 受控实验
- 构建 UUID：`0597886C-1B98-3944-83EA-AE22C19A390C`
- 条件：`-rbgpufb1440diag` + 四个 B3 token；用户选择 1440×900 后花屏
- 分支：`wujie14-680m`
- 对应报告：`docs/local/hidpi-b3-1440-addr-config-test-report.md`

## 2. 现场读数

1440 花屏时：

```text
RBFBCapIdx              = 0          # 2880x1800 slot
RBFBCapWriteOk          = 1
RBFBCapReadbackOk       = 1
RBFBCapWhy              = 0
RBFBCapHubpSurfCfg      = 8
RBFBCapHubpTiling       = 128
RBFBCapHubpAddrCfg      = 135170     # 0x21002
RBFBScaledRestores      = 1
RBFBScaledRestoreRetries= 0
```

`135170 = 0x21002` 与 Linux v6.6 推导需求一致，且 `CapReadbackOk=1` 说明
该字已经成功写入并读回；屏幕仍然花屏。

## 3. 结论

1. **`DCSURF_ADDR_CONFIG` 假说被排除**：该字段已被写入 0x21002、读回一致，
   仍无法修复 1440 花屏。
2. 结合前一轮数据，1440 的候选排除项已包含：
   - 写/读回失败；
   - 9:8 DSCL 系数缺失；
   - DSCL_UPDATE 锁存假说；
   - `DCSURF_ADDR_CONFIG` 值不匹配；
   - `SURFACE_CONFIG=8` 与 `TILING_CONFIG=128` 不一致。
3. 1440 根因仍未定位；剩余调查面主要是更高层的 WindowServer/IOSurface
   的 2880×1800 行距/布局/合成状态，以及 1440 失败后合成器冻结问题。
4. 用户随后切回 1600×1000 并重启；`-rbgpufb1440diag` 尚未移除。当前默认
   仍应保持 1440 禁用，测试后应删除该诊断 token，避免 1440 继续暴露。

## 4. 建议

- 当前停止在 1440 档继续做寄存器级盲试；保留已验证的 1600×1000；
- 若继续研究，应先采集 WindowServer/IOSurface 的 2880×1800 surface layout/
  stride/tiling 以及失败后合成器状态的现场证据，再决定是否重开实验；
- 将 `-rbgpufb1440diag` 从日常 boot-args 移除。
