# 子代理分析报告 — 1440×900 scaled 模式花屏失败

> 说明：子代理因上游免费模型限流未能启动，本分析按同一任务清单由总指挥代行完成。
> 只读分析：未修改源码、未安装/加载 kext、未 sudo、未改 boot-args。

## 1. 现象

- 1600×1000 scaled 档可正常切换、显示、光标全范围；
- 点击 1440×900 后屏幕内容完全花屏，无法正常显示；
- 用户已切回 1600×1000，当前状态恢复正常。

当前（切回 1600×1000 后）读数：

```text
RBFBScaledActive        = Yes
RBFBScaledActiveIdx     = 1          # 1600x1000 slot
RBFBScaledWrites        = 1
RBFBScaledWriteOk       = 1
RBFBReadbackOk          = 1
RBFBScaledWhy           = 0
RBFBScaledRollbackFails = 0
RBFBCurRaw              = raw=1184,1458 scaled=1 active=3200x2000 scan=2560x1600
RBFBHubpActiveW         = 2560
RBFBModeCur             = 100
```

## 2. 候选根因

1440×900 shadow 模式使用 backing 2880×1800，对应缩放比
`2880/2560 = 1.125`，与已成功的 1600×1000（3200/2560 = 1.25）不同。

当前 B3 设计依赖 `src/common/rb_dscl.h` 中固定的 `_116` 系数表
（`rb_dscl_coef_4tap_116` / `rb_dscl_coef_3tap_116`）和通用
`rb_dscl_plan_build()`。风险点：

1. `rb_dscl_plan_build()` 可能把 1.125 的 2880×1800 当作合法 plan 接受
   （preinstall 时 `RBFBPreinstallWhy0=0`），但 `_116` 系数表只对应某一种
   固定比例（例如 1.25）的滤波器；用错系数会破坏 DSCL 输出，表现即为花屏；
2. `RB_DSCL_E_TAPS` 等拒绝码只校验 tap 数量、未表达“该比例没有可用系数表”；
   1440 档因此通过了验证并被暴露；
3. 与 1600 档相同的 HUBP viewport/pitch 写路径本身已在 1600 档验证成功，
   所以问题更可能是 **每档缩放比例所需的 DPP DSCL 系数/tap 不匹配**，
   而不是 HUBP/DPP 写入整体失效或光标问题。

## 3. 相关代码/文件

| 位置 | 说明 |
|---|---|
| `src/common/rb_b3.h:40` | tier 表含 `{2880,1800}`（1440×900 逻辑），与 `{3200,2000}` 并列 |
| `src/common/rb_dscl.h:170,207` | 现有固定 `_116` 4-tap/3-tap 系数表 |
| `src/common/rb_dscl.h` `rb_dscl_plan_build()` | 需为不同 scale ratio 选择/拒绝对应系数表 |
| `src/fbkext/RBAMDFramebufferB3.cpp` | 写入 DPP DSCL 系数由 plan 提供；1600 档已验证通过 |
| `docs/local/hidpi-b3-1600x1000-success-runtime-report.md` | 1600×1000 的写/读回/光标成功读数 |

## 4. 最小处理建议（待批准）

1. **暂时禁用 1440×900 档**并重新预装，仅保留已验证的 1600×1000 档；
2. 在 `rb_dscl_plan_build()` 中按缩放比例选择系数表；没有匹配表时拒绝
   （明确 `RB_DSCL_E_COEF`/对应 Why），不能只凭 tap 数放行；
3. 为 2880×1800（1.125×）补充正确的 DSCL 系数/tap 生成逻辑和 hosttest，
   验证无误后再重新加入 tier 表；
4. 对 1440×900 的窗口/光标边界做一次实机切换验证，确认无花屏后再恢复该档。

## 5. 结论

1440×900 的花屏最可能来自 **DPP DSCL 系数表与该档缩放比例不匹配**：
preinstall 校验放行了 2880×1800，但当前固定 `_116` 系数仅适用于已验证的
1600×1000 比例。HUBP/DPP 实际写入路径本身不是问题（1600 档同一路径成功）。
应先从预装 tier 表中禁用 1440 档并补充按比例选择/拒绝系数表的逻辑，再继续。

## 6. 未知

- 由于切换 1440 时没有保存 `RBFBScaledWriteOk/ReadbackOk/Why` 的实时快照，
  无法确认失败发生在 DSCL 系数写入、readback 还是显示输出阶段；
- 1440 档的 HUBP viewport/pitch 数值是否与 1600 档一样被正确接受，需要
  在禁用前抓一次 ioreg 进一步确认。
