# 子代理执行报告 — 1440×900 mode 请求/amtr 计数诊断

> 说明：子代理因上游免费模型限流未能启动，本任务由总指挥按同一清单代行完成。
> 未安装/加载 kext；未修改 boot-args；未改变硬件写路径。

## 1. 任务与阶段

- 阶段：B3 1440×900 切换失败后的请求计数诊断
- 基线：`wujie14-680m` @ `425df56`
- 实现提交：`b401a10`
- 对应报告：`docs/local/hidpi-b3-1440-ws-log-analysis.md`

## 2. 改动范围

| 文件 | 改动 | 是否影响硬件寄存器 |
|---|---|---|
| `RBAMDFramebuffer.hpp` | 新增 `modeReqCalls`、`modeLastRet`、`amtrSetsAtApply`、`amtrApplyMarked` 字段 | 否 |
| `RBAMDFramebuffer.cpp` | `setDisplayMode` 统计请求次数与最后返回值；初始化 amtr 计数 | 否 |
| `RBAMDFramebufferModes.cpp` | 初始化新计数 | 否 |
| `RBAMDFramebufferB3.cpp` | scaled apply 成功时记录 `amtrSetsAtApply` | 否 |
| `RBAMDFramebufferVBL.cpp` | 发布 `RBFBModeReqCalls`、`RBFBModeLastRet`、`RBFBAmtrSetsSinceApply`、`RBFBAmtrApplyMarked` | 否 |
| `docs/JOURNAL.md` | 3bnd-ik 记录 | 否 |

## 3. 实现说明

- 新增只读计数，用于判断 1440 切换后 WindowServer 是否仍调用
  `setDisplayMode` 及是否进入 `amtr` 事务。
- `RBFBAmtrSetsSinceApply` 表示上次 scaled apply 成功后新增的 amtr 次数；
  `RBFBModeLastRet` 记录最后一次模式请求返回值。
- 不改返回值、token 或写路径；1440 仍默认禁用。

## 4. 构建与测试

| 检查 | 命令/方式 | 结果 |
|---|---|---|
| hosttest | `make hosttest` | 全部通过 |
| fbkext 构建 | `make fbkext` | 成功 UUID `028AAE55-6B3A-356D-8FD6-8C656B03ADD5` |
| 提交 | `git commit` | `b401a10` |

## 5. 用户验证

安装新 UUID 并重启；若复现 1440 需加 `-rbgpufb1440diag`。选择 1440 后执行：

```bash
ioreg -rl -c RBAMDFramebuffer | grep -E \
'RBFBModeReqCalls|RBFBModeLastRet|RBFBModeLastAsked|RBFBAmtrApplyMarked|RBFBAmtrSetsSinceApply|RBFBAmtrSets'
```

判读：
- `RBFBModeLastRet=0`（成功）且 `RBFBAmtrSetsSinceApply=0` → `setDisplayMode`
  成功但之后没有 amtr 事务，支持“WindowServer 停止提交帧”；
- `RBFBModeLastRet` 非 0 → 模式切换请求被拒绝；
- `RBFBAmtrSetsSinceApply>0` → 之后仍有事务，需结合 flip pitch 再看。

## 6. 边界

- 仅诊断；1440 仍未修复。测试完移除 `-rbgpufb1440diag` 并重启。
