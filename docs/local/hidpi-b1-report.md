# 子代理执行报告 — HiDPI Phase 0 + B1

> 执行说明：子代理多次因上游免费模型限流无法启动，本任务按同一任务清单由
> 总指挥代行完成；本报告仍按 `docs/local/subagent-report-template.md` 落盘。

## 1. 任务与阶段

- 阶段：Phase 0（纯辅助层 + hosttest）与 B1（只读 native detailed timing）
- 基线提交：`3473781`（子代理报告模板）
- 分支：`wujie14-680m`
- 对应方案文档：`docs/local/hidpi-scaled-tiers-design.md`、`docs/local/hidpi-scaled-tiers-feasibility.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `src/common/rb_timing.h`（新增） | IOTimingInformation/V2 布局常量、B1 纯策略函数与错误码 | 否 |
| `src/fbkext/RBAMDFramebuffer.hpp` | `getTimingInfoForDisplayMode` 声明；`timing*` 字段；`timingV2` | 否 |
| `src/fbkext/RBAMDFramebuffer.cpp` | include/static_assert；`-rbgpufbtiming` 初始化；start 中一次性只读 OTG0 采样+转换；B1 getter 实现 | 否（只读寄存器） |
| `tools/hosttest/timing_test.c`（新增） | B1 单元测试 | 否 |
| `Makefile`、`tools/hosttest/hosttest.c` | 注册 `timing_test.c` | 否 |
| `docs/JOURNAL.md` | 3bnd-hp 记录 | 否 |

## 3. 实现说明

- 实现 `getTimingInfoForDisplayMode` 的 B1 只读路径：仅在 `-rbgpufbtiming`
  开启且已捕获 native OTG0 timing 时，为 `kModeIDFast` 返回 0xa0 detailed
  V2（`IOTimingInformation` 0xa8，flags=kIODetailedTimingValid）；非 native
  模式以独立错误码拒绝。
- `start()` 使用已有 BAR5 映射只读 OTG0 timing words，并经现有
  `rb_otg_to_v2()` 转换；未写任何 DCN/OTG/HUBP/DPP 寄存器。
- 发布 `RBFBTimingArmed/Ready/ConvertWhy/Why/Asks/Valid/H/V/Clock`。
- 未实现：`validateDetailedTiming`、`setDetailedTimings`、`kIOFBScalerInfoKey`、
  HUBP/DPP 缩放、模式表扩展、默认开启 token。
- 未改变现有 2560×1600/1280×800 行为、mode list 或 getPixelInformation。

## 4. 构建与静态验证

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 通过（`hosttest: all passed`，含新增 timing 用例） |
| break-it | 把 `rb_timing_refusal` 的 `E_MODE` 改成 `OK`（可编译） | FAIL：`non-native mode refuses and leaves output untouched`；恢复后重新全部通过 |
| fbkext 构建 | `make fbkext` | 成功；UUID `F2F9DE60-08F5-3934-B0EC-4AC015C6EF9D`（x86_64） |
| 布局校验 | `RBAMDFramebuffer.cpp` static_assert | `sizeof(IOTimingInformation)==0xa8`、`sizeof(IODetailedTimingInformationV2)==0xa0` 通过 |

## 5. 实机/用户验证

- 尚未安装/重启；无运行时读数。
- 预期（待用户 boot 验证）：带 `-rbgpufbtiming` 时 `RBFBTimingReady=1`、
  `RBFBTimingH=2560`、`RBFBTimingV=1600`、`RBFBTimingClock` 约 537 MHz，
  模式列表不新增档位，`RBFBAty*/RBFBHubpWrites` 不变。
- 关闭 token 时当前 2.0.1 行为不变。

## 6. 风险与遗留

- B1 只读，无硬件写路径；未验证前的 `RBFBTimingReady` 只是构建侧推断。
- `-rbgpufbtiming` 不在 default 表，rule 30 的 token 邻接需在 B2 前再核对。
- B2/B3 仍未实现，不能宣称支持 1440×900/1600×1000/1920×1200 缩放档。

## 7. 子代理结论

- 是否达成阶段目标：是（Phase 0 与 B1 只读路径完成并 hosttest/fbkext 通过）。
- 是否可进入下一阶段：需总指挥验收，再由 B2 设计/实现另派任务。
- 子代理签名/日期：执行代行（总指挥） 2026-12-25
